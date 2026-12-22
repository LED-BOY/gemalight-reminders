#include "Utils.h"
#include "deafultValues.h"
#include <sys/time.h>
#include <hal/gpio_ll.h>
#include <soc/gpio_struct.h>
#include <soc/io_mux_reg.h>
#include <Preferences.h>
#include <esp_attr.h>
#include <esp_rtc_time.h>
#include <esp_system.h>
#include "ClockRetention.h"

Utils utils;

namespace {
RTC_NOINIT_ATTR ClockRetention::Snapshot retainedClock;
bool clockRememberedThisBoot = false;

void rememberClock(const timeval& now, uint64_t rtcUs) {
  retainedClock.magic = 0;
  retainedClock = ClockRetention::snapshot(
    int64_t(now.tv_sec) * 1000000LL + now.tv_usec, rtcUs);
  clockRememberedThisBoot = true;
}
}

static inline void gpioSelect(uint8_t pin) {
  gpio_ll_func_sel(&GPIO, pin, PIN_FUNC_GPIO);
}

static inline void gpioInputPullup(uint8_t pin) {
  gpioSelect(pin);
  gpio_ll_output_disable(&GPIO, pin);
  gpio_ll_input_enable(&GPIO, pin);
  gpio_ll_pulldown_dis(&GPIO, pin);
  gpio_ll_pullup_en(&GPIO, pin);
}

static inline void gpioInputNoPullup(uint8_t pin) {
  gpioSelect(pin);
  gpio_ll_output_disable(&GPIO, pin);
  gpio_ll_input_enable(&GPIO, pin);
  gpio_ll_pullup_dis(&GPIO, pin);
  gpio_ll_pulldown_dis(&GPIO, pin);
}

void Utils::gpioOutputLow(uint8_t pin) {
  gpioSelect(pin);
  gpio_ll_set_level(&GPIO, pin, 0);
  gpio_ll_output_enable(&GPIO, pin);
  gpio_ll_input_disable(&GPIO, pin);
  gpio_ll_pullup_dis(&GPIO, pin);
  gpio_ll_pulldown_dis(&GPIO, pin);
}
void Utils::gpioOutputHigh(uint8_t pin) {
  gpioSelect(pin);
  gpio_ll_set_level(&GPIO, pin, 1);
  gpio_ll_output_enable(&GPIO, pin);
  gpio_ll_input_disable(&GPIO, pin);
  gpio_ll_pullup_dis(&GPIO, pin);
  gpio_ll_pulldown_dis(&GPIO, pin);
}

void Utils::formatDate(const tm &t, char *buffer, size_t bufferSize, bool spanish) {
  if (buffer == nullptr || bufferSize == 0) return;
  static const char* const weekdays[][7] = {
    {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"},
    {"DOM", "LUN", "MAR", "MIÉ", "JUE", "VIE", "SÁB"}
  };
  static const char* const months[][12] = {
    {"JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"},
    {"ENE", "FEB", "MAR", "ABR", "MAY", "JUN", "JUL", "AGO", "SEP", "OCT", "NOV", "DIC"}
  };
  const char* day = t.tm_wday >= 0 && t.tm_wday < 7 ? weekdays[spanish][t.tm_wday] : "---";
  const char* month = t.tm_mon >= 0 && t.tm_mon < 12 ? months[spanish][t.tm_mon] : "---";
  snprintf(buffer, bufferSize, "%s %d %s", day, t.tm_mday, month);
}

bool Utils::setSystemTime(time_t newTime) {
  if (newTime <= 0) return false;

  struct timeval tv = { newTime, 0 };
  if (settimeofday(&tv, nullptr) != 0) return false;
  rememberClock(tv, esp_rtc_get_time_us());
  return true;
}

bool Utils::getClockTime(struct tm &timeinfo, bool useLocalTime) {
  struct timeval current = {};
  if (gettimeofday(&current, nullptr) != 0) return false;
  const uint64_t rtcUs = esp_rtc_get_time_us();
  if (int64_t(current.tv_sec) * 1000000LL < ClockRetention::MIN_EPOCH_US) {
    const esp_reset_reason_t reason = esp_reset_reason();
    const int64_t restoredUs = ClockRetention::recover(
      retainedClock, rtcUs, !clockRememberedThisBoot &&
        (reason == ESP_RST_POWERON || reason == ESP_RST_BROWNOUT));
    if (restoredUs == 0) return false;
    current.tv_sec = restoredUs / 1000000LL;
    current.tv_usec = restoredUs % 1000000LL;
    if (settimeofday(&current, nullptr) != 0) return false;
  }
  rememberClock(current, rtcUs);
  const time_t now = current.tv_sec;

  if (useLocalTime) {
    return localtime_r(&now, &timeinfo) != nullptr;
  } else {
    // Manually entered HH:MM is stored as UTC wall-clock time.
    return gmtime_r(&now, &timeinfo) != nullptr;
  }
}

bool Utils::setDateTime(int year, uint8_t month, uint8_t day,
                        uint8_t hour, uint8_t minute, uint8_t second) {
  if (year < 2020 || year > 2099 || month < 1 || month > 12 ||
      day < 1 || day > daysInMonth(year, month) || hour > 23 ||
      minute > 59 || second > 59) {
    return false;
  }

  struct tm timeinfo = {};
  timeinfo.tm_year = year - 1900;
  timeinfo.tm_mon = month - 1;
  timeinfo.tm_mday = day;
  timeinfo.tm_hour = hour;
  timeinfo.tm_min = minute;
  timeinfo.tm_sec = second;
  timeinfo.tm_isdst = 0;

  setenv("TZ", "UTC0", 1);
  tzset();
  const time_t newTime = mktime(&timeinfo);
  return newTime > 0 && setSystemTime(newTime);
}

int Utils::dateKey(const struct tm &timeinfo) {
  return (timeinfo.tm_year + 1900) * 366 + timeinfo.tm_yday;
}

uint8_t Utils::daysInMonth(int year, uint8_t month) {
  static const uint8_t daysPerMonth[] = {
    31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31
  };
  if (month < 1 || month > 12) return 31;
  if (month == 2) {
    const bool leapYear =
      (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
    return leapYear ? 29 : 28;
  }
  return daysPerMonth[month - 1];
}

void Utils::loadAlarmSettings(bool &enabled, uint8_t &hour, uint8_t &minute,
                              bool &oneTime) {
  Preferences preferences;
  preferences.begin("alarm", true);
  enabled = preferences.getBool("enabled", false);
  oneTime = enabled && preferences.getBool("oneTime", false);
  hour = preferences.getUChar("hour", 7);
  minute = preferences.getUChar("minute", 0);
  preferences.end();

  if (hour > 23) hour = 7;
  if (minute > 59) minute = 0;
}

void Utils::saveAlarmSettings(bool enabled, uint8_t hour, uint8_t minute,
                              bool oneTime) {
  Preferences preferences;
  preferences.begin("alarm", false);
  preferences.putBool("enabled", enabled);
  preferences.putBool("oneTime", enabled && oneTime);
  preferences.putUChar("hour", hour);
  preferences.putUChar("minute", minute);
  preferences.end();
}

bool Utils::isAlarmDue(bool enabled, uint8_t hour, uint8_t minute,
                       int &lastFiredDateKey, bool useLocalTime) {
  if (!enabled) return false;

  struct tm timeinfo;
  if (!getClockTime(timeinfo, useLocalTime)) return false;

  const int todayKey = dateKey(timeinfo);
  if (timeinfo.tm_hour != hour || timeinfo.tm_min != minute ||
      todayKey == lastFiredDateKey) {
    return false;
  }

  lastFiredDateKey = todayKey;
  return true;
}

uint32_t Utils::limitWakeToNextAlarm(uint32_t requestedSeconds, bool enabled,
                                     uint8_t hour, uint8_t minute,
                                     bool useLocalTime) {
  if (!enabled) return requestedSeconds;

  const time_t now = time(nullptr);
  struct tm timeinfo;
  if (now < 100000 || !getClockTime(timeinfo, useLocalTime)) {
    return requestedSeconds;
  }

  struct tm alarmTime = timeinfo;
  alarmTime.tm_hour = hour;
  alarmTime.tm_min = minute;
  alarmTime.tm_sec = 0;
  time_t alarmEpoch = mktime(&alarmTime);
  if (alarmEpoch <= now) {
    alarmTime.tm_mday += 1;
    alarmEpoch = mktime(&alarmTime);
  }

  uint32_t alarmSeconds = (uint32_t)(alarmEpoch - now);
  if (alarmSeconds < 2) alarmSeconds = 2;
  return alarmSeconds < requestedSeconds ? alarmSeconds : requestedSeconds;
}

uint32_t Utils::limitWakeToDeadline(uint32_t requestedSeconds,
                                    int64_t deadlineUs, int64_t nowUs) {
  // A non-positive deadline means that no event is scheduled. Preserve the
  // caller's requested sleep instead of waking every two seconds.
  if (deadlineUs <= 0) return requestedSeconds;

  uint32_t deadlineSeconds = remainingUsToSeconds(deadlineUs - nowUs);
  if (deadlineSeconds < 2) deadlineSeconds = 2;
  return deadlineSeconds < requestedSeconds ? deadlineSeconds : requestedSeconds;
}

uint8_t Utils::getTimerRemainingPercent(int64_t untilUs, int64_t durationUs) {
  if (untilUs <= 0 || durationUs <= 0) return 100;

  int64_t remainingUs = untilUs - esp_timer_get_time();
  if (remainingUs <= 0) return 0;
  if (remainingUs >= durationUs) return 100;

  return (uint8_t)((remainingUs * 100 + durationUs - 1) / durationUs);
}

uint32_t Utils::remainingUsToSeconds(int64_t remainingUs) {
  if (remainingUs <= 0) return 0;
  return (uint32_t)((remainingUs + 999999LL) / 1000000LL);
}

void Utils::buzzerOn() {
  tone(BUZZER_PIN, BUZZER_FREQ_HZ);
}

void Utils::buzzerOff() {
  noTone(BUZZER_PIN);
  digitalWrite(BUZZER_PIN, LOW);
}

void Utils::buzzerEnd() {
  buzzerOff();
}

void Utils::setLed(bool on) {
  if (on) {
    gpioOutputLow(LED_PIN);
  } else {
    gpioOutputHigh(LED_PIN);
  }
}

void Utils::configureWakeSources(uint32_t syncInterval, bool alignToHour) {

  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);

  // Wake only when BOOT is pressed.
  gpio_wakeup_enable((gpio_num_t)BUTTON, GPIO_INTR_LOW_LEVEL);

  esp_sleep_enable_gpio_wakeup();

  time_t now;
  time(&now);

  uint32_t remaining;

  if (alignToHour && now > 100000) {
    const uint32_t SECS_PER_HOUR = 3600;
    remaining = SECS_PER_HOUR - (now % SECS_PER_HOUR);
    if (remaining == 0) remaining = SECS_PER_HOUR;
  } else {
    remaining = syncInterval;
  }

  if (remaining < 2) remaining = 2;

  esp_sleep_enable_timer_wakeup((uint64_t)remaining * 1000000ULL);
}

void Utils::configureButtonWakeOnly() {
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
  gpio_wakeup_enable((gpio_num_t)BUTTON, GPIO_INTR_LOW_LEVEL);
  esp_sleep_enable_gpio_wakeup();
}

// -------------------------------------------------------------------
// 🔋 Lectura del voltaje
// -------------------------------------------------------------------
float Utils::readPowerInputVoltage() {
  if (!BATTERY_MONITOR_ENABLED) return 4.0f;
  const int NUM_SAMPLES = 16;
  uint32_t mv = 0;

  for (int i = 0; i < NUM_SAMPLES; i++) {
    mv += analogReadMilliVolts(BATTERY_PIN);
    delay(1);
  }

  mv /= NUM_SAMPLES;
  return (mv / 1000.0f) * 2.0f;
}

bool Utils::isUsbConnected(float powerInputVoltage) {
  // ADC measures the cell directly. USB cannot be inferred from cell voltage.
  return false;
}

float Utils::readBatteryVoltage() {
  return readPowerInputVoltage() + BATTERY_VOLTAGE_CORRECTION_V;
}
int Utils::getBatteryDisplayPercent(float voltage) {
  constexpr float EMPTY_V = 3.10f;
  constexpr float FULL_V = 4.10f;
  const float percent = 100.0f * (voltage - EMPTY_V) / (FULL_V - EMPTY_V);
  return static_cast<int>(constrain(percent, 0.0f, 100.0f) + 0.5f);
}
int Utils::getBatteryPercent(float v) {
  constexpr float BATTERY_EMPTY_V = 3.30f;
  constexpr float BATTERY_FULL_V = 4.20f;

  if (v <= BATTERY_EMPTY_V) return 0;
  if (v >= BATTERY_FULL_V) return 100;

  return (int)(((v - BATTERY_EMPTY_V) * 100.0f /
                (BATTERY_FULL_V - BATTERY_EMPTY_V)) + 0.5f);
}

void Utils::setupPins() {

  preparePinsForSleep();

  setLed(false);
  gpioOutputLow(BUZZER_PIN);
  gpioInputPullup(BUTTON);

  // batería sin pullup
  if (BATTERY_MONITOR_ENABLED) gpioInputNoPullup(BATTERY_PIN);

  // ADC
  analogReadResolution(12);
  if (BATTERY_MONITOR_ENABLED) analogSetPinAttenuation(BATTERY_PIN, ADC_11db);
}

void Utils::preparePinsForSleep(bool keepLedOn) {

  // Configure only pins owned by this firmware. Leave USB/UART, flash/PSRAM,
  // and I2C pins untouched.
  setLed(keepLedOn);
  gpioOutputLow(BUZZER_PIN);
  gpioInputPullup(BUTTON);
  if (BATTERY_MONITOR_ENABLED) gpioInputNoPullup(BATTERY_PIN);
}
