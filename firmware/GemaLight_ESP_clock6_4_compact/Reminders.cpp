#include "Reminders.h"
#include "Utils.h"

#include <Arduino.h>
#include <BLEDevice.h>
#include <BLESecurity.h>
#include <Preferences.h>
#include <esp_random.h>
#include <host/ble_store.h>

namespace Reminders {
namespace {
constexpr char SERVICE[] = "58eaee40-09b4-46c8-b23a-cd8af52c0210";
constexpr char TRANSFER[] = "58eaee40-09b4-46c8-b23a-cd8af52c0211";
constexpr char ABOUT[] = "58eaee40-09b4-46c8-b23a-cd8af52c0212";
constexpr char SETTINGS[] = "58eaee40-09b4-46c8-b23a-cd8af52c0213";
constexpr char ALERT_KEY[] = "alert_config";
constexpr uint8_t SILENT = 0x80;
uint8_t alertConfig = 30;
int32_t displayOffset = 0;
constexpr char STORAGE_NAMESPACE[] = "reminders";
constexpr char STORAGE_KEY[] = "queue_v1";
constexpr uint8_t PROTOCOL_VERSION = 1;
constexpr uint32_t MIN_DATE = 1577836800UL; // 2020-01-01
constexpr uint32_t MAX_DATE = 4102444799UL; // 2099-12-31
constexpr uint32_t SYNC_TIMEOUT_MS = 120000;
constexpr uint32_t RECEIPT_TIMEOUT_MS = 4000;

// Each record is a little-endian wall-clock timestamp and 32 padded ASCII bytes.
struct Reminder {
  uint32_t when;
  char message[MESSAGE_LENGTH];
};
static_assert(sizeof(Reminder) == 36);

enum Status : uint8_t {
  IDLE, RECEIVING, READY, SAVED, INVALID, STORAGE_ERROR, CLOCK_ERROR
};

Reminder schedule[CAPACITY] = {};
uint8_t scheduleCount = 0;

// GATT callbacks run on the NimBLE task. Only the Arduino loop touches NVS.
portMUX_TYPE syncLock = portMUX_INITIALIZER_UNLOCKED;
Reminder incoming[CAPACITY];
uint16_t expectedBytes = 0;
uint16_t receivedBytes = 0;
enum class Operation { Schedule, Time, Settings };
Operation operation = Operation::Schedule;
uint32_t incomingTime = 0;
uint32_t receivedAt = 0;
uint8_t incomingConfig = 0;
Status status = IDLE;
uint8_t reportedSaved = 0;
uint8_t reportedSkipped = 0;
bool active = false;
uint32_t startedAt = 0;
uint32_t savedAt = 0;

bool validRecord(const Reminder& entry) {
  if (entry.when < MIN_DATE || entry.when > MAX_DATE ||
      entry.when % 60 != 0 || entry.message[0] <= ' ') return false;
  bool ended = false;
  for (const unsigned char ch : entry.message) {
    if (ch == 0) ended = true;
    else if (ended || ch < 32 || ch > 126) return false;
  }
  return true;
}

bool persist(const Reminder (&list)[CAPACITY]) {
  Preferences prefs;
  if (!prefs.begin(STORAGE_NAMESPACE, false)) return false;
  const bool written = prefs.putBytes(STORAGE_KEY, list, sizeof(list)) == sizeof(list);
  prefs.end();
  return written;
}

bool validDuration(uint8_t seconds) {
  return seconds == 30 || seconds == 60 || seconds == 120;
}

bool receiveTime(const uint8_t* data) {
  incomingTime = uint32_t(data[0]) | (uint32_t(data[1]) << 8) |
                 (uint32_t(data[2]) << 16) | (uint32_t(data[3]) << 24);
  receivedAt = millis();
  return incomingTime >= MIN_DATE && incomingTime <= MAX_DATE;
}

bool receive(const uint8_t* data, size_t size) {
  if (!size || size > 20) return false;
  switch (data[0]) {
    case 1: // Begin: command, protocol version, record count.
      if ((size != 3 && size != 7) || data[1] != PROTOCOL_VERSION || data[2] > CAPACITY) return false;
      operation = Operation::Schedule;
      incomingTime = 0; // Legacy clients and explicit clears leave the clock alone.
      if (size == 7 && !receiveTime(data + 3)) return false;
      expectedBytes = data[2] * sizeof(Reminder);
      receivedBytes = 0;
      status = RECEIVING;
      return true;
    case 2: { // Chunk: command, little-endian byte offset, data.
      if (status != RECEIVING || size < 4) return false;
      const uint16_t offset = data[1] | (uint16_t(data[2]) << 8);
      const size_t count = size - 3;
      if (offset != receivedBytes || receivedBytes + count > expectedBytes) return false;
      memcpy(reinterpret_cast<uint8_t*>(incoming) + offset, data + 3, count);
      receivedBytes += count;
      return true;
    }
    case 3: // Commit only after receiving the full snapshot.
      if (size != 1 || status != RECEIVING || receivedBytes != expectedBytes) return false;
      status = READY;
      return true;
    case 4:
      if (size != 5 || !receiveTime(data + 1)) return false;
      operation = Operation::Time;
      status = READY;
      return true;
    case 5:
      if (size != 3 || !validDuration(data[1]) || data[2] > 1) return false;
      operation = Operation::Settings;
      incomingConfig = data[1] | (data[2] ? 0 : SILENT);
      status = READY;
      return true;
    default:
      return false;
  }
}

class TransferCallbacks : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic* characteristic) override {
    const uint8_t* data = characteristic->getData();
    const size_t size = characteristic->getLength();
    portENTER_CRITICAL(&syncLock);
    if (status != READY && status != SAVED && !receive(data, size)) status = INVALID;
    portEXIT_CRITICAL(&syncLock);
  }

  void onRead(BLECharacteristic* characteristic) override {
    uint8_t response[] = { PROTOCOL_VERSION, IDLE, 0, 0 };
    portENTER_CRITICAL(&syncLock);
    response[1] = status;
    response[2] = reportedSaved;
    response[3] = reportedSkipped;
    portEXIT_CRITICAL(&syncLock);
    characteristic->setValue(response, sizeof(response));
  }
};

class AboutCallbacks : public BLECharacteristicCallbacks {
  void onRead(BLECharacteristic* characteristic) override {
    const time_t now = time(nullptr);
    const uint32_t wall = now >= MIN_DATE ? now + displayOffset : 0;
    uint8_t response[9] = {1, 6, 5, 0, 255};
    if (BATTERY_MONITOR_ENABLED) {
      const float voltage = utils.readBatteryVoltage();
      if (voltage >= 2.2f) response[4] = utils.getBatteryDisplayPercent(voltage);
    }
    for (int i = 0; i < 4; ++i) response[5 + i] = wall >> (8 * i);
    characteristic->setValue(response, sizeof(response));
  }
};

class SettingsCallbacks : public BLECharacteristicCallbacks {
  void onRead(BLECharacteristic* characteristic) override {
    portENTER_CRITICAL(&syncLock);
    uint8_t response[] = {2, notificationSeconds(), uint8_t(buzzerEnabled())};
    portEXIT_CRITICAL(&syncLock);
    characteristic->setValue(response, sizeof(response));
  }
};

AboutCallbacks aboutCallbacks;
SettingsCallbacks settingsCallbacks;

Status saveConfig(uint8_t config) {
  if (alertConfig == config) return SAVED;
  Preferences prefs;
  if (!prefs.begin(STORAGE_NAMESPACE, false)) return STORAGE_ERROR;
  const bool saved = prefs.putUChar(ALERT_KEY, config) == 1;
  prefs.end();
  return saved ? SAVED : STORAGE_ERROR;
}

class ConnectionCallbacks : public BLEServerCallbacks {
  void onDisconnect(BLEServer*) override {
    portENTER_CRITICAL(&syncLock);
    if (status == RECEIVING) status = IDLE;
    portEXIT_CRITICAL(&syncLock);
  }
};

class PairingCallbacks : public BLESecurityCallbacks {
  void onPassKeyNotify(uint32_t) override {}
  bool onConfirmPIN(uint32_t) override { return false; }
};

TransferCallbacks transferCallbacks;
ConnectionCallbacks connectionCallbacks;
PairingCallbacks pairingCallbacks;

Status saveIncoming(uint32_t now, uint8_t count, uint8_t& saved, uint8_t& skipped) {
  if (now < MIN_DATE && count != 0) return CLOCK_ERROR;
  Reminder replacement[CAPACITY] = {};
  for (uint8_t i = 0; i < count; ++i) {
    if (!validRecord(incoming[i])) return INVALID;
    if (incoming[i].when <= now) {
      ++skipped;
      continue;
    }
    replacement[saved++] = incoming[i];
  }
  if (!persist(replacement)) return STORAGE_ERROR;
  memcpy(schedule, replacement, sizeof(schedule));
  scheduleCount = saved;
  return SAVED;
}
}

void load() {
  Preferences prefs;
  Reminder stored[CAPACITY] = {};
  if (!prefs.begin(STORAGE_NAMESPACE, true)) return;
  const uint8_t config = prefs.getUChar(ALERT_KEY, 30);
  if (validDuration(config & ~SILENT)) alertConfig = config;
  const bool loaded = prefs.getBytesLength(STORAGE_KEY) == sizeof(stored) &&
    prefs.getBytes(STORAGE_KEY, stored, sizeof(stored)) == sizeof(stored);
  prefs.end();
  if (!loaded) return;
  for (const Reminder& entry : stored) {
    if (validRecord(entry)) schedule[scheduleCount++] = entry;
  }
}

uint8_t count() { return scheduleCount; }

bool clear() {
  const Reminder empty[CAPACITY] = {};
  if (!persist(empty)) return false;
  memset(schedule, 0, sizeof(schedule));
  scheduleCount = 0;
  return true;
}

uint32_t limitSleep(uint32_t seconds, uint32_t now) {
  if (now < MIN_DATE) return seconds;
  for (uint8_t i = 0; i < scheduleCount; ++i) {
    const uint32_t until = schedule[i].when > now ? schedule[i].when - now : 0;
    if (until < seconds) seconds = until;
  }
  return seconds;
}

bool takeDue(uint32_t now, char (&message)[MESSAGE_LENGTH + 1]) {
  if (now < MIN_DATE) return false;
  int next = -1;
  for (uint8_t i = 0; i < scheduleCount; ++i) {
    if (schedule[i].when <= now && (next < 0 || schedule[i].when < schedule[next].when)) next = i;
  }
  if (next < 0) return false;
  memcpy(message, schedule[next].message, MESSAGE_LENGTH);
  message[MESSAGE_LENGTH] = '\0';
  for (uint8_t i = next + 1; i < scheduleCount; ++i) schedule[i - 1] = schedule[i];
  schedule[--scheduleCount] = {};
  if (!persist(schedule)) Serial.println("Could not persist reminder removal");
  return true;
}

uint8_t notificationSeconds() { return alertConfig & ~SILENT; }
bool buzzerEnabled() { return !(alertConfig & SILENT); }

bool startSync(uint32_t& pin, int32_t displayOffsetSeconds) {
  displayOffset = displayOffsetSeconds;
  if (!BLEDevice::init("GemaLight")) return false;
  pin = 100000 + esp_random() % 900000;
  BLEDevice::setSecurityCallbacks(&pairingCallbacks);
  // Keep encrypted, authenticated pairing and retain the resulting bond in NVS.
  BLESecurity::setAuthenticationMode(true, true, true);
  BLESecurity::setCapability(BLE_HS_IO_DISPLAY_ONLY);
  BLESecurity::setInitEncryptionKey();
  BLESecurity::setRespEncryptionKey();
  BLESecurity::setPassKey(true, pin);

  status = IDLE;
  reportedSaved = reportedSkipped = 0;
  savedAt = 0;

  BLEServer* server = BLEDevice::createServer();
  server->setCallbacks(&connectionCallbacks);
  server->advertiseOnDisconnect(true);
  BLEService* service = server->createService(SERVICE);
  BLECharacteristic* transfer = service->createCharacteristic(TRANSFER,
    BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_READ_AUTHEN |
    BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_AUTHEN);
  transfer->setCallbacks(&transferCallbacks);
  const auto readFlags = BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_READ_AUTHEN;
  service->createCharacteristic(ABOUT, readFlags)->setCallbacks(&aboutCallbacks);
  service->createCharacteristic(SETTINGS, readFlags)->setCallbacks(&settingsCallbacks);
  service->start();
  BLEAdvertising* advertising = BLEDevice::getAdvertising();
  advertising->addServiceUUID(SERVICE);
  advertising->setScanResponse(true);
  if (!advertising->start()) {
    BLEDevice::deinit(false);
    return false;
  }
  startedAt = millis();
  active = true;
  return true;
}

bool syncing() { return active; }

SyncUpdate updateSync(uint32_t clockTime) {
  portENTER_CRITICAL(&syncLock);
  const bool ready = status == READY;
  const uint8_t count = expectedBytes / sizeof(Reminder);
  const Operation op = operation;
  const uint32_t stamp = incomingTime;
  const uint32_t started = receivedAt;
  const uint8_t config = incomingConfig;
  portEXIT_CRITICAL(&syncLock);

  if (ready) {
    uint8_t saved = 0;
    uint8_t skipped = 0;
    Status result = SAVED;
    if (op == Operation::Settings) {
      result = saveConfig(config);
    } else {
      if (stamp) clockTime = stamp + (millis() - started) / 1000;
      if (op == Operation::Schedule) result = saveIncoming(clockTime, count, saved, skipped);
      // NTP mode stores UTC. Manual mode stores the displayed wall time directly.
      if (stamp && result == SAVED && !utils.setSystemTime(time_t(clockTime) - displayOffset))
        result = CLOCK_ERROR;
    }
    portENTER_CRITICAL(&syncLock);
    if (op == Operation::Settings && result == SAVED) alertConfig = config;
    reportedSaved = saved;
    reportedSkipped = skipped;
    status = result;
    portEXIT_CRITICAL(&syncLock);
    if (result == SAVED) {
      savedAt = millis();
      return SyncUpdate::Saved;
    }
  }

  const uint32_t now = millis();
  const bool finished = savedAt != 0 ? now - savedAt >= RECEIPT_TIMEOUT_MS
                                    : now - startedAt >= SYNC_TIMEOUT_MS;
  return finished ? SyncUpdate::Finished : SyncUpdate::Waiting;
}

void stopSync() {
  if (!active) return;
  BLEDevice::getServer()->advertiseOnDisconnect(false);
  BLEDevice::getAdvertising()->stop();
  BLEDevice::deinit(false);
  active = false;
}

bool forgetPairedPhones() {
  // Factory reset initializes the store without opening a sync session.
  if (!BLEDevice::init("GemaLight")) return false;
  const bool cleared = ble_store_clear() == 0;
  BLEDevice::deinit(false);
  return cleared;
}
}
