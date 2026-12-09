#include "WiFiManager.h"
#include "DisplayManager.h"
#include "Reminders.h"
#include "Utils.h"
#include <esp_sntp.h>

namespace {
volatile bool ntpSyncReceived = false;

void onNtpTimeSync(struct timeval*) {
  ntpSyncReceived = true;
}

int sanitizeTimezoneOffsetMinutes(int offsetMinutes) {
  return offsetMinutes >= -14 * 60 && offsetMinutes <= 14 * 60
    ? offsetMinutes
    : DEFAULT_TIMEZONE_OFFSET * 60;
}

String escapeHtmlAttribute(const String& value) {
  String escaped;
  escaped.reserve(value.length() + 8);
  for (size_t i = 0; i < value.length(); ++i) {
    switch (value[i]) {
      case '&': escaped += F("&amp;"); break;
      case '<': escaped += F("&lt;"); break;
      case '>': escaped += F("&gt;"); break;
      case '"': escaped += F("&quot;"); break;
      case '\'': escaped += F("&#39;"); break;
      default: escaped += value[i]; break;
    }
  }
  return escaped;
}

String escapeJsonString(const String& value) {
  String escaped;
  escaped.reserve(value.length() + 8);
  for (size_t i = 0; i < value.length(); ++i) {
    const char c = value[i];
    switch (c) {
      case '\\': escaped += F("\\\\"); break;
      case '"': escaped += F("\\\""); break;
      case '\b': escaped += F("\\b"); break;
      case '\f': escaped += F("\\f"); break;
      case '\n': escaped += F("\\n"); break;
      case '\r': escaped += F("\\r"); break;
      case '\t': escaped += F("\\t"); break;
      default:
        if ((uint8_t)c >= 0x20) escaped += c;
        break;
    }
  }
  return escaped;
}

// Clear every application Preferences namespace after a verified OTA update so
// the replacement firmware starts with its factory-default configuration.
void clearAllApplicationPreferences() {
  const char* const namespaces[] = { "wifi", "alarm", "battery", "reminders" };
  Preferences resetPrefs;

  for (const char* name : namespaces) {
    resetPrefs.begin(name, false);
    resetPrefs.clear();
    resetPrefs.end();
  }
}
}

WiFiManager wifi;

WiFiManager::WiFiManager() {}

int WiFiManager::scanNearbyNetworks(String* ssids, int* rssis,
                                    uint8_t maxNetworks) {
  if (ssids == nullptr || rssis == nullptr || maxNetworks == 0) return -1;
  // The test normally begins after wifiOff(). On some ESP32 boards the first
  // scan requested immediately after restarting the radio completes with zero
  // results even when access points are nearby. Give the driver time to become
  // ready, then retry once before reporting an empty scan.
  if (!WiFi.mode(WIFI_STA)) return -1;
  WiFi.disconnect(false, false);
  delay(500);
  WiFi.scanDelete();
  // Include hidden APs in the result count. Their SSID is shown as hidden.
  int foundNetworks = WiFi.scanNetworks(false, true);
  if (foundNetworks == 0) {
    WiFi.scanDelete();
    delay(500);
    foundNetworks = WiFi.scanNetworks(false, true);
  }
  if (foundNetworks <= 0) {
    WiFi.scanDelete();
    return foundNetworks;
  }
  const int storedNetworks = foundNetworks < (int)maxNetworks
    ? foundNetworks : maxNetworks;

  for (int i = 0; i < storedNetworks; ++i) {
    ssids[i] = WiFi.SSID(i);
    rssis[i] = WiFi.RSSI(i);
  }
  WiFi.scanDelete();
  return foundNetworks;
}

void WiFiManager::restoreFactoryDefaults() {
  clearAllApplicationPreferences();
  // Remove station credentials kept by the ESP32 Wi-Fi stack as well.
  WiFi.disconnect(true, true);
  setCpuFrequencyMhz(CPU_FREQ_MAX);
  if (!Reminders::forgetPairedPhones()) Serial.println("Could not clear Bluetooth pairings");
  prefsLoaded = false;
  timezoneLoaded = false;
  weatherLocationCached = false;
}

// ===============================
// 📦 LOAD PREFS CACHE
// ===============================
void WiFiManager::loadPrefs() {

  if (prefsLoaded) return;

  prefs.begin("wifi", true);

  // Retain the prior hourly default for installations that predate this setting.
  syncIntervalSecondsCached = prefs.getUInt(
    "syncInterval", prefs.getBool("syncTime", true)
      ? STANDARD_SYNC_INTERVAL_SECONDS : 0);
  // Migrate the former 4-hour and 8-hour battery-saver choices to 6 hours.
  if (syncIntervalSecondsCached == 14400 ||
      syncIntervalSecondsCached == 28800) {
    syncIntervalSecondsCached = BATTERY_SAVER_SYNC_INTERVAL_SECONDS;
  }
  if (syncIntervalSecondsCached != 0 &&
      syncIntervalSecondsCached != BATTERY_SAVER_SYNC_INTERVAL_SECONDS &&
      syncIntervalSecondsCached != STANDARD_SYNC_INTERVAL_SECONDS) {
    syncIntervalSecondsCached = STANDARD_SYNC_INTERVAL_SECONDS;
  }
  syncTimeCached = syncIntervalSecondsCached != 0;
  brightnessCached = prefs.getInt("brightness", DEFAULT_BRIGHTNESS);
  if (brightnessCached < 1 || brightnessCached > 3) {
    brightnessCached = DEFAULT_BRIGHTNESS;
  }
  displayModeCached = prefs.getUChar("displayMode", 2);
  if (displayModeCached > 3) displayModeCached = 0;
  analogScreenSaverCached = prefs.getBool("analogClock", false);
  use12HourTimeCached = prefs.getBool("time12h", false);
  useFahrenheitCached = prefs.getBool("tempF", false);
  spanishDateCached = prefs.getBool("dateSpanish", false);
  wakeDisplaySecondsCached = prefs.getUChar(
    "wakeSecs", DEFAULT_WAKE_DISPLAY_SECONDS);
  if (wakeDisplaySecondsCached != 4 && wakeDisplaySecondsCached != 8) {
    wakeDisplaySecondsCached = DEFAULT_WAKE_DISPLAY_SECONDS;
  }

  prefs.end();

  prefsLoaded = true;
}

// ===============================
// 🔧 HELPERS
// ===============================
bool WiFiManager::httpGET(const String& url, String& response) {
  response = "";
  HTTPClient http;
  if (!http.begin(url)) return false;
  http.setConnectTimeout(5000);
  http.setTimeout(8000);
  http.setReuse(false);
  int code = http.GET();

  if (code != 200) {
    http.end();
    return false;
  }

  response = http.getString();
  http.end();
  return true;
}

// ===============================
// 📶 WIFI
// ===============================
bool WiFiManager::connect(uint32_t timeoutMs) {
  String ssids[MAX_WIFI_NETWORKS];
  String passwords[MAX_WIFI_NETWORKS];
  prefs.begin("wifi", true);
  // Slot 0 falls back to the old keys so existing clocks keep working after
  // the firmware update. Slots 1 and 2 are optional.
  ssids[0] = prefs.getString("ssid0", prefs.getString("ssid", ""));
  passwords[0] = prefs.getString("password0", prefs.getString("password", ""));
  for (uint8_t i = 1; i < MAX_WIFI_NETWORKS; ++i) {
    ssids[i] = prefs.getString(("ssid" + String(i)).c_str(), "");
    passwords[i] = prefs.getString(("password" + String(i)).c_str(), "");
  }
  prefs.end();

  bool configuredNetworks[MAX_WIFI_NETWORKS] = {};
  uint8_t networkCount = 0;
  for (uint8_t i = 0; i < MAX_WIFI_NETWORKS; ++i) {
    configuredNetworks[i] = !ssids[i].isEmpty();
    if (configuredNetworks[i]) ++networkCount;
  }
  if (networkCount == 0) return false;

  if (!WiFi.mode(WIFI_STA)) return false;

  // A single scan lets the clock avoid spending connection time on networks
  // that are not currently in range. Try the strongest configured SSID first.
  int rssi[MAX_WIFI_NETWORKS];
  bool available[MAX_WIFI_NETWORKS] = {};
  for (uint8_t i = 0; i < MAX_WIFI_NETWORKS; ++i) rssi[i] = -127;

  const int foundNetworks = WiFi.scanNetworks();
  for (int scanIndex = 0; scanIndex < foundNetworks; ++scanIndex) {
    const String foundSsid = WiFi.SSID(scanIndex);
    const int foundRssi = WiFi.RSSI(scanIndex);
    for (uint8_t i = 0; i < MAX_WIFI_NETWORKS; ++i) {
      if (configuredNetworks[i] && foundSsid == ssids[i] && foundRssi > rssi[i]) {
        available[i] = true;
        rssi[i] = foundRssi;
      }
    }
  }
  WiFi.scanDelete();

  uint8_t candidates = 0;
  for (uint8_t i = 0; i < MAX_WIFI_NETWORKS; ++i) {
    if (available[i]) ++candidates;
  }
  // A scan does not reveal hidden SSIDs, so still attempt configured slots if
  // no match was found.
  if (candidates == 0) {
    for (uint8_t i = 0; i < MAX_WIFI_NETWORKS; ++i) available[i] = configuredNetworks[i];
    candidates = networkCount;
  }

  uint32_t start = millis();
  while (candidates > 0) {
    int bestIndex = -1;
    for (uint8_t i = 0; i < MAX_WIFI_NETWORKS; ++i) {
      if (available[i] && (bestIndex < 0 || rssi[i] > rssi[bestIndex])) bestIndex = i;
    }
    if (bestIndex < 0) break;

    available[bestIndex] = false;
    --candidates;
    const uint32_t elapsed = millis() - start;
    if (elapsed >= timeoutMs) break;
    const uint32_t attemptTimeout = (timeoutMs - elapsed) / (candidates + 1);
    if (connectToNetwork(ssids[bestIndex], passwords[bestIndex], attemptTimeout)) {
      return true;
    }
  }

  return false;
}

bool WiFiManager::connectToNetwork(const String& ssid, const String& password,
                                   uint32_t timeoutMs) {
  WiFi.disconnect(false, false);
  WiFi.begin(ssid.c_str(), password.c_str());

  const uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED) {
    if (millis() - start >= timeoutMs) return false;
    delay(100);
    yield();
  }
  return true;
}

bool WiFiManager::tryReconnect(uint32_t timeoutMs) {
  const bool connected = isConnected() || connect(timeoutMs);
  if (connected) esp_wifi_set_ps(WIFI_PS_MIN_MODEM);
  return connected;
}

// ===============================
// 🌐 PORTAL
// ===============================
void WiFiManager::startPortalAsync() {

  configured = false;
  portalCancelled = false;

  prefs.begin("wifi", true);
  String ssidSaved[MAX_WIFI_NETWORKS];
  String passwordSaved[MAX_WIFI_NETWORKS];
  ssidSaved[0] = prefs.getString("ssid0", prefs.getString("ssid", ""));
  passwordSaved[0] = prefs.getString("password0", prefs.getString("password", ""));
  for (uint8_t i = 1; i < MAX_WIFI_NETWORKS; ++i) {
    ssidSaved[i] = prefs.getString(("ssid" + String(i)).c_str(), "");
    passwordSaved[i] = prefs.getString(("password" + String(i)).c_str(), "");
  }
  int offsetSaved = prefs.getInt("offset", DEFAULT_TIMEZONE_OFFSET);
  int offsetMode = prefs.getInt("offsetMode", 1);
  const int safeOffsetHours = offsetSaved >= -14 && offsetSaved <= 14
    ? offsetSaved : DEFAULT_TIMEZONE_OFFSET;
  int offsetMinutesSaved =
    prefs.getInt("offsetMinutes", safeOffsetHours * 60);
  prefs.end();
  cachedOffsetMinutes = sanitizeTimezoneOffsetMinutes(offsetMode == 1
    ? offsetMinutesSaved
    : safeOffsetHours * 60);
  timezoneLoaded = true;
  autoTimezoneNeedsDetection = offsetMode == 1;
  autoTimezoneDetectionOk = offsetMode != 1;

  loadPrefs();

  // Bring the AP up before doing any optional station work. This makes the
  // setup network appear quickly and lets captive-portal detection begin.
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP("ClockSetup", "12345678");
  delay(150);
  dnsServer.setErrorReplyCode(DNSReplyCode::NoError);
  dnsServer.start(53, "*", WiFi.softAPIP());
  portalRunning = true;

  server.on("/scan", HTTP_GET, [this]() {
    sendNetworkScan();
  });

  // Common Android, Apple, Windows, and Firefox connectivity-check paths.
  // Redirecting them causes the operating system to show its captive-portal
  // window automatically after the user joins ClockSetup.
  const char* captivePortalPaths[] = {
    "/generate_204", "/gen_204", "/hotspot-detect.html",
    "/library/test/success.html", "/connecttest.txt",
    "/ncsi.txt", "/canonical.html", "/success.txt"
  };
  for (const char* path : captivePortalPaths) {
    server.on(path, HTTP_ANY, [this]() { redirectToPortal(); });
  }

  server.on("/update", HTTP_GET, [this]() {
    String html;
    html.reserve(2048);
    html = R"====(
<html>
<head>
<meta name="viewport" content="width=device-width, initial-scale=1">
<style>
body { font-family: Arial; padding:20px; }
button { padding:10px 20px; font-size:16px; margin-right:8px; }
button:disabled { background:#aaa; color:#666; cursor:not-allowed; }
input { margin:8px 0; }
.file-input {
  position:absolute;
  width:1px;
  height:1px;
  opacity:0;
}
.file-button {
  display:inline-block;
  padding:4px 12px;
  margin:8px 8px 8px 0;
  border:1px solid #888;
  background:#eee;
  cursor:pointer;
}
</style>
</head>
<body>
<h2>Firmware Update</h2>
)====";

    html += "<p>FW:";
    html += FIRMWARE_VERSION;
    html += "</p>";

    html += R"====(
<form id='updateForm' method='POST' action='/update' enctype='multipart/form-data'>
  Select firmware file:<br>
  <input class='file-input' id='firmwareFile' type='file' name='update' accept='.bin' required>
  <label class='file-button' for='firmwareFile'>Choose File</label>
  <span id='fileName'>No file chosen</span>
  <br><br>
  <button id='updateButton' type='submit'>Upload Firmware</button>
  <button type='button' onclick="window.location.href='/'">Back to Setup</button>
</form>
<script>
document.getElementById('firmwareFile').addEventListener('change', function() {
  document.getElementById('fileName').textContent =
    this.files.length ? this.files[0].name : 'No file chosen';
});
document.getElementById('updateForm').addEventListener('submit', function() {
  const button = document.getElementById('updateButton');
  button.disabled = true;
  button.textContent = 'Uploading...';
});
</script>
</body>
</html>
)====";

    server.send(200, "text/html", html);
  });

  server.on("/manual", HTTP_GET, [this]() {
    String html;
    html.reserve(3072);
    html = R"====(
<html>
<head>
<meta name="viewport" content="width=device-width, initial-scale=1">
<style>
body { font-family: Arial; padding:20px; line-height:1.45; }
button { padding:10px 20px; font-size:16px; }
h2 { margin-top:0; }
h3 { margin-bottom:4px; }
p { margin-top:4px; }
</style>
</head>
<body>
<h2>Portal Manual</h2>

<h3>Wi-Fi Setup</h3>
<p>Save up to three Wi-Fi networks. The clock scans for them and connects to the strongest available network. Only 2.4 GHz Wi-Fi networks are compatible.</p>
<p>A saved slot shows its SSID in gray and its password as dots. Press <b>Edit</b> to change it, or <b>Clear</b> to empty the slot. Changes take effect only after pressing Save.</p>

<h3>Auto sync time</h3>
<p>When enabled, the clock sets its time from the internet and applies the selected UTC offset. Turn it off to use <b>Manual time</b>; enter the time as HHMM, for example 0930.</p>

<h3>Time zone</h3>
<p>Select <b>Auto (IP)</b> to detect the time zone from your internet connection, or choose a fixed UTC offset. This setting is disabled when manual time is selected.</p>

<h3>Update time</h3>
<p>Choose Standard to update every hour or Battery saver to update every six hours. This setting is hidden when manual time is selected.</p>

<h3>Brightness</h3>
<p>Select Low, Medium, or High display brightness.</p>

<h3>Display always on</h3>
<p>Standard sleeps from 00:00 to 06:00. Always on stays on all day. Battery saver and Off retain their normal behavior.</p>

<h3>Misc Options</h3>
<p>Press Misc Options to choose the clock date language, 12- or 24-hour time, Celsius or Fahrenheit, and a 4- or 8-second clock wake time. Press Save on the setup page to store these choices.</p>

<h3>Save</h3>
<p>Press Save to store the settings. The clock reboots after saving.</p>

<h3>Clear all settings</h3>
<p>Erases saved Wi-Fi networks, time settings, alarms, reminders, Bluetooth pairings, and battery settings, then restarts the clock.</p>

<h3>Firmware Update</h3>
<p>Use this page to select and upload a compatible .bin firmware file, then wait for the update to finish.</p>

<br><button type='button' onclick="window.location.href='/'">Back to Setup</button>
</body>
</html>
)====";

    server.send(200, "text/html", html);
  });

  server.on("/", [this, ssidSaved, passwordSaved, offsetSaved, offsetMode]() {
    String html;
    // Avoid repeated heap reallocations while building the full setup page.
    html.reserve(9216);
    html = R"====(
<html>
<head>
<meta name="viewport" content="width=device-width, initial-scale=1">
<style>
body { font-family: Arial; padding:20px; }

input:not([type='checkbox']), select {
  width:100%;
  max-width:300px;
  padding:8px;
  margin:8px 0;
}

input[type='checkbox'] {
  width:auto;
  max-width:none;
  padding:0;
  margin-left:8px;
  transform:scale(1.1);
}

button { padding:10px 20px; font-size:16px; }
.form-actions { display:flex; gap:14px; align-items:center; margin-top:14px; }
.cancel-button { background:#eee; color:#111; border:1px solid #777; }
.restore-defaults-button {
  padding:10px 20px;
  border:1px solid #a61b1b;
  border-radius:4px;
  background:#b42318;
  color:#fff;
  font-size:16px;
  cursor:pointer;
}
.restore-defaults-button:hover { background:#8f1c13; }
.restore-defaults-button:focus-visible {
  outline:3px solid #f5b7b1;
  outline-offset:2px;
}
.danger-zone {
  max-width:420px;
  padding:16px;
  border:1px solid #f1b5b0;
  border-radius:6px;
  background:#fff6f5;
}
.danger-zone h3 { margin:0 0 8px; color:#8f1c13; }
.danger-zone p { margin:0 0 14px; line-height:1.4; }
.portal-link {
  display:inline-block;
  min-width:180px;
  padding:12px 16px;
  margin:8px 0;
  border:1px solid #666;
  border-radius:4px;
  background:#eee;
  color:#111;
  font-size:16px;
  text-align:center;
  text-decoration:none;
}
.network-scan {
  max-width:420px;
  padding:12px;
  margin:0 0 16px;
  border:1px solid #ccc;
  border-radius:6px;
  background:#f7f7f7;
}
.network-scan button { margin:4px 0 0 8px; }
.scan-status { margin-top:6px; color:#555; font-size:14px; }
.wifiNetwork input[readonly] {
  background:#eee;
  color:#777;
  border-color:#ccc;
}
.slot-actions { display:flex; gap:8px; margin:4px 0 8px; }
.slot-actions button { padding:7px 14px; font-size:14px; }
.slot-status { margin:2px 0 8px; color:#666; font-size:14px; }
.misc-options { max-width:420px; margin:12px 0 20px; padding:12px;
  border:1px solid #ccc; border-radius:6px; background:#f7f7f7; }
)====";

    if (syncTimeCached) {
      html += "#manualBlock { display:none; }";
    } else {
      html += "#updateTimeBlock { display:none; }";
    }

    html += R"====(
</style>
</head>
<body>

<h2>Wi-Fi Setup</h2>

<form id='setupForm' action='/save' method='POST'>
)====";

    html += R"====(
<div class='network-scan'>
  <strong>Available Wi-Fi networks</strong><br>
  <select id='scannedNetworks' aria-label='Available Wi-Fi networks'>
    <option value=''>Scanning...</option>
  </select>
  <button id='rescanButton' type='button'>Scan again</button>
  <div id='scanStatus' class='scan-status' aria-live='polite'>Looking for nearby networks...</div>
</div>
)====";
    html += "Select Wi-Fi network to edit:<br><select id='wifiSlotSelector'>";
    for (uint8_t i = 0; i < MAX_WIFI_NETWORKS; ++i) {
      html += "<option value='" + String(i) + "'>Wi-Fi network " + String(i + 1);
      if (!ssidSaved[i].isEmpty()) html += " (saved)";
      html += "</option>";
    }
    html += "</select><br>";
    for (uint8_t i = 0; i < MAX_WIFI_NETWORKS; ++i) {
      const bool slotOccupied = !ssidSaved[i].isEmpty();
      html += "<div class='wifiNetwork";
      if (slotOccupied) html += " occupied-slot";
      html += "' data-slot='" + String(i) + "'";
      if (i != 0) html += " style='display:none'";
      html += ">";
      html += "<h3>Wi-Fi network " + String(i + 1) + "</h3>";
      html += "SSID:<br><input id='ssid" + String(i) + "' class='ssidInput' name='ssid" + String(i) + "' maxlength='32' value='" + escapeHtmlAttribute(ssidSaved[i]) + "'";
      if (slotOccupied) html += " readonly";
      html += "><br>";
      html += "Password:<br><input id='password" + String(i) + "' class='passwordInput' name='password" + String(i) + "' type='password' maxlength='64'";
      if (slotOccupied) {
        if (!passwordSaved[i].isEmpty()) html += " value='********' data-masked='true'";
        html += " readonly";
      }
      html += "><br>";
      html += "<input id='clearSlot" + String(i) + "' name='clearSlot" + String(i) + "' type='hidden' value='0'>";
      html += "<div id='slotStatus" + String(i) + "' class='slot-status'>";
      html += slotOccupied ? "Saved network" : "Empty slot";
      html += "</div>";
      if (slotOccupied) {
        html += "<div class='slot-actions'>";
        html += "<button id='editSlot" + String(i) + "' type='button' onclick='editWifiSlot(" + String(i) + ")'>Edit</button>";
        html += "<button id='clearSlotButton" + String(i) + "' type='button' onclick='clearWifiSlot(" + String(i) + ")'>Clear</button>";
        html += "</div>";
      }
      html += "</div>";
    }
    html += "<br>";

    html += "Auto sync time:<input type='checkbox' id='syncTime' name='syncTime' ";
    if (syncTimeCached) html += "checked";
    html += "><br><br>";

    html += "Time zone:<br><select id='offset' name='offset'>";

    html += "<option value='auto' ";
    if (offsetMode == 1) html += "selected";
    html += ">Auto (IP)</option>";

    int offs[] = { -8, -5, -3, 0, 1, 2, 3, 5, 8, 9, 10 };
    const char* labels[] = {
      "UTC-8 LA", "UTC-5 NY", "UTC-3 Uruguay",
      "UTC+0 London", "UTC+1 EU", "UTC+2 Cairo",
      "UTC+3 Moscow", "UTC+5 Karachi", "UTC+8 China",
      "UTC+9 Japan", "UTC+10 Sydney"
    };

    for (int i = 0; i < 11; i++) {
      html += "<option value='" + String(offs[i]) + "'";
      if (offsetMode == 0 && offsetSaved == offs[i]) html += " selected";
      html += ">" + String(labels[i]) + "</option>";
    }

    html += "</select><br><br>";

    html += "<div id='updateTimeBlock'>";
    html += "Update time:<br><select id='syncInterval' name='syncInterval'>";
    html += "<option value='" + String(STANDARD_SYNC_INTERVAL_SECONDS) + "'";
    if (syncIntervalSecondsCached != BATTERY_SAVER_SYNC_INTERVAL_SECONDS) {
      html += " selected";
    }
    html += ">Standard (1h)</option>";
    html += "<option value='" + String(BATTERY_SAVER_SYNC_INTERVAL_SECONDS) + "'";
    if (syncIntervalSecondsCached == BATTERY_SAVER_SYNC_INTERVAL_SECONDS) {
      html += " selected";
    }
    html += ">Battery saver (6h)</option>";
    html += "</select><br><br></div>";

    html += "<div id='manualBlock'>";
    html += "Manual time (HHMM):<br>";
    html += "<input id='manualTime' name='manualTime' type='text' inputmode='numeric' maxlength='4' placeholder='HHMM' autocomplete='off'>";
    html += "<div id='manualTimeError' style='display:none;color:#b00020;margin-top:4px'>Valid values are from 0000 to 2359.</div><br><br>";
    html += "</div>";

    html += "Brightness:<br><select name='brightness'>";

    html += "<option value='1' ";
    if (brightnessCached == 1) html += "selected";
    html += ">Low</option>";

    html += "<option value='2' ";
    if (brightnessCached == 2) html += "selected";
    html += ">Medium</option>";

    html += "<option value='3' ";
    if (brightnessCached == 3) html += "selected";
    html += ">High</option>";

    html += "</select><br><br>";

    html += "Display always on:<br><select id='displayMode' name='displayMode'>";
    const char* displayModeLabels[] = { "Standard", "Battery saver", "Off", "Always on" };
    const uint8_t displayModeOrder[] = { 2, 1, 0, 3 };
    for (uint8_t i = 0; i < 4; ++i) {
      const uint8_t mode = displayModeOrder[i];
      html += "<option value='" + String(mode) + "'";
      if (displayModeCached == mode) html += " selected";
      html += ">" + String(displayModeLabels[mode]) + "</option>";
    }
    html += "</select><br><br>";

    html += "<div id='screenSaverStyleBlock'";
    if (displayModeCached == 2) html += " hidden";
    html += ">";
    html += "Screensaver style:<br><select name='screenSaverStyle'>";
    html += "<option value='analog'";
    if (analogScreenSaverCached) html += " selected";
    html += ">Analog</option><option value='digital'";
    if (!analogScreenSaverCached) html += " selected";
    html += ">Digital</option></select><br><br>";
    html += "</div>";

    html += R"====(
<button id='miscOptionsButton' type='button' aria-controls='miscOptions' aria-expanded='false'>Misc Options</button>
<div id='miscOptions' class='misc-options' hidden>
<h3>Misc Options</h3>
<label for='timeFormat'>Time format</label><br>
<select id='timeFormat' name='timeFormat'>
)====";
    html += "<option value='24'";
    if (!use12HourTimeCached) html += " selected";
    html += ">24 hours</option><option value='12'";
    if (use12HourTimeCached) html += " selected";
    html += ">12 hours</option></select><br><br>";

    html += "<label for='tempFormat'>Temperature format</label><br>";
    html += "<select id='tempFormat' name='tempFormat'>";
    html += "<option value='C'";
    if (!useFahrenheitCached) html += " selected";
    html += ">Celsius (&deg;C)</option><option value='F'";
    if (useFahrenheitCached) html += " selected";
    html += ">Fahrenheit (&deg;F)</option></select><br><br>";

    html += "<label for='dateLanguage'>Clock date language</label><br>";
    html += "<select id='dateLanguage' name='dateLanguage'>";
    html += "<option value='en'";
    if (!spanishDateCached) html += " selected";
    html += ">English</option><option value='es'";
    if (spanishDateCached) html += " selected";
    html += ">Espa&ntilde;ol</option></select><br><br>";

    html += "<label for='wakeSeconds'>Clock wake time</label><br>";
    html += "<select id='wakeSeconds' name='wakeSeconds'>";
    html += "<option value='4'";
    if (wakeDisplaySecondsCached == 4) html += " selected";
    html += ">4 seconds</option><option value='8'";
    if (wakeDisplaySecondsCached == 8) html += " selected";
    html += ">8 seconds</option></select></div><br>";

    html += "<div class='form-actions'>";
    html += "<button id='saveButton' type='submit'>Save</button>";
    html += "<button id='cancelButton' class='cancel-button' type='submit' formaction='/cancel' formmethod='POST' formnovalidate>Cancel</button>";
    html += "</div></form>";

    html += R"====(
<br><br>
<section class='danger-zone' aria-labelledby='restoreDefaultsTitle'>
  <h3 id='restoreDefaultsTitle'>Restore factory defaults</h3>
  <p>This permanently removes saved Wi-Fi networks and clock settings, then restarts the clock.</p>
  <form action='/reset' method='POST' onsubmit="return confirm('Restore factory defaults?\n\nSaved Wi-Fi networks and clock settings will be permanently removed. The clock will then restart.');">
    <button class='restore-defaults-button' type='submit'>Restore Factory Defaults</button>
  </form>
</section>
)====";

    html += "<br><br><a class='portal-link' href='/manual'>Portal Manual</a>";
    html += "<br><br><a class='portal-link' href='/update'>Firmware Update</a>";

    html += R"====(
<script>
function toggleScreenSaverStyle() {
  const displayMode = document.getElementById('displayMode');
  const styleBlock = document.getElementById('screenSaverStyleBlock');
  if (displayMode && styleBlock) styleBlock.hidden = displayMode.value === '2';
}

function toggleManualTime() {
  const sync = document.getElementById('syncTime');
  const manual = document.getElementById('manualBlock');
  const offset = document.getElementById('offset');
  const updateTime = document.getElementById('updateTimeBlock');

  if (!sync) return;
  if (manual) manual.style.display = sync.checked ? 'none' : 'block';
  if (updateTime) updateTime.style.display = sync.checked ? 'block' : 'none';
  if (offset) {
    offset.disabled = !sync.checked;
    offset.style.opacity = sync.checked ? '1' : '0.55';
  }
}

function validateManualTime() {
  const sync = document.getElementById('syncTime');
  const manualTime = document.getElementById('manualTime');
  const error = document.getElementById('manualTimeError');

  if (!manualTime || !error || (sync && sync.checked)) return true;

  const value = manualTime.value.trim();
  const valid = value === '' || (/^\d{4}$/.test(value) &&
      Number(value.slice(0, 2)) <= 23 && Number(value.slice(2, 4)) <= 59);

  error.style.display = valid ? 'none' : 'block';
  if (!valid) manualTime.focus();
  return valid;
}

function selectWifiNetworkSlot() {
  const selector = document.getElementById('wifiSlotSelector');
  if (!selector) return;

  document.querySelectorAll('.wifiNetwork').forEach(function(network) {
    network.style.display = network.dataset.slot === selector.value ? 'block' : 'none';
  });
}

function useScannedNetwork() {
  const selector = document.getElementById('scannedNetworks');
  const slot = document.getElementById('wifiSlotSelector');
  if (!selector || !slot || !selector.value) return;
  editWifiSlot(Number(slot.value));
  const input = document.querySelector(".wifiNetwork[data-slot='" + slot.value + "'] .ssidInput");
  if (input) input.value = selector.value;
}

function editWifiSlot(slot) {
  const network = document.querySelector(".wifiNetwork[data-slot='" + slot + "']");
  const ssid = document.getElementById('ssid' + slot);
  const password = document.getElementById('password' + slot);
  const status = document.getElementById('slotStatus' + slot);
  const editButton = document.getElementById('editSlot' + slot);
  if (!network || !ssid || !password) return;

  network.classList.remove('occupied-slot');
  ssid.readOnly = false;
  password.readOnly = false;
  if (password.dataset.masked === 'true') {
    password.value = '';
    password.dataset.masked = 'false';
  }
  password.placeholder = 'Leave blank to keep saved password';
  if (status) status.textContent = 'Editing saved network';
  if (editButton) editButton.disabled = true;
  ssid.focus();
}

function clearWifiSlot(slot) {
  const network = document.querySelector(".wifiNetwork[data-slot='" + slot + "']");
  const ssid = document.getElementById('ssid' + slot);
  const password = document.getElementById('password' + slot);
  const clearFlag = document.getElementById('clearSlot' + slot);
  const status = document.getElementById('slotStatus' + slot);
  const editButton = document.getElementById('editSlot' + slot);
  const clearButton = document.getElementById('clearSlotButton' + slot);
  if (!network || !ssid || !password || !clearFlag) return;

  network.classList.remove('occupied-slot');
  ssid.readOnly = false;
  password.readOnly = false;
  ssid.value = '';
  password.value = '';
  password.dataset.masked = 'false';
  password.placeholder = '';
  clearFlag.value = '1';
  if (status) status.textContent = 'Slot will be cleared when saved';
  if (editButton) editButton.disabled = true;
  if (clearButton) clearButton.disabled = true;
  ssid.focus();
}

async function scanWifiNetworks() {
  const selector = document.getElementById('scannedNetworks');
  const button = document.getElementById('rescanButton');
  const status = document.getElementById('scanStatus');
  if (!selector || !button || !status) return;

  button.disabled = true;
  button.textContent = 'Scanning...';
  status.textContent = 'Looking for nearby networks...';
  try {
    const response = await fetch('/scan', { cache: 'no-store' });
    if (!response.ok) throw new Error('scan failed');
    const networks = await response.json();
    selector.replaceChildren();
    const prompt = document.createElement('option');
    prompt.value = '';
    prompt.textContent = networks.length ? 'Select a network' : 'No networks found';
    selector.appendChild(prompt);
    networks.forEach(function(network) {
      const option = document.createElement('option');
      option.value = network.ssid;
      option.textContent = network.ssid + ' (' + network.rssi + ' dBm)';
      selector.appendChild(option);
    });
    status.textContent = networks.length
      ? networks.length + ' network' + (networks.length === 1 ? '' : 's') + ' found, strongest first.'
      : 'No networks found. Move closer to the router and scan again.';
  } catch (error) {
    status.textContent = 'Scan failed. Please try again.';
  } finally {
    button.disabled = false;
    button.textContent = 'Scan again';
  }
}

document.addEventListener("DOMContentLoaded", function() {
  const displayMode = document.getElementById('displayMode');
  const sync = document.getElementById('syncTime');
  const form = document.getElementById('setupForm');
  const manualTime = document.getElementById('manualTime');
  const saveButton = document.getElementById('saveButton');
  const cancelButton = document.getElementById('cancelButton');
  const wifiSlotSelector = document.getElementById('wifiSlotSelector');
  const scannedNetworks = document.getElementById('scannedNetworks');
  const rescanButton = document.getElementById('rescanButton');
  const miscOptionsButton = document.getElementById('miscOptionsButton');
  const miscOptions = document.getElementById('miscOptions');

  if (wifiSlotSelector) wifiSlotSelector.addEventListener('change', selectWifiNetworkSlot);
  if (scannedNetworks) scannedNetworks.addEventListener('change', useScannedNetwork);
  if (rescanButton) rescanButton.addEventListener('click', scanWifiNetworks);
  if (miscOptionsButton && miscOptions) {
    miscOptionsButton.addEventListener('click', function() {
      miscOptions.hidden = !miscOptions.hidden;
      miscOptionsButton.setAttribute('aria-expanded', String(!miscOptions.hidden));
    });
  }
  if (cancelButton) {
    cancelButton.addEventListener('click', function() {
      cancelButton.dataset.requested = 'true';
    });
  }
  if (displayMode) displayMode.addEventListener('change', toggleScreenSaverStyle);
  toggleScreenSaverStyle();
  selectWifiNetworkSlot();
  scanWifiNetworks();
  if (sync) {
    sync.addEventListener('change', toggleManualTime);
    toggleManualTime();
  }

  if (form) form.addEventListener('submit', function(event) {
    const cancelling = (event.submitter && event.submitter.id === 'cancelButton') ||
      (cancelButton && cancelButton.dataset.requested === 'true');
    if (cancelling) {
      cancelButton.disabled = true;
      cancelButton.textContent = 'Cancelling...';
      return;
    }
    if (!validateManualTime()) {
      event.preventDefault();
      return;
    }

    if (saveButton) {
      saveButton.disabled = true;
      saveButton.textContent = 'Saving...';
      saveButton.style.backgroundColor = '#999';
      saveButton.style.color = '#eee';
      saveButton.style.cursor = 'wait';
    }
  });

  if (manualTime) manualTime.addEventListener('input', validateManualTime);
});
</script>
)====";

    html += "</body></html>";

    server.send(200, "text/html", html);
  });

  server.on("/save", [this]() {
    String ssids[MAX_WIFI_NETWORKS];
    String passwords[MAX_WIFI_NETWORKS];
    bool clearSlots[MAX_WIFI_NETWORKS];
    for (uint8_t i = 0; i < MAX_WIFI_NETWORKS; ++i) {
      ssids[i] = server.arg("ssid" + String(i));
      passwords[i] = server.arg("password" + String(i));
      clearSlots[i] = server.arg("clearSlot" + String(i)) == "1";
      if (ssids[i].length() > 32) ssids[i].remove(32);
      if (passwords[i].length() > 64) passwords[i].remove(64);
    }
    String offsetStr = server.arg("offset");
    String manualTime = server.arg("manualTime");

    bool syncTime = server.hasArg("syncTime");

    // Manual mode disables the timezone control in the browser. Start from
    // the saved automatic-time preference so switching to manual time never
    // erases the UTC selection that should resume with NTP synchronization.
    String storedSsids[MAX_WIFI_NETWORKS];
    String storedPasswords[MAX_WIFI_NETWORKS];
    prefs.begin("wifi", true);
    storedSsids[0] = prefs.getString("ssid0", prefs.getString("ssid", ""));
    storedPasswords[0] = prefs.getString(
      "password0", prefs.getString("password", ""));
    for (uint8_t i = 1; i < MAX_WIFI_NETWORKS; ++i) {
      storedSsids[i] = prefs.getString(("ssid" + String(i)).c_str(), "");
      storedPasswords[i] = prefs.getString(
        ("password" + String(i)).c_str(), "");
    }
    int offset = prefs.getInt("offset", DEFAULT_TIMEZONE_OFFSET);
    int offsetMode = prefs.getInt("offsetMode", 1);
    if (offset < -14 || offset > 14) offset = DEFAULT_TIMEZONE_OFFSET;
    int offsetMinutes = sanitizeTimezoneOffsetMinutes(
      prefs.getInt("offsetMinutes", offset * 60));
    prefs.end();

    for (uint8_t i = 0; i < MAX_WIFI_NETWORKS; ++i) {
      const bool sameSavedNetwork = ssids[i] == storedSsids[i];
      const bool passwordWasMasked = passwords[i] == "********";
      if (!clearSlots[i] && sameSavedNetwork &&
          (passwordWasMasked || passwords[i].isEmpty())) {
        passwords[i] = storedPasswords[i];
      }
    }

    if (syncTime) {
      if (offsetStr == "auto") {
        // Detect after the first successful station connection.
        offsetMode = 1;
        autoTimezoneNeedsDetection = true;
        autoTimezoneDetectionOk = false;
      } else {
        offset = offsetStr.toInt();
        if (offset < -14 || offset > 14) offset = DEFAULT_TIMEZONE_OFFSET;
        offsetMinutes = offset * 60;
        offsetMode = 0;
        autoTimezoneNeedsDetection = false;
        autoTimezoneDetectionOk = true;
      }
    }

    // In manual mode, an empty field intentionally means midnight (0000).
    if (!syncTime && manualTime.length() == 0) {
      manualTime = "0000";
    }

    bool validManualTime = manualTime.length() == 4;
    for (uint8_t i = 0; i < manualTime.length(); ++i) {
      if (!isDigit(manualTime[i])) {
        validManualTime = false;
        break;
      }
    }

    if (!syncTime && validManualTime) {
      manualHour = manualTime.substring(0, 2).toInt();
      manualMinute = manualTime.substring(2, 4).toInt();
      manualTimeSet = manualHour < 24 && manualMinute < 60;
    } else {
      manualTimeSet = false;
    }

    if (!syncTime && !manualTimeSet) {
      server.send(
        400,
        "text/html",
        "<html><body><h2>Invalid manual time</h2>"
        "<p>Enter HHMM from 0000 to 2359, with minutes from 00 to 59.</p>"
        "<button onclick=\"history.back()\">Back</button></body></html>");
      return;
    }

    int brightness = server.arg("brightness").toInt();
    if (brightness < 1 || brightness > 3) brightness = DEFAULT_BRIGHTNESS;
    uint32_t requestedSyncInterval = server.arg("syncInterval").toInt();
    if (requestedSyncInterval != STANDARD_SYNC_INTERVAL_SECONDS &&
        requestedSyncInterval != BATTERY_SAVER_SYNC_INTERVAL_SECONDS) {
      requestedSyncInterval = STANDARD_SYNC_INTERVAL_SECONDS;
    }
    const uint32_t syncIntervalSeconds = syncTime ? requestedSyncInterval : 0;
    const String screenSaverStyle = server.arg("screenSaverStyle");
    const bool analogScreenSaver = screenSaverStyle == "analog" ? true :
      screenSaverStyle == "digital" ? false : analogScreenSaverCached;
    int displayMode = server.arg("displayMode").toInt();
    if (displayMode < 0 || displayMode > 3) displayMode = 0;
    const String timeFormat = server.arg("timeFormat");
    const bool use12HourTime = timeFormat == "12" ? true :
      timeFormat == "24" ? false : use12HourTimeCached;
    const String tempFormat = server.arg("tempFormat");
    const bool useFahrenheit = tempFormat == "F" ? true :
      tempFormat == "C" ? false : useFahrenheitCached;
    const String dateLanguage = server.arg("dateLanguage");
    const bool spanishDate = dateLanguage == "es" ? true :
      dateLanguage == "en" ? false : spanishDateCached;
    const String wakeSeconds = server.arg("wakeSeconds");
    const uint8_t wakeDisplaySeconds = wakeSeconds == "8" ? 8 :
      wakeSeconds == "4" ? 4 : wakeDisplaySecondsCached;

    prefs.begin("wifi", false);
    // Preserve the original keys too, so a downgrade still uses network 1.
    prefs.putString("ssid", ssids[0]);
    prefs.putString("password", passwords[0]);
    for (uint8_t i = 0; i < MAX_WIFI_NETWORKS; ++i) {
      prefs.putString(("ssid" + String(i)).c_str(), ssids[i]);
      prefs.putString(("password" + String(i)).c_str(), passwords[i]);
    }
    prefs.putInt("offset", offset);
    prefs.putInt("offsetMinutes", offsetMinutes);
    prefs.putInt("offsetMode", offsetMode);
    prefs.putInt("brightness", brightness);
    prefs.putUChar("displayMode", (uint8_t)displayMode);
    prefs.putBool("analogClock", analogScreenSaver);
    prefs.putBool("time12h", use12HourTime);
    prefs.putBool("tempF", useFahrenheit);
    prefs.putBool("dateSpanish", spanishDate);
    prefs.putUChar("wakeSecs", wakeDisplaySeconds);
    prefs.putBool("syncTime", syncTime);
    prefs.putUInt("syncInterval", syncIntervalSeconds);
    prefs.end();

    syncTimeCached = syncTime;
    syncIntervalSecondsCached = syncIntervalSeconds;
    brightnessCached = brightness;
    displayModeCached = displayMode;
    analogScreenSaverCached = analogScreenSaver;
    use12HourTimeCached = use12HourTime;
    useFahrenheitCached = useFahrenheit;
    spanishDateCached = spanishDate;
    wakeDisplaySecondsCached = wakeDisplaySeconds;
    cachedOffsetMinutes = offsetMinutes;
    timezoneLoaded = true;
    prefsLoaded = true;

    configured = true;

    server.send(200, "text/html", "<html><body><h2>Settings saved. Rebooting...</h2></body></html>");

    delay(1200);
    stopPortal();
  });

  server.on("/reset", HTTP_POST, [this]() {
    server.sendHeader("Connection", "close");
    server.send(
      200,
      "text/html",
      "<html><body><h2>Factory defaults restored. Rebooting...</h2></body></html>");

    restoreFactoryDefaults();
    display.showMessage("Resetting...");
    delay(1000);
    ESP.restart();
  });

  server.on("/cancel", HTTP_POST, [this]() {
    server.sendHeader("Connection", "close");
    server.send(
      200,
      "text/html",
      "<html><body><h2>Setup cancelled. Continuing startup...</h2></body></html>");
    portalCancelled = true;
  });

  server.on(
    "/update",
    HTTP_POST,
    [this]() {
      bool ok = otaUpdateOk && !Update.hasError();

      server.sendHeader("Connection", "close");
      server.send(
        200,
        "text/html",
        ok ? "<html><body><h2>Firmware updated successfully. Settings reset. Rebooting...</h2></body></html>"
           : "<html><body><h2>Firmware update failed.</h2></body></html>");

      if (ok) {
        clearAllApplicationPreferences();
        display.showMessage("Restarting...");
        delay(1000);
        // Also erase any station credentials retained by the ESP32 Wi-Fi stack.
        WiFi.disconnect(true, true);
        ESP.restart();
      } else {
        display.showMessage("Upgrade failed");
      }
    },
    [this]() {
      HTTPUpload& upload = server.upload();

      if (upload.status == UPLOAD_FILE_START) {
        display.on();
        display.showMessage("Upgrading...");
        otaUpdateOk = Update.begin(UPDATE_SIZE_UNKNOWN);
      } else if (upload.status == UPLOAD_FILE_WRITE) {
        if (otaUpdateOk && !Update.hasError()) {
          otaUpdateOk =
            Update.write(upload.buf, upload.currentSize) == upload.currentSize;
        }
      } else if (upload.status == UPLOAD_FILE_END) {
        if (otaUpdateOk && !Update.hasError()) {
          otaUpdateOk = Update.end(true);
        } else {
          Update.abort();
          otaUpdateOk = false;
        }
      }
    });

  server.onNotFound([this]() {
    redirectToPortal();
  });

  server.begin();
}

void WiFiManager::redirectToPortal() {
  server.sendHeader("Cache-Control", "no-store, no-cache, must-revalidate");
  server.sendHeader("Location", "http://" + WiFi.softAPIP().toString() + "/", true);
  server.send(302, "text/plain", "");
}

void WiFiManager::sendNetworkScan() {
  struct ScannedNetwork {
    String ssid;
    int rssi;
  };
  constexpr uint8_t MAX_SCAN_RESULTS = 32;
  ScannedNetwork networks[MAX_SCAN_RESULTS];
  uint8_t networkCount = 0;

  WiFi.scanDelete();
  int foundNetworks = WiFi.scanNetworks(false, false);
  if (foundNetworks == 0) {
    delay(150);
    foundNetworks = WiFi.scanNetworks(false, false);
  }

  for (int i = 0; i < foundNetworks; ++i) {
    const String ssid = WiFi.SSID(i);
    if (ssid.isEmpty()) continue;

    int existing = -1;
    for (uint8_t j = 0; j < networkCount; ++j) {
      if (networks[j].ssid == ssid) {
        existing = j;
        break;
      }
    }
    if (existing >= 0) {
      if (WiFi.RSSI(i) > networks[existing].rssi) networks[existing].rssi = WiFi.RSSI(i);
    } else if (networkCount < MAX_SCAN_RESULTS) {
      networks[networkCount++] = { ssid, WiFi.RSSI(i) };
    }
  }
  WiFi.scanDelete();

  for (uint8_t i = 1; i < networkCount; ++i) {
    ScannedNetwork current = networks[i];
    int j = i - 1;
    while (j >= 0 && networks[j].rssi < current.rssi) {
      networks[j + 1] = networks[j];
      --j;
    }
    networks[j + 1] = current;
  }

  String json;
  json.reserve(64 + networkCount * 56);
  json = '[';
  for (uint8_t i = 0; i < networkCount; ++i) {
    if (i != 0) json += ',';
    json += F("{\"ssid\":\"");
    json += escapeJsonString(networks[i].ssid);
    json += F("\",\"rssi\":");
    json += String(networks[i].rssi);
    json += '}';
  }
  json += ']';
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", json);
}

void WiFiManager::stopPortal() {
  if (!portalRunning) return;
  dnsServer.stop();
  server.stop();
  WiFi.softAPdisconnect(true);
  portalRunning = false;
}

// ===============================
// 🌦 WEATHER
// ===============================
static bool extractFirstDailyTime(const String& source, const char* key,
                                  uint8_t& hourOut, uint8_t& minuteOut) {
  const int keyStart = source.indexOf(key);
  if (keyStart < 0) return false;

  const int valueStart = source.indexOf("[\"", keyStart);
  if (valueStart < 0) return false;
  const int timeSeparator = source.indexOf('T', valueStart);
  if (timeSeparator < 0 || timeSeparator + 5 >= source.length() ||
      source.charAt(timeSeparator + 3) != ':') {
    return false;
  }

  const char hourTens = source.charAt(timeSeparator + 1);
  const char hourOnes = source.charAt(timeSeparator + 2);
  const char minuteTens = source.charAt(timeSeparator + 4);
  const char minuteOnes = source.charAt(timeSeparator + 5);
  if (hourTens < '0' || hourTens > '9' ||
      hourOnes < '0' || hourOnes > '9' ||
      minuteTens < '0' || minuteTens > '9' ||
      minuteOnes < '0' || minuteOnes > '9') {
    return false;
  }

  const uint8_t hour = (hourTens - '0') * 10 + (hourOnes - '0');
  const uint8_t minute = (minuteTens - '0') * 10 + (minuteOnes - '0');
  if (hour > 23 || minute > 59) return false;

  hourOut = hour;
  minuteOut = minute;
  return true;
}

bool WiFiManager::getWeatherAuto(float& tempOut, float& humOut,
                                 uint8_t& sunriseHourOut,
                                 uint8_t& sunriseMinuteOut,
                                 uint8_t& sunsetHourOut,
                                 uint8_t& sunsetMinuteOut) {

  if (WiFi.status() != WL_CONNECTED) return false;

  if (!weatherLocationCached) {
    // Use coordinates returned for the public IP directly. City-name geocoding
    // can select a different city with the same name and adds another failure
    // point to every fresh location lookup.
    String location;
    if (!httpGET("http://ip-api.com/json/?fields=status,city,lat,lon", location) ||
        location.indexOf("\"status\":\"success\"") < 0) return false;

    weatherLatitude = extractFloat(location, "\"lat\":");
    weatherLongitude = extractFloat(location, "\"lon\":");
    if (isnan(weatherLatitude) || isnan(weatherLongitude) ||
        weatherLatitude < -90.0f || weatherLatitude > 90.0f ||
        weatherLongitude < -180.0f || weatherLongitude > 180.0f) {
      return false;
    }

    const int cityStartKey = location.indexOf("\"city\":\"");
    if (cityStartKey >= 0) {
      const int cityStart = cityStartKey + 8;
      const int cityEnd = location.indexOf('"', cityStart);
      if (cityEnd > cityStart) lastCity = location.substring(cityStart, cityEnd);
    }
    weatherLocationCached = true;
  }

  String weather;
  String url =
    "http://api.open-meteo.com/v1/forecast?"
    "latitude="
    + String(weatherLatitude, 4) + "&longitude=" +
      String(weatherLongitude, 4) +
      "&current=temperature_2m,relative_humidity_2m"
      "&daily=sunrise,sunset&timezone=auto&forecast_days=1";

  if (!httpGET(url, weather)) return false;

  int curStart = weather.indexOf("\"current\":{");
  int curEnd = weather.indexOf("}", curStart);
  if (curStart < 0 || curEnd < 0) return false;

  String cur = weather.substring(curStart, curEnd);

  tempOut = extractFloat(cur, "\"temperature_2m\":");
  humOut = extractFloat(cur, "\"relative_humidity_2m\":");

  // Search the daily values, not daily_units: both objects contain these keys.
  const int dailyStart = weather.indexOf("\"daily\":{");
  const int dailyEnd = weather.indexOf('}', dailyStart);
  if (dailyStart < 0 || dailyEnd < 0) return false;
  const String daily = weather.substring(dailyStart, dailyEnd);

  const bool sunTimesValid =
    extractFirstDailyTime(daily, "\"sunrise\":", sunriseHourOut,
                          sunriseMinuteOut) &&
    extractFirstDailyTime(daily, "\"sunset\":", sunsetHourOut,
                          sunsetMinuteOut);

  return sunTimesValid && isfinite(tempOut) && isfinite(humOut) &&
         tempOut >= -100.0f && tempOut <= 100.0f &&
         humOut >= 0.0f && humOut <= 100.0f;
}

//weather helper
float WiFiManager::extractFloat(const String& src, const String& key) {
  int idx = src.indexOf(key);
  if (idx < 0) return NAN;

  int start = src.indexOf(":", idx);
  if (start < 0) return NAN;
  start++;

  int end = src.indexOf(",", start);
  if (end < 0) end = src.length();

  return src.substring(start, end).toFloat();
}

// ===============================
// 🕒 TIME
// ===============================
void WiFiManager::applyClockTimezone() {
  const int offset = isTimeSyncEnabled() ? getTimezoneOffsetMinutes() : 0;
  char zone[20];
  // POSIX TZ signs are reversed relative to UTC offsets; retain minutes.
  snprintf(zone, sizeof(zone), "UTC%c%d:%02d", offset < 0 ? '+' : '-',
           abs(offset) / 60, abs(offset) % 60);
  setenv("TZ", zone, 1);
  tzset();
  // Applying the zone never sets or clears the retained RTC epoch.
}

void WiFiManager::syncWithNTP() {

  // Match the proven LED-clock implementation: configTime() sets both SNTP
  // and the fixed offset subsequently used by localtime_r().
  configTime(getTimezoneOffsetMinutes() * 60, 0, "pool.ntp.org");
}

bool WiFiManager::syncNtpNow(uint32_t timeoutMs) {
  if (!isConnected() || !isTimeSyncEnabled()) return false;

  ntpSyncReceived = false;
  sntp_set_time_sync_notification_cb(onNtpTimeSync);
  syncWithNTP();

  uint32_t start = millis();
  while (!ntpSyncReceived && isConnected()) {
    if (millis() - start >= timeoutMs) return false;
    delay(50);
    yield();
  }

  if (!ntpSyncReceived) return false;

  // Auto timezone detection uses HTTPS.  Run it only after NTP has supplied a
  // valid system time, otherwise TLS may fail and leave the clock at UTC+0.
  if (autoTimezoneNeedsDetection) {
    int detectedOffsetMinutes;
    if (detectTimezoneOffsetByIP(detectedOffsetMinutes)) {
      cachedOffsetMinutes = detectedOffsetMinutes;
      prefs.begin("wifi", false);
      // Keep the old whole-hour value for backward compatibility and retain
      // the complete offset for zones such as UTC+5:30 and UTC+5:45.
      prefs.putInt("offset", cachedOffsetMinutes / 60);
      prefs.putInt("offsetMinutes", cachedOffsetMinutes);
      prefs.end();
      timezoneLoaded = true;
      autoTimezoneNeedsDetection = false;
      autoTimezoneDetectionOk = true;

      // Apply the newly detected offset immediately. There is no need to wait
      // for another response because the system already contains the UTC epoch.
      syncWithNTP();
    } else {
      // Keep the last known offset, report Auto-IP as failed, and leave the
      // request pending so the next scheduled synchronization retries it.
      autoTimezoneDetectionOk = false;
    }
  }

  return true;
}

bool WiFiManager::wasAutoTimezoneDetectionSuccessful() {
  return autoTimezoneDetectionOk;
}

void WiFiManager::applyManualTimeIfNeeded() {

  // A manual portal entry is always a displayed wall-clock time, so set the
  // system timezone to UTC+0 before converting and showing it. NTP sync uses
  // the timezone selected in the portal instead.
  if (!manualTimeSet || isTimeSyncEnabled()) return;

  static_assert(DEFAULT_MANUAL_TIMEZONE_OFFSET == 0,
                "Manual wall-clock conversion currently requires UTC+0");
  setenv("TZ", "UTC0", 1);
  tzset();

  struct tm t = {};
  t.tm_year = DEFAULT_YEAR - 1900;
  t.tm_mon = 0;
  t.tm_mday = 1;
  t.tm_hour = manualHour;
  t.tm_min = manualMinute;
  t.tm_isdst = 0;

  utils.setSystemTime(mktime(&t));
}

// ===============================
// 🌍 TIMEZONE
// ===============================
bool WiFiManager::detectTimezoneOffsetByIP(int &offsetMinutesOut) {

  String json;

  // Primary service: no TLS setup is required and the returned offset is the
  // current DST-aware UTC offset in seconds for the public IP address.
  if (httpGET(
        "http://ip-api.com/json/?fields=status,offset", json) &&
      json.indexOf("\"status\":\"success\"") >= 0) {
    int idx = json.indexOf("\"offset\":");
    if (idx >= 0) {
      int pos = idx + 9;
      while (pos < json.length() && isspace((unsigned char)json[pos])) pos++;

      int sign = 1;
      if (pos < json.length() && json[pos] == '-') {
        sign = -1;
        pos++;
      } else if (pos < json.length() && json[pos] == '+') {
        pos++;
      }

      long offsetSeconds = 0;
      bool hasDigit = false;
      bool valueInRange = true;
      while (pos < json.length() && isDigit(json[pos])) {
        hasDigit = true;
        offsetSeconds = offsetSeconds * 10L + (json[pos] - '0');
        if (offsetSeconds > 14L * 3600L) {
          valueInRange = false;
          break;
        }
        pos++;
      }

      offsetSeconds *= sign;
      if (hasDigit && valueInRange && offsetSeconds >= -14L * 3600L &&
          offsetSeconds <= 14L * 3600L && offsetSeconds % 60L == 0) {
        offsetMinutesOut = (int)(offsetSeconds / 60L);
        return true;
      }
    }
  }

  // Fallback service returns a signed HHMM string, for example -0300.
  json = "";
  if (!httpGET("https://ipapi.co/json/", json)) return false;

  int idx = json.indexOf("\"utc_offset\":\"");
  if (idx < 0) return false;

  const int offsetStart = idx + 14;
  if (json.length() < offsetStart + 5) return false;

  String off = json.substring(offsetStart, offsetStart + 5);
  if ((off[0] != '+' && off[0] != '-') ||
      !isDigit(off[1]) || !isDigit(off[2]) ||
      !isDigit(off[3]) || !isDigit(off[4])) {
    return false;
  }

  int sign = (off[0] == '-') ? -1 : 1;
  int hours = off.substring(1, 3).toInt();
  int minutes = off.substring(3, 5).toInt();
  if (hours > 14 || minutes > 59 || (hours == 14 && minutes != 0)) {
    return false;
  }

  offsetMinutesOut = sign * (hours * 60 + minutes);
  return true;
}

// ===============================
// ⚙️ BASICOS
// ===============================
void WiFiManager::handlePortal() {
  if (portalRunning) dnsServer.processNextRequest();
  server.handleClient();
}

bool WiFiManager::isConfigured() {
  return configured;
}

bool WiFiManager::isPortalCancelled() {
  return portalCancelled;
}

bool WiFiManager::isConnected() {
  return WiFi.status() == WL_CONNECTED;
}

void WiFiManager::wifiOff() {
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
}

// ===============================
// ⚙️ GETTERS
// ===============================
bool WiFiManager::isTimeSyncEnabled() {
  loadPrefs();
  return syncIntervalSecondsCached != 0;
}

void WiFiManager::setTimeSyncEnabled(bool enabled) {
  setTimeSyncIntervalSeconds(enabled ? STANDARD_SYNC_INTERVAL_SECONDS : 0);
}

uint32_t WiFiManager::getTimeSyncIntervalSeconds() {
  loadPrefs();
  return syncIntervalSecondsCached;
}

int WiFiManager::getTimezoneOffsetMinutes() {
  if (!timezoneLoaded) {
    prefs.begin("wifi", true);
    const int savedOffsetHours =
      prefs.getInt("offset", DEFAULT_TIMEZONE_OFFSET);
    const int safeOffsetHours =
      savedOffsetHours >= -14 && savedOffsetHours <= 14
        ? savedOffsetHours : DEFAULT_TIMEZONE_OFFSET;
    cachedOffsetMinutes = sanitizeTimezoneOffsetMinutes(
      prefs.getInt("offsetMinutes", safeOffsetHours * 60));
    prefs.end();
    timezoneLoaded = true;
  }
  return cachedOffsetMinutes;
}

void WiFiManager::setTimeSyncIntervalSeconds(uint32_t intervalSeconds) {
  if (intervalSeconds != 0 &&
      intervalSeconds != BATTERY_SAVER_SYNC_INTERVAL_SECONDS &&
      intervalSeconds != STANDARD_SYNC_INTERVAL_SECONDS) {
    intervalSeconds = STANDARD_SYNC_INTERVAL_SECONDS;
  }

  prefs.begin("wifi", false);
  prefs.putBool("syncTime", intervalSeconds != 0);
  prefs.putUInt("syncInterval", intervalSeconds);
  prefs.end();

  syncIntervalSecondsCached = intervalSeconds;
  syncTimeCached = intervalSeconds != 0;
  prefsLoaded = true;
}

int WiFiManager::getBrightness() {
  loadPrefs();
  return brightnessCached;
}

void WiFiManager::setBrightness(int brightness) {
  if (brightness < 1 || brightness > 3) brightness = DEFAULT_BRIGHTNESS;

  prefs.begin("wifi", false);
  prefs.putInt("brightness", brightness);
  prefs.end();

  brightnessCached = brightness;
  prefsLoaded = true;
}

uint8_t WiFiManager::getDisplayMode() {
  loadPrefs();
  return displayModeCached;
}

void WiFiManager::setDisplayMode(uint8_t mode) {
  if (mode > 3) mode = 0;

  prefs.begin("wifi", false);
  prefs.putUChar("displayMode", mode);
  prefs.end();

  displayModeCached = mode;
  prefsLoaded = true;
}

bool WiFiManager::getAnalogScreenSaver() {
  loadPrefs();
  return analogScreenSaverCached;
}

void WiFiManager::setAnalogScreenSaver(bool analog) {
  loadPrefs();
  prefs.begin("wifi", false);
  prefs.putBool("analogClock", analog);
  prefs.end();
  analogScreenSaverCached = analog;
}

bool WiFiManager::getUse12HourTime() {
  loadPrefs();
  return use12HourTimeCached;
}

void WiFiManager::setUse12HourTime(bool use12Hour) {
  prefs.begin("wifi", false);
  prefs.putBool("time12h", use12Hour);
  prefs.end();
  use12HourTimeCached = use12Hour;
  prefsLoaded = true;
}

bool WiFiManager::getUseFahrenheit() {
  loadPrefs();
  return useFahrenheitCached;
}

bool WiFiManager::getSpanishDate() {
  loadPrefs();
  return spanishDateCached;
}

void WiFiManager::setUseFahrenheit(bool useFahrenheit) {
  prefs.begin("wifi", false);
  prefs.putBool("tempF", useFahrenheit);
  prefs.end();
  useFahrenheitCached = useFahrenheit;
  prefsLoaded = true;
}

uint8_t WiFiManager::getWakeDisplaySeconds() {
  loadPrefs();
  return wakeDisplaySecondsCached;
}

void WiFiManager::setWakeDisplaySeconds(uint8_t seconds) {
  if (seconds != 4 && seconds != 8) seconds = DEFAULT_WAKE_DISPLAY_SECONDS;
  prefs.begin("wifi", false);
  prefs.putUChar("wakeSecs", seconds);
  prefs.end();
  wakeDisplaySecondsCached = seconds;
  prefsLoaded = true;
}
