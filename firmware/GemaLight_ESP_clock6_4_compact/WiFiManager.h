#ifndef WIFI_MANAGER_H
#define WIFI_MANAGER_H

#include <Arduino.h>
#include <deafultValues.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <Preferences.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <time.h>
#include <HTTPClient.h>
#include <Update.h>

class WiFiManager {

public:
  WiFiManager();

  // 📶
  bool tryReconnect(unsigned long timeoutMs = 5000);

  // 🌐 Portal
  void startPortalAsync();
  void stopPortal();
  void handlePortal();

  // ⚙️ Estado
  bool isConnected();
  bool isConfigured();
  bool isPortalCancelled();

  // 🕒 Tiempo
  void applyManualTimeIfNeeded();
  void applyClockTimezone();
  bool syncNtpNow(uint32_t timeoutMs = 7000);
  bool wasAutoTimezoneDetectionSuccessful();

  // 🌦 Clima
  bool getWeatherAuto(float& tempOut, float& humOut,
                      uint8_t& sunriseHourOut, uint8_t& sunriseMinuteOut,
                      uint8_t& sunsetHourOut, uint8_t& sunsetMinuteOut);
  String lastCity = "";

  // ⚙️ Config (cacheados)
  bool isTimeSyncEnabled();
  void setTimeSyncEnabled(bool enabled);
  uint32_t getTimeSyncIntervalSeconds();
  void setTimeSyncIntervalSeconds(uint32_t intervalSeconds);
  int getTimezoneOffsetMinutes();
  int getBrightness();
  void setBrightness(int brightness);
  uint8_t getDisplayMode();
  void setDisplayMode(uint8_t mode);
  bool getAnalogScreenSaver();
  void setAnalogScreenSaver(bool analog);
  bool getUse12HourTime();
  void setUse12HourTime(bool use12Hour);
  bool getUseFahrenheit();
  bool getSpanishDate();
  void setUseFahrenheit(bool useFahrenheit);
  uint8_t getWakeDisplaySeconds();
  void setWakeDisplaySeconds(uint8_t seconds);

  // 🔋 Energía
  void wifiOff();
  int scanNearbyNetworks(String* ssids, int* rssis, uint8_t maxNetworks);
  void restoreFactoryDefaults();

private:
  static constexpr uint8_t MAX_WIFI_NETWORKS = 3;

  Preferences prefs;
  WebServer server{ 80 };
  DNSServer dnsServer;

  bool configured = false;
  bool portalCancelled = false;
  bool portalRunning = false;

    // =========================
  // 🔄 OTA update
  // =========================
  bool otaUpdateOk = false;

  // =========================
  // 📦 CACHE DE PREFERENCIAS
  // =========================
  bool syncTimeCached = true;
  uint32_t syncIntervalSecondsCached = STANDARD_SYNC_INTERVAL_SECONDS;
  int brightnessCached = DEFAULT_BRIGHTNESS;
  uint8_t displayModeCached = 2;
  bool analogScreenSaverCached = false;
  bool use12HourTimeCached = false;
  bool useFahrenheitCached = false;
  bool spanishDateCached = false;
  uint8_t wakeDisplaySecondsCached = DEFAULT_WAKE_DISPLAY_SECONDS;

  bool prefsLoaded = false;
  bool weatherLocationCached = false;
  float weatherLatitude = 0.0f;
  float weatherLongitude = 0.0f;

  void loadPrefs();

  // =========================
  // 🕒 Manual time
  // =========================
  bool manualTimeSet = false;
  int manualHour = -1;
  int manualMinute = -1;

  // =========================
  // 🌍 Timezone cache
  // =========================
  int cachedOffsetMinutes = DEFAULT_TIMEZONE_OFFSET * 60;
  bool timezoneLoaded = false;
  bool autoTimezoneNeedsDetection = false;
  bool autoTimezoneDetectionOk = true;

  // =========================
  // 🔧 Helpers
  // =========================
  bool connect(uint32_t timeoutMs);
  bool connectToNetwork(const String& ssid, const String& password,
                         uint32_t timeoutMs);
  void redirectToPortal();
  void sendNetworkScan();
  bool httpGET(const String& url, String& response);
  float extractFloat(const String& src, const String& key);

  // =========================
  // 🕒 Time
  // =========================
  void syncWithNTP();
  bool detectTimezoneOffsetByIP(int &offsetMinutesOut);
};

extern WiFiManager wifi;

#endif
