#include "DisplayManager.h"
#include "WiFiManager.h"
#include "Utils.h"
#include "Reminders.h"
#include "esp_sleep.h"
#include "driver/gpio.h"
#include <time.h>

enum ResetChoice : uint8_t {
  RESET_CHOICE_NO,
  RESET_CHOICE_YES,
  RESET_CHOICE_RESTORE_SETTINGS
};

constexpr uint32_t RESTORE_SETTINGS_HOLD_MS = 5000;
constexpr uint32_t CLEAR_REMINDERS_HOLD_MS = 5000;
constexpr uint32_t CLEAR_REMINDERS_NOTICE_MS = 2000;

// ---------------- Configuración ----------------
uint8_t brightlevel = DEFAULT_BRIGHTNESS;
uint16_t numberOfSyncs = 0;
int64_t wakeStartUs = 0;
int64_t lastLoopUs = 0;
int64_t nextClockSecondCheckUs = 0;
int8_t lastClockDisplayedSecond = -1;
bool deviceAwake = true;
bool wifiConnected = false;
uint8_t menuSelectedIndex = 0;
uint8_t settingsSelectedIndex = 0;
uint8_t miscSelectedIndex = 0;
uint8_t aboutSelectedIndex = 0;
uint8_t timerMinutes = 0;
bool alarmEnabled = false;
bool alarmOneTime = false;
enum AlarmMode : uint8_t { ALARM_OFF, ALARM_ON, ALARM_ONCE };
uint8_t pendingAlarmMode = ALARM_OFF;
uint8_t alarmHour = 7;
uint8_t alarmMinute = 0;
uint8_t pendingAlarmHour = 7;
uint8_t pendingAlarmMinute = 0;
uint8_t alarmEditField = 0;
int alarmLastFiredDateKey = -1;
bool menuActive = false;
bool menuSettingsActive = false;
bool menuMiscActive = false;
bool menuAboutActive = false;
int8_t miscEditingIndex = -1;
bool pendingMiscOption = false;
bool menuEditingTimer = false;
bool menuEditingAlarm = false;
bool menuEditingDisplayMode = false;
bool menuChoosingScreenSaverStyle = false;
bool pendingAnalogScreenSaver = false;
bool analogScreenSaver = false;
bool menuEditingBrightness = false;
bool menuEditingTimeSync = false;
bool menuEditingTime = false;
bool menuEditingDate = false;
bool menuEditingBatteryCapacity = false;
bool menuEditingFlashlightColor = false;
bool menuConfirmingReset = false;
ResetChoice pendingResetChoice = RESET_CHOICE_NO;
uint32_t restoreSettingsHoldStartedMs = 0;
uint8_t pendingDisplayMode = 0;
uint8_t pendingBrightness = DEFAULT_BRIGHTNESS;
uint32_t pendingTimeSyncIntervalSeconds = STANDARD_SYNC_INTERVAL_SECONDS;
uint8_t timeEditField = 0;
uint8_t dateEditField = 0;
uint8_t editHour = 0;
uint8_t editMinute = 0;
uint8_t editSecond = 0;
uint8_t editDay = 1;
uint8_t editMonth = 1;
int editYear = DEFAULT_YEAR;
uint16_t pendingBatteryCapacityMah = 500;
bool buttonWasDown = false;
bool wakeButtonReleasePending = false;
uint32_t wakeButtonReleasedMs = 0;
bool singleButtonAdvanceArmed = false;
uint32_t singleButtonHoldStartedMs = 0;
uint32_t singleButtonHoldLastRepeatMs = 0;
uint32_t menuLastPressMs = 0;
uint32_t menuLastActivityMs = 0;
uint32_t editUpHoldStartedMs = 0;
uint32_t editUpHoldLastChangeMs = 0;
uint32_t editDownHoldStartedMs = 0;
uint32_t editDownHoldLastChangeMs = 0;
int64_t customAwakeDurationUs = 0;
int64_t customAwakeUntilUs = 0;
bool timerAlarmActive = false;
bool timerAlarmOutputOn = false;
bool reminderAlertActive = false;
bool reminderAlertButtonArmed = false;
uint32_t reminderAlertReleaseMs = 0;
bool reminderSyncRawDown = false;
bool reminderSyncButtonDown = false;
uint32_t reminderSyncButtonChangedMs = 0;
uint32_t reminderSyncHoldStartedMs = 0;
uint32_t reminderClearNoticeMs = 0;
bool flashlightActive = false;
bool flashlightSOS = false;
bool flashlightButtonRawDown = false;
bool flashlightButtonDown = false;
uint32_t flashlightButtonChangedMs = 0;
uint32_t sosStartedMs = 0;
bool aboutInfoActive = false;
bool weatherInfoActive = false;
bool calendarActive = false;
bool calendarButtonRawDown = false;
bool calendarButtonDown = false;
uint32_t calendarButtonChangedMs = 0;
uint32_t calendarLastActivityMs = 0;
bool calendarHoldActive = false;
uint32_t calendarHoldStartedMs = 0;
uint32_t calendarLastRepeatMs = 0;
bool calendarDateValid = false;
int calendarTodayYear = 0;
uint8_t calendarTodayMonth = 0;
uint8_t calendarTodayDay = 0;
int calendarViewYear = 0;
uint8_t calendarViewMonth = 0;
uint8_t calendarViewDay = 0;
bool ledTestActive = false;
constexpr uint8_t WIFI_TEST_NETWORKS_PER_PAGE = 3;
constexpr uint8_t WIFI_TEST_MAX_PAGES = 3;
constexpr uint8_t WIFI_TEST_MAX_NETWORKS =
  WIFI_TEST_NETWORKS_PER_PAGE * WIFI_TEST_MAX_PAGES;
bool wifiTestActive = false;
uint8_t wifiTestPage = 0;
uint8_t wifiTestNetworkCount = 0;
uint8_t wifiTestPageCount = 0;
String wifiTestSsids[WIFI_TEST_MAX_NETWORKS];
int wifiTestRssis[WIFI_TEST_MAX_NETWORKS];
uint8_t ledTestColor = 0;
uint32_t ledTestLastChangeMs = 0;
bool chronographActive = false;
bool chronographRunning = false;
bool chronographButtonWasDown = false;
bool chronographIgnoreInitialRelease = false;
bool chronographHoldHandled = false;
bool chronographDisplayDimmed = false;
uint32_t chronographButtonPressedMs = 0;
uint32_t chronographButtonReleasedMs = 0;
uint32_t chronographLastActivityMs = 0;
uint32_t chronographLastDisplayedSecond = UINT32_MAX;
int64_t chronographAccumulatedUs = 0;
int64_t chronographRunStartedUs = 0;
enum DisplayMode : uint8_t {
  DISPLAY_MODE_STANDARD,
  DISPLAY_MODE_BATTERY_SAVE,
  DISPLAY_MODE_OFF,
  DISPLAY_MODE_ALWAYS_ON
};
uint8_t displayMode = DISPLAY_MODE_STANDARD;
uint8_t wakeDisplaySeconds = DEFAULT_WAKE_DISPLAY_SECONDS;
bool screenSaverActive = false;
uint8_t screenSaverPosition = 0;
int64_t screenSaverStartUs = 0;
int32_t lastScreenSaverMinuteKey = -1;
int64_t nextSyncUs = 0;
uint32_t timerAlarmStartMs = 0;
uint32_t timerAlarmLastToggleMs = 0;

// Clima
float weatherTemp = -1000;
float weatherHum = -1000;
uint8_t weatherSunriseHour = 0;
uint8_t weatherSunriseMinute = 0;
uint8_t weatherSunsetHour = 0;
uint8_t weatherSunsetMinute = 0;
bool weatherInfoValid = false;
// Clock visibility is separate from the last successful menu snapshot.
bool clockWeatherVisible = false;
int weatherUpdateYear = 0;
uint8_t weatherUpdateMonth = 0;
uint8_t weatherUpdateDay = 0;
uint8_t weatherUpdateHour = 0;
uint8_t weatherUpdateMinute = 0;

// Keep the last successful NTP time and date for the bottom-row age label.
bool lastSyncTimeValid = false;
uint8_t lastSyncHour = 0;
uint8_t lastSyncMinute = 0;
int lastSyncYear = -1;
int lastSyncDayOfYear = -1;

const char* const menuItems[] = {
  "TIMER",
  "FLASHLIGHT",
  "STOPWATCH",
  "ALARM",
  "REMINDER SYNC",
  "WEATHER INFO",
  "CALENDAR",
  "SETTINGS",
  "BACK"
};

const uint8_t MENU_ITEM_COUNT = sizeof(menuItems) / sizeof(menuItems[0]);

const char* const settingsMenuItems[] = {
  "BRIGHTNESS",
  "DISPLAY ALWAYS ON",
  "UPDATE TIME",
  "SET DATE",
  "SET TIME",
  "MISC",
  "ABOUT",
  "BACK"
};

const uint8_t SETTINGS_MENU_ITEM_COUNT =
  sizeof(settingsMenuItems) / sizeof(settingsMenuItems[0]);

const char* const miscMenuItems[] = {
  "TIME FORMAT",
  "TEMP FORMAT",
  "CLOCK WAKE TIME",
  "BACK"
};

const uint8_t MISC_MENU_ITEM_COUNT =
  sizeof(miscMenuItems) / sizeof(miscMenuItems[0]);

const char* const aboutMenuItems[] = {
  "DEVICE INFO",
  "WIFI TEST",
  "AUDIO TEST",
  "LED TEST",
  "RESET",
  "BACK"
};

const uint8_t ABOUT_MENU_ITEM_COUNT =
  sizeof(aboutMenuItems) / sizeof(aboutMenuItems[0]);

enum MenuItem : uint8_t {
  MENU_TIMER,
  MENU_FLASHLIGHT,
  MENU_CHRONOGRAPH,
  MENU_ALARM,
  MENU_REMINDER_SYNC,
  MENU_WEATHER_INFO,
  MENU_CALENDAR,
  MENU_SETTINGS,
  MENU_BACK
};

enum SettingsMenuItem : uint8_t {
  SETTINGS_BRIGHTNESS,
  SETTINGS_DISPLAY_ALWAYS_ON,
  SETTINGS_UPDATE_TIME,
  SETTINGS_SET_DATE,
  SETTINGS_SET_TIME,
  SETTINGS_MISC,
  SETTINGS_ABOUT,
  SETTINGS_BACK
};

enum MiscMenuItem : uint8_t {
  MISC_TIME_FORMAT,
  MISC_TEMP_FORMAT,
  MISC_WAKE_TIME,
  MISC_BACK
};

enum AboutMenuItem : uint8_t {
  ABOUT_DEVICE_INFO,
  ABOUT_WIFI_TEST,
  ABOUT_AUDIO_TEST,
  ABOUT_LED_TEST,
  ABOUT_RESET,
  ABOUT_BACK
};

enum DateEditField : uint8_t {
  DATE_EDIT_MONTH,
  DATE_EDIT_DAY,
  DATE_EDIT_YEAR
};

enum SleepWakePurpose : uint8_t {
  WAKE_FOR_SYNC,
  WAKE_FOR_COUNTDOWN,
  WAKE_FOR_SCREENSAVER
};

SleepWakePurpose sleepWakePurpose = WAKE_FOR_SYNC;

void setActiveBatteryLoad() {
}

// Wi-Fi, the setup access point, and OTA update use substantially more power
// than normal clock operation. USB power always permits them; on battery they
// require a level strictly above the configured 20% reserve.
bool canUseWirelessPower() {
  const float powerInputVoltage = utils.readPowerInputVoltage();
  if (utils.isUsbConnected(powerInputVoltage)) return true;
  const float batteryVoltage =
    powerInputVoltage + BATTERY_VOLTAGE_CORRECTION_V;
  return utils.getBatteryPercent(batteryVoltage) >
    MIN_BATTERY_PERCENT_FOR_WIFI;
}

void armSingleButtonWait() {
  singleButtonAdvanceArmed = true;
  menuLastPressMs = millis();
  menuLastActivityMs = menuLastPressMs;
}

// =======================================================
// Clima
// =======================================================
bool updateWeather() {
  float t, h;
  uint8_t sunriseHour, sunriseMinute, sunsetHour, sunsetMinute;
  if (!wifi.getWeatherAuto(t, h, sunriseHour, sunriseMinute,
                           sunsetHour, sunsetMinute)) {
    return false;
  }

  struct tm updateTime = {};
  if (!utils.getClockTime(updateTime, wifi.isTimeSyncEnabled())) return false;

  weatherTemp = t;
  weatherHum = h;
  weatherSunriseHour = sunriseHour;
  weatherSunriseMinute = sunriseMinute;
  weatherSunsetHour = sunsetHour;
  weatherSunsetMinute = sunsetMinute;
  weatherUpdateYear = updateTime.tm_year + 1900;
  weatherUpdateMonth = updateTime.tm_mon + 1;
  weatherUpdateDay = updateTime.tm_mday;
  weatherUpdateHour = updateTime.tm_hour;
  weatherUpdateMinute = updateTime.tm_min;
  weatherInfoValid = true;
  return true;
}

// =======================================================
// NTP
// =======================================================
void scheduleNextSync() {
  const uint32_t intervalSeconds = wifi.getTimeSyncIntervalSeconds();
  nextSyncUs = intervalSeconds == 0 ? 0 :
    esp_timer_get_time() + ((int64_t)intervalSeconds * 1000000LL);
}

void recordLastSyncTime() {
  struct tm syncedTime;
  if (!getLocalTime(&syncedTime, 100)) return;

  lastSyncHour = syncedTime.tm_hour;
  lastSyncMinute = syncedTime.tm_min;
  lastSyncYear = syncedTime.tm_year;
  lastSyncDayOfYear = syncedTime.tm_yday;
  lastSyncTimeValid = true;
}

int8_t getLastSyncAgeDays(const struct tm& currentTime) {
  if (!lastSyncTimeValid || currentTime.tm_year < lastSyncYear ||
      currentTime.tm_year > lastSyncYear + 1) return -1;

  int days = currentTime.tm_yday - lastSyncDayOfYear;
  if (currentTime.tm_year > lastSyncYear) {
    const int year = lastSyncYear + 1900;
    const bool leapYear = year % 4 == 0 &&
      (year % 100 != 0 || year % 400 == 0);
    days += leapYear ? 366 : 365;
  }
  // Calendar days advance at midnight. Leave the saved sync intact so a
  // clock correction can still restore the label before the next NTP sync.
  return days >= 0 && days <= 9 ? days : -1;
}

uint32_t reminderClockTime() {
  const time_t now = time(nullptr);
  if (now < 1577836800LL) return 0;
  // Reminders use the date and time shown on the clock in both clock modes.
  return now + (wifi.isTimeSyncEnabled() ? wifi.getTimezoneOffsetMinutes() * 60L : 0);
}

uint32_t limitWakeToNextScheduledEvent(uint32_t requestedSeconds, int64_t nowUs) {
  const uint32_t syncLimited =
    utils.limitWakeToDeadline(requestedSeconds, nextSyncUs, nowUs);
  const uint32_t alarmLimited = utils.limitWakeToNextAlarm(
    syncLimited, alarmEnabled, alarmHour, alarmMinute,
    wifi.isTimeSyncEnabled());
  return Reminders::limitSleep(alarmLimited, reminderClockTime());
}

// =======================================================
// Wake-up visual
// =======================================================
void wakeUpSequence(struct tm &timeinfo) {

  display.on();
  display.setBrightness(brightlevel);

  if (utils.getClockTime(timeinfo, wifi.isTimeSyncEnabled())) {
    char dateStr[Utils::CLOCK_DATE_BUFFER_SIZE];
    utils.formatDate(timeinfo, dateStr, sizeof(dateStr), wifi.getSpanishDate());
    display.showClock(
      timeinfo.tm_hour, timeinfo.tm_min, dateStr, wifiConnected,
      alarmEnabled, alarmOneTime, customAwakeUntilUs > esp_timer_get_time(),
      Reminders::count());
    lastClockDisplayedSecond = timeinfo.tm_sec;
  } else {
    display.showMessage("NO TIME");
    lastClockDisplayedSecond = -1;
  }
  nextClockSecondCheckUs = esp_timer_get_time() + 100000LL;
}

// =======================================================
// WiFi + NTP (si falla → retry corto)
// =======================================================
void showCurrentMenu() {
  display.on();

  if (miscEditingIndex >= 0) {
    const char* title = miscMenuItems[miscEditingIndex];
    const char* value =
      miscEditingIndex == MISC_TIME_FORMAT ?
        (pendingMiscOption ? "12 hours" : "24 hours") :
      miscEditingIndex == MISC_TEMP_FORMAT ?
        (pendingMiscOption ? "Fahrenheit" : "Celsius") :
        (pendingMiscOption ? "8 seconds" : "4 seconds");
    display.showMenuValue(title, value);
    return;
  }

  if (menuEditingTimer) {
    display.showTimerSetMenu(timerMinutes);
    return;
  }

  if (menuEditingAlarm) {
    if (alarmEditField == 0) {
      display.showMenuValue("Alarm", pendingAlarmMode == ALARM_OFF ? "Off" :
                            pendingAlarmMode == ALARM_ON ? "On" : "One time");
    } else {
      display.showAlarmSetMenu(
        pendingAlarmHour, pendingAlarmMinute, alarmEditField - 1);
    }
    return;
  }


  if (menuEditingDisplayMode) {
    if (menuChoosingScreenSaverStyle) {
      display.showMenuValue("Display always on",
                            pendingAnalogScreenSaver ? "Analog" : "Digital");
    } else {
      display.showDisplayModeMenu(pendingDisplayMode);
    }
    return;
  }

  if (menuEditingBrightness) {
    const char* level =
      pendingBrightness == 1 ? "Low" :
      pendingBrightness == 2 ? "Medium" : "High";
    display.showMenuValue("Brightness", level);
    return;
  }

  if (menuEditingTimeSync) {
    const char* mode = pendingTimeSyncIntervalSeconds == 0 ? "Off" :
      pendingTimeSyncIntervalSeconds == BATTERY_SAVER_SYNC_INTERVAL_SECONDS ?
        "Battery saver (6h)" : "Standard (1h)";
    display.showMenuValue("Update time", mode);
    return;
  }

  if (menuEditingTime) {
    display.showTimeSetMenu(editHour, editMinute, editSecond, timeEditField);
    return;
  }

  if (menuEditingDate) {
    display.showDateSetMenu(editDay, editMonth, editYear, dateEditField);
    return;
  }


  if (menuConfirmingReset) {
    if (pendingResetChoice == RESET_CHOICE_RESTORE_SETTINGS) {
      display.showMenuValue("Hold Enter 5 sec", "RESTORE SETTINGS");
    } else {
      display.showMenuValue(
        "RESET?", pendingResetChoice == RESET_CHOICE_YES ? "YES" : "NO");
    }
    return;
  }

  if (menuAboutActive) {
    display.showMenu("About", aboutMenuItems, ABOUT_MENU_ITEM_COUNT, aboutSelectedIndex);
  } else if (menuMiscActive) {
    display.showMenu("Misc", miscMenuItems, MISC_MENU_ITEM_COUNT, miscSelectedIndex);
  } else if (menuSettingsActive) {
    display.showMenu(
      "Settings", settingsMenuItems, SETTINGS_MENU_ITEM_COUNT, settingsSelectedIndex);
  } else {
    display.showMenu("Menu", menuItems, MENU_ITEM_COUNT, menuSelectedIndex,
                     alarmEnabled && alarmOneTime);
  }
}

void showClockScreen() {
  struct tm timeinfo;
  wakeUpSequence(timeinfo);
}

void showCalendarScreen() {
  display.showCalendar(
    calendarDateValid, calendarViewYear, calendarViewMonth,
    calendarViewDay);
}

void openCalendar() {
  struct tm date = {};
  calendarDateValid =
    utils.getClockTime(date, wifi.isTimeSyncEnabled());
  if (calendarDateValid) {
    calendarTodayYear = date.tm_year + 1900;
    calendarTodayMonth = date.tm_mon + 1;
    calendarTodayDay = date.tm_mday;
    calendarViewYear = calendarTodayYear;
    calendarViewMonth = calendarTodayMonth;
    calendarViewDay = calendarTodayDay;
  }
  calendarActive = true;
  calendarButtonRawDown = gpio_get_level((gpio_num_t)BUTTON) == 0;
  calendarButtonDown = calendarButtonRawDown;
  calendarButtonChangedMs = millis();
  calendarLastActivityMs = calendarButtonChangedMs;
  calendarHoldActive = false;
  singleButtonAdvanceArmed = false;
  showCalendarScreen();
}

void advanceCalendarDay() {
  if (!calendarDateValid) return;
  if (calendarViewDay < utils.daysInMonth(calendarViewYear, calendarViewMonth)) {
    ++calendarViewDay;
  } else {
    calendarViewDay = 1;
    if (calendarViewMonth < 12) ++calendarViewMonth;
    else {
      calendarViewMonth = 1;
      ++calendarViewYear;
    }
  }
  showCalendarScreen();
}

uint32_t secondsUntilDisplayRefresh() {
  const time_t now = time(nullptr);
  if (now <= 100000) return DISPLAY_REFRESH_INTERVAL_SECONDS;

  const uint32_t seconds =
    DISPLAY_REFRESH_INTERVAL_SECONDS - (now % DISPLAY_REFRESH_INTERVAL_SECONDS);
  return seconds == 0 ? DISPLAY_REFRESH_INTERVAL_SECONDS : seconds;
}

void showScreenSaverClock(bool force = false) {
  struct tm timeinfo;

  if (utils.getClockTime(timeinfo, wifi.isTimeSyncEnabled())) {
    // Keep the minute wake-ups active while the OLED sleeps so it resumes
    // at 06:00 in the same local/manual time shown by the clock.
    if (displayMode == DISPLAY_MODE_STANDARD && timeinfo.tm_hour < 6) {
      display.off();
      lastScreenSaverMinuteKey = -1;
      return;
    }
    // Guard using the fields actually shown on the OLED. This detects a
    // timezone change after NTP sync while remaining stable within the same
    // displayed minute.
    const int32_t currentMinuteKey =
      (((int32_t)timeinfo.tm_year * 366 + timeinfo.tm_yday) * 24 +
       timeinfo.tm_hour) * 60 + timeinfo.tm_min;

    // Sync and alarm deadlines may wake the CPU between display refreshes.
    // Service them normally, but do not retransmit the OLED buffer unless the
    // displayed minute changed or the screensaver was just entered.
    if (!force && currentMinuteKey == lastScreenSaverMinuteKey) return;

    display.on();
    display.setBrightness(0);
    bool timerOn = customAwakeUntilUs > 0;
    uint8_t timerPercent =
      utils.getTimerRemainingPercent(customAwakeUntilUs, customAwakeDurationUs);
    if (analogScreenSaver) {
      display.showAnalogScreenSaverClock(
        timeinfo.tm_hour, timeinfo.tm_min, screenSaverPosition++,
        timerOn, timerPercent);
    } else {
      display.showScreenSaverClock(
        timeinfo.tm_hour, timeinfo.tm_min, screenSaverPosition++,
        timerOn, timerPercent);
    }
    lastScreenSaverMinuteKey = currentMinuteKey;
  } else {
    display.on();
    display.setBrightness(0);
    display.showMessage("NO TIME");
  }
}

void enterScreenSaver() {
  screenSaverActive = true;
  screenSaverStartUs = esp_timer_get_time();
  showScreenSaverClock(true);
}

void exitScreenSaver() {
  if (!screenSaverActive) return;
  screenSaverActive = false;
  screenSaverStartUs = 0;
  display.on();
  display.setBrightness(brightlevel);
}

void stopFlashlight() {
  utils.setLed(false);
  flashlightActive = false;
  flashlightSOS = false;
  deviceAwake = true;
  buttonWasDown = true;
  menuLastPressMs = millis();
  wakeStartUs = esp_timer_get_time();
  display.setBrightness(brightlevel);
  setActiveBatteryLoad();
  showClockScreen();
}

void startFlashlight() {
  flashlightActive = true;
  flashlightSOS = false;
  flashlightButtonRawDown = gpio_get_level((gpio_num_t)BUTTON) == 0;
  flashlightButtonDown = flashlightButtonRawDown;
  flashlightButtonChangedMs = millis();
  menuActive = false;
  menuSettingsActive = false;
  menuEditingTime = false;
  menuEditingDate = false;
  menuEditingBatteryCapacity = false;
  menuEditingFlashlightColor = false;
  menuConfirmingReset = false;
  screenSaverActive = false;
  display.off();
  utils.setLed(true);
}

void updateFlashlight(uint32_t nowMs) {
  const bool down = gpio_get_level((gpio_num_t)BUTTON) == 0;
  if (down != flashlightButtonRawDown) {
    flashlightButtonRawDown = down;
    flashlightButtonChangedMs = nowMs;
  }
  if (flashlightButtonDown != flashlightButtonRawDown &&
      nowMs - flashlightButtonChangedMs >= 30UL) {
    flashlightButtonDown = flashlightButtonRawDown;
    if (flashlightButtonDown) {
      if (flashlightSOS) { stopFlashlight(); return; }
      flashlightSOS = true;
      sosStartedMs = nowMs;
    }
  }
  if (!flashlightSOS) return;
  // Dot=1 unit, dash=3, intra-letter gap=1, letter gap=3,
  // and a seven-unit gap before the next complete SOS message.
  static const uint8_t units[] = {1,1,1,1,1,3,3,1,3,1,3,3,1,1,1,1,1,7};
  uint32_t phase = ((nowMs - sosStartedMs) / 200UL) % 34UL;
  for (uint8_t i = 0; i < sizeof(units); ++i) {
    if (phase < units[i]) { utils.setLed((i % 2) == 0); break; }
    phase -= units[i];
  }
}

void resetTimerState(int64_t nowUs) {
  customAwakeDurationUs = 0;
  customAwakeUntilUs = 0;
  timerAlarmActive = false;
  timerAlarmOutputOn = false;
  screenSaverActive = false;
  sleepWakePurpose = WAKE_FOR_SYNC;
  wakeStartUs = nowUs;
  utils.setLed(false);
  utils.buzzerEnd();
}

void loadDateTimeEditorValues() {
  struct tm timeinfo = {};
  // Use the same time source as the normal clock screen: local time in NTP
  // mode and the manual wall-clock value when synchronization is disabled.
  if (!utils.getClockTime(timeinfo, wifi.isTimeSyncEnabled())) {
    // A missing or invalid system time must never populate the editor with
    // undefined values.
    timeinfo.tm_year = DEFAULT_YEAR - 1900;
    timeinfo.tm_mon = 0;
    timeinfo.tm_mday = 1;
    timeinfo.tm_hour = 0;
    timeinfo.tm_min = 0;
    timeinfo.tm_sec = 0;
  }

  editHour = timeinfo.tm_hour;
  editMinute = timeinfo.tm_min;
  editSecond = timeinfo.tm_sec;
  editDay = timeinfo.tm_mday;
  editMonth = timeinfo.tm_mon + 1;
  editYear = timeinfo.tm_year + 1900;
}

bool saveEditedDateTime() {
  wifi.setTimeSyncEnabled(false);
  return utils.setDateTime(
    editYear, editMonth, editDay, editHour, editMinute, editSecond);
}

void resetChronograph() {
  if (chronographActive && chronographDisplayDimmed) {
    display.setBrightness(brightlevel);
  }
  chronographActive = false;
  chronographRunning = false;
  chronographAccumulatedUs = 0;
  chronographRunStartedUs = 0;
  chronographButtonPressedMs = 0;
  chronographButtonReleasedMs = 0;
  chronographButtonWasDown = false;
  chronographIgnoreInitialRelease = false;
  chronographHoldHandled = false;
  chronographDisplayDimmed = false;
  chronographLastActivityMs = 0;
  chronographLastDisplayedSecond = UINT32_MAX;
}

void showChronographScreen(int64_t nowUs, bool force = false) {
  int64_t elapsedUs = chronographAccumulatedUs;
  if (chronographRunning) elapsedUs += nowUs - chronographRunStartedUs;

  const int64_t maximumUs =
    (int64_t)CHRONOGRAPH_MAX_SECONDS * 1000000LL;
  if (elapsedUs >= maximumUs) {
    elapsedUs = maximumUs;
    chronographAccumulatedUs = maximumUs;
    chronographRunning = false;
  }

  const uint32_t totalSeconds = (uint32_t)(elapsedUs / 1000000LL);
  if (!force && totalSeconds == chronographLastDisplayedSecond) return;
  chronographLastDisplayedSecond = totalSeconds;

  const uint8_t hours = totalSeconds / 3600UL;
  const uint8_t minutes = (totalSeconds / 60UL) % 60UL;
  const uint8_t seconds = totalSeconds % 60UL;
  display.showChronograph(
    hours, minutes, seconds, chronographRunning, !chronographDisplayDimmed);
}

void startChronograph() {
  resetChronograph();
  chronographActive = true;
  chronographRunning = true;
  chronographRunStartedUs = esp_timer_get_time();
  chronographButtonWasDown =
    gpio_get_level((gpio_num_t)BUTTON) == 0;
  chronographIgnoreInitialRelease = chronographButtonWasDown;
  chronographLastActivityMs = millis();
  menuActive = false;
  menuSettingsActive = false;
  menuAboutActive = false;
  singleButtonAdvanceArmed = false;
  display.on();
  display.setBrightness(brightlevel);
  showChronographScreen(chronographRunStartedUs, true);
}

void updateChronographBrightness(uint32_t nowMs) {
  bool anyButtonDown = gpio_get_level((gpio_num_t)BUTTON) == 0;

  if (anyButtonDown) {
    chronographLastActivityMs = nowMs;
    if (chronographDisplayDimmed) {
      display.setBrightness(brightlevel);
      chronographDisplayDimmed = false;
      showChronographScreen(esp_timer_get_time(), true);
    }
    return;
  }

  if (!chronographDisplayDimmed &&
      nowMs - chronographLastActivityMs >= CHRONOGRAPH_DIM_TIMEOUT_MS) {
    display.setBrightness(0);
    chronographDisplayDimmed = true;
    // Hide labels immediately, including while paused; keep digits in place.
    showChronographScreen(esp_timer_get_time(), true);
  }
}

void exitAndResetChronograph() {
  const bool enterDown = gpio_get_level((gpio_num_t)BUTTON) == 0;
  resetChronograph();
  menuActive = true;
  menuSettingsActive = false;
  menuMiscActive = false;
  menuAboutActive = false;
  singleButtonAdvanceArmed = false;
  menuSelectedIndex = MENU_CHRONOGRAPH;
  menuLastActivityMs = millis();
  menuLastPressMs = menuLastActivityMs;
  deviceAwake = true;
  wakeStartUs = esp_timer_get_time();
  buttonWasDown = enterDown;
  wakeButtonReleasePending = enterDown;
  wakeButtonReleasedMs = 0;
  showCurrentMenu();
}

void handleChronographButton(uint32_t nowMs) {
  const bool enterDown = gpio_get_level((gpio_num_t)BUTTON) == 0;

  // Act on the press immediately, then require a stable release before
  // accepting another press. Release bounce cannot pause/resume twice.
  if (!enterDown) {
    if (chronographIgnoreInitialRelease || chronographButtonWasDown) {
      if (chronographButtonReleasedMs == 0) {
        chronographButtonReleasedMs = nowMs;
      } else if (nowMs - chronographButtonReleasedMs >=
                 WAKE_BUTTON_RELEASE_DEBOUNCE_MS) {
        chronographIgnoreInitialRelease = false;
        chronographButtonWasDown = false;
        chronographButtonPressedMs = 0;
        chronographButtonReleasedMs = 0;
      }
    }
    return;
  }

  chronographButtonReleasedMs = 0;
  if (chronographIgnoreInitialRelease) return;

  if (!chronographButtonWasDown) {
    chronographButtonWasDown = true;
    chronographButtonPressedMs = nowMs;
    chronographHoldHandled = false;
    const int64_t nowUs = esp_timer_get_time();
    if (chronographRunning) {
      chronographAccumulatedUs += nowUs - chronographRunStartedUs;
      const int64_t maximumUs =
        (int64_t)CHRONOGRAPH_MAX_SECONDS * 1000000LL;
      if (chronographAccumulatedUs > maximumUs) {
        chronographAccumulatedUs = maximumUs;
      }
      chronographRunning = false;
    } else if (chronographAccumulatedUs <
               (int64_t)CHRONOGRAPH_MAX_SECONDS * 1000000LL) {
      chronographRunStartedUs = nowUs;
      chronographRunning = true;
    }
    chronographLastActivityMs = nowMs;
    if (chronographDisplayDimmed) {
      chronographDisplayDimmed = false;
      display.setBrightness(brightlevel);
    }
    showChronographScreen(nowUs, true);
    return;
  }

  if (!chronographHoldHandled &&
      nowMs - chronographButtonPressedMs >= CHRONOGRAPH_EXIT_HOLD_MS) {
    chronographHoldHandled = true;
    exitAndResetChronograph();
  }
}

void exitMenuToClock() {
  if (ledTestActive) utils.setLed(false);
  menuActive = false;
  menuSettingsActive = false;
  menuMiscActive = false;
  menuAboutActive = false;
  miscEditingIndex = -1;
  aboutInfoActive = false;
  weatherInfoActive = false;
  calendarActive = false;
  ledTestActive = false;
  wifiTestActive = false;
  menuConfirmingReset = false;
  restoreSettingsHoldStartedMs = 0;
  menuEditingTimer = false;
  menuEditingAlarm = false;
  menuEditingDisplayMode = false;
  menuEditingBrightness = false;
  menuEditingTimeSync = false;
  menuEditingTime = false;
  menuEditingDate = false;
  menuEditingBatteryCapacity = false;
  menuEditingFlashlightColor = false;
  singleButtonAdvanceArmed = false;
  menuSelectedIndex = MENU_BACK;
  wakeStartUs = esp_timer_get_time();
  showClockScreen();
}

void runWifiTest() {
  if (!canUseWirelessPower()) {
    display.showMessage("LOW BATT...");
    delay(2000);
    showCurrentMenu();
    return;
  }

  setCpuFrequencyMhz(CPU_FREQ_MAX);
  display.showMessage("Scanning WiFi...");
  const int foundNetworks = wifi.scanNearbyNetworks(
    wifiTestSsids, wifiTestRssis, WIFI_TEST_MAX_NETWORKS);
  wifi.wifiOff();
  setCpuFrequencyMhz(CPU_FREQ_MIN);
  setActiveBatteryLoad();

  if (foundNetworks < 0) {
    display.showMessage("WiFi scan failed");
    delay(1500);
  } else if (foundNetworks == 0) {
    display.showMessage("No WiFi found");
    delay(1500);
  } else {
    wifiTestNetworkCount = foundNetworks < WIFI_TEST_MAX_NETWORKS
      ? foundNetworks : WIFI_TEST_MAX_NETWORKS;

    // scanNetworks() usually returns signal order, but sort explicitly so the
    // list remains strongest-first on every supported ESP32 core and board.
    for (uint8_t i = 0; i + 1 < wifiTestNetworkCount; ++i) {
      for (uint8_t j = i + 1; j < wifiTestNetworkCount; ++j) {
        if (wifiTestRssis[j] > wifiTestRssis[i]) {
          const int savedRssi = wifiTestRssis[i];
          wifiTestRssis[i] = wifiTestRssis[j];
          wifiTestRssis[j] = savedRssi;
          const String savedSsid = wifiTestSsids[i];
          wifiTestSsids[i] = wifiTestSsids[j];
          wifiTestSsids[j] = savedSsid;
        }
      }
    }

    wifiTestPage = 0;
    wifiTestPageCount =
      (wifiTestNetworkCount + WIFI_TEST_NETWORKS_PER_PAGE - 1) /
      WIFI_TEST_NETWORKS_PER_PAGE;
    wifiTestActive = true;
    singleButtonAdvanceArmed = false;
    const uint8_t firstPageCount = wifiTestNetworkCount < WIFI_TEST_NETWORKS_PER_PAGE
      ? wifiTestNetworkCount : WIFI_TEST_NETWORKS_PER_PAGE;
    display.showWifiNetworkList(
      wifiTestPage, wifiTestPageCount, wifiTestSsids, wifiTestRssis,
      firstPageCount);
    return;
  }
  showCurrentMenu();
}

void enterMenuItem() {
  if (menuMiscActive) {
    if (miscSelectedIndex == MISC_BACK) {
      menuMiscActive = false;
      settingsSelectedIndex = SETTINGS_MISC;
    } else {
      miscEditingIndex = miscSelectedIndex;
      pendingMiscOption =
        miscEditingIndex == MISC_TIME_FORMAT ? wifi.getUse12HourTime() :
        miscEditingIndex == MISC_TEMP_FORMAT ? wifi.getUseFahrenheit() :
        wakeDisplaySeconds == 8;
      armSingleButtonWait();
    }
    showCurrentMenu();
    return;
  }

  if (menuAboutActive) {
    switch ((AboutMenuItem)aboutSelectedIndex) {
      case ABOUT_DEVICE_INFO:
        display.showAbout(brightlevel, numberOfSyncs, wifi.lastCity,
                          wifi.getTimezoneOffsetMinutes());
        aboutInfoActive = true;
        break;

      case ABOUT_WIFI_TEST:
        runWifiTest();
        break;

      case ABOUT_AUDIO_TEST:
        display.showMessage("Audio test");
        utils.buzzerOn();
        delay(1000);
        utils.buzzerEnd();
        showCurrentMenu();
        break;

      case ABOUT_LED_TEST:
        ledTestActive = true;
        ledTestColor = 1;
        ledTestLastChangeMs = millis();
        utils.setLed(true);
        display.showMessage("LED test: ON");
        break;

      case ABOUT_RESET:
        pendingResetChoice = RESET_CHOICE_NO;
        restoreSettingsHoldStartedMs = 0;
        menuConfirmingReset = true;
        showCurrentMenu();
        armSingleButtonWait();
        break;

      case ABOUT_BACK:
        menuAboutActive = false;
        settingsSelectedIndex = SETTINGS_ABOUT;
        showCurrentMenu();
        break;
    }
    return;
  }

  if (menuSettingsActive) {
    switch ((SettingsMenuItem)settingsSelectedIndex) {
      case SETTINGS_BRIGHTNESS:
        pendingBrightness = brightlevel;
        menuEditingBrightness = true;
        showCurrentMenu();
        armSingleButtonWait();
        break;

      case SETTINGS_DISPLAY_ALWAYS_ON:
        pendingDisplayMode = displayMode;
        pendingAnalogScreenSaver = analogScreenSaver;
        menuChoosingScreenSaverStyle = false;
        menuEditingDisplayMode = true;
        showCurrentMenu();
        armSingleButtonWait();
        break;

      case SETTINGS_UPDATE_TIME:
        pendingTimeSyncIntervalSeconds = wifi.getTimeSyncIntervalSeconds();
        menuEditingTimeSync = true;
        showCurrentMenu();
        armSingleButtonWait();
        break;

      case SETTINGS_SET_DATE:
        loadDateTimeEditorValues();
        dateEditField = DATE_EDIT_MONTH;
        menuEditingDate = true;
        showCurrentMenu();
        armSingleButtonWait();
        break;

      case SETTINGS_SET_TIME:
        loadDateTimeEditorValues();
        timeEditField = 0;
        menuEditingTime = true;
        showCurrentMenu();
        armSingleButtonWait();
        break;


      case SETTINGS_MISC:
        menuMiscActive = true;
        miscSelectedIndex = MISC_BACK;
        showCurrentMenu();
        break;

      case SETTINGS_ABOUT:
        menuAboutActive = true;
        aboutSelectedIndex = ABOUT_BACK;
        showCurrentMenu();
        break;

      case SETTINGS_BACK:
        menuSettingsActive = false;
        showCurrentMenu();
        break;
    }
    return;
  }

  switch ((MenuItem)menuSelectedIndex) {
    case MENU_TIMER:
      timerMinutes = 0;
      menuEditingTimer = true;
      menuEditingDisplayMode = false;
      showCurrentMenu();
      armSingleButtonWait();
      break;

    case MENU_CHRONOGRAPH:
      startChronograph();
      break;

    case MENU_ALARM:
      pendingAlarmMode = !alarmEnabled ? ALARM_OFF :
                         alarmOneTime ? ALARM_ONCE : ALARM_ON;
      pendingAlarmHour = alarmHour;
      pendingAlarmMinute = alarmMinute;
      alarmEditField = 0;
      menuEditingAlarm = true;
      showCurrentMenu();
      armSingleButtonWait();
      break;

    case MENU_FLASHLIGHT:
      startFlashlight();
      break;

    case MENU_REMINDER_SYNC: {
      menuActive = false;
      setCpuFrequencyMhz(CPU_FREQ_MAX);
      uint32_t pin = 0;
      if (Reminders::startSync(pin, wifi.isTimeSyncEnabled() ? wifi.getTimezoneOffsetMinutes() * 60L : 0)) {
        reminderSyncRawDown = gpio_get_level((gpio_num_t)BUTTON) == 0;
        reminderSyncButtonDown = reminderSyncRawDown;
        reminderSyncButtonChangedMs = millis();
        reminderSyncHoldStartedMs = 0;
        display.showReminderSync(pin);
      } else {
        setCpuFrequencyMhz(CPU_FREQ_MIN);
        display.showMessage("Bluetooth error");
        delay(1000);
        showClockScreen();
      }
      wakeStartUs = esp_timer_get_time();
      break;
    }

    case MENU_WEATHER_INFO:
      display.showWeatherInfo(
        weatherInfoValid, wifi.lastCity, weatherTemp, weatherHum,
        weatherSunriseHour, weatherSunriseMinute,
        weatherSunsetHour, weatherSunsetMinute,
        weatherUpdateYear, weatherUpdateMonth, weatherUpdateDay,
        weatherUpdateHour, weatherUpdateMinute);
      weatherInfoActive = true;
      singleButtonAdvanceArmed = false;
      break;

    case MENU_CALENDAR:
      openCalendar();
      break;

    case MENU_SETTINGS:
      menuSettingsActive = true;
      settingsSelectedIndex = SETTINGS_BACK;
      showCurrentMenu();
      break;

    case MENU_BACK:
      menuActive = false;
      menuSettingsActive = false;
      menuMiscActive = false;
      weatherInfoActive = false;
      calendarActive = false;
      menuEditingTimer = false;
      menuEditingAlarm = false;
      menuEditingDisplayMode = false;
      menuEditingBrightness = false;
      menuEditingTimeSync = false;
      menuEditingTime = false;
      menuEditingDate = false;
      menuEditingBatteryCapacity = false;
      menuEditingFlashlightColor = false;
      miscEditingIndex = -1;
      menuConfirmingReset = false;
      restoreSettingsHoldStartedMs = 0;
      wakeStartUs = esp_timer_get_time();
      showClockScreen();
      break;
  }
}

void handleButtonMenu(uint32_t nowMs) {
  const bool enterDown = gpio_get_level((gpio_num_t)BUTTON) == 0;
  const bool restoreHoldActive =
    menuConfirmingReset &&
    pendingResetChoice == RESET_CHOICE_RESTORE_SETTINGS && enterDown;

  if (menuActive && !aboutInfoActive && !weatherInfoActive &&
      !calendarActive &&
      !ledTestActive && !wifiTestActive &&
      !restoreHoldActive &&
      nowMs - menuLastActivityMs >= MENU_TIMEOUT_MS) {
    if (menuEditingBrightness) display.setBrightness(brightlevel);
    menuActive = false;
    menuSettingsActive = false;
    menuMiscActive = false;
    menuAboutActive = false;
    miscEditingIndex = -1;
    menuEditingTimer = false;
    menuEditingAlarm = false;
    menuEditingDisplayMode = false;
    menuEditingBrightness = false;
    menuEditingTimeSync = false;
    menuEditingTime = false;
    menuEditingDate = false;
    menuEditingBatteryCapacity = false;
    menuEditingFlashlightColor = false;
    menuConfirmingReset = false;
    restoreSettingsHoldStartedMs = 0;
    menuSelectedIndex = MENU_BACK;
    wakeStartUs = esp_timer_get_time();
    showClockScreen();
    return;
  }

  // The button that wakes either board can bounce while it is being released.
  // Ignore all menu input until that button has remained released long enough
  // to establish a clean, new press.
  if (wakeButtonReleasePending) {
    buttonWasDown = enterDown;
    if (enterDown) {
      wakeButtonReleasedMs = 0;
    } else if (wakeButtonReleasedMs == 0) {
      wakeButtonReleasedMs = nowMs;
    } else if (nowMs - wakeButtonReleasedMs >=
               WAKE_BUTTON_RELEASE_DEBOUNCE_MS) {
      wakeButtonReleasePending = false;
      buttonWasDown = false;
      menuLastPressMs = nowMs - MENU_DEBOUNCE_MS - 1;
    }
    return;
  }

  // Handle the calendar before the menu's automatic selection.
  if (calendarActive) {
    singleButtonAdvanceArmed = false;
    buttonWasDown = enterDown;
    if (enterDown != calendarButtonRawDown) {
      calendarButtonRawDown = enterDown;
      calendarButtonChangedMs = nowMs;
    }
    if (calendarButtonDown != calendarButtonRawDown &&
        nowMs - calendarButtonChangedMs >= 30UL) {
      calendarButtonDown = calendarButtonRawDown;
      calendarLastActivityMs = nowMs;
      if (calendarButtonDown) {
        calendarHoldActive = true;
        calendarHoldStartedMs = nowMs;
        calendarLastRepeatMs = nowMs;
        advanceCalendarDay();
      } else {
        calendarHoldActive = false;
      }
    }
    if (calendarButtonDown || enterDown) {
      calendarLastActivityMs = nowMs;
    }
    if (calendarHoldActive && calendarButtonDown && enterDown) {
      const uint32_t heldMs = nowMs - calendarHoldStartedMs;
      const uint32_t repeatMs = heldMs >= 2000UL ? 75UL : 150UL;
      if (heldMs >= EDIT_HOLD_INITIAL_MS &&
          nowMs - calendarLastRepeatMs >= repeatMs) {
        calendarLastRepeatMs = nowMs;
        advanceCalendarDay();
      }
    }
    menuLastActivityMs = nowMs;
    menuLastPressMs = nowMs;
    if (!calendarButtonDown && !enterDown &&
        nowMs - calendarLastActivityMs >= 5000UL) {
      calendarActive = false;
      singleButtonHoldStartedMs = 0;
      singleButtonHoldLastRepeatMs = 0;
      showCurrentMenu();
    }
    return;
  }
  const bool debounceElapsed = nowMs - menuLastPressMs > MENU_DEBOUNCE_MS;
  const bool buttonPressed = enterDown && !buttonWasDown && debounceElapsed;

  bool enterPressed = false;
  bool upPressed = false;
  bool downPressed = false;
  int8_t editStep = 0;
  const bool numericEdit =
    menuEditingTimer || menuEditingTime || menuEditingDate ||
    menuEditingBatteryCapacity || (menuEditingAlarm && alarmEditField > 0);

  if (buttonPressed) {
    singleButtonHoldStartedMs = nowMs;
    singleButtonHoldLastRepeatMs = nowMs;
    if (!menuActive) {
      enterPressed = true;
    } else if (menuEditingTimer || menuEditingAlarm ||
               menuEditingDisplayMode || menuEditingBrightness ||
               menuEditingTimeSync || menuEditingTime || menuEditingDate ||
               menuEditingBatteryCapacity || menuEditingFlashlightColor ||
               menuConfirmingReset) {
      upPressed = true;
      editStep = 1;
      singleButtonAdvanceArmed = true;
    } else {
      downPressed = true;
      singleButtonAdvanceArmed = true;
    }
  } else if (enterDown && numericEdit && singleButtonHoldStartedMs != 0 &&
             nowMs - singleButtonHoldStartedMs >= EDIT_HOLD_INITIAL_MS &&
             nowMs - singleButtonHoldLastRepeatMs >= EDIT_HOLD_REPEAT_MS) {
    upPressed = true;
    editStep = 1;
    singleButtonHoldLastRepeatMs = nowMs;
    singleButtonAdvanceArmed = true;
  } else if (menuActive && singleButtonAdvanceArmed && !enterDown &&
             nowMs - menuLastPressMs >= SINGLE_BUTTON_ENTER_WAIT_MS) {
    enterPressed = true;
    singleButtonAdvanceArmed = false;
  }

  if (!enterDown) {
    singleButtonHoldStartedMs = 0;
    singleButtonHoldLastRepeatMs = 0;
  }
  buttonWasDown = enterDown;

  if (menuConfirmingReset &&
      pendingResetChoice == RESET_CHOICE_RESTORE_SETTINGS && enterDown) {
    if (restoreSettingsHoldStartedMs == 0) {
      restoreSettingsHoldStartedMs = nowMs;
    }
    menuLastActivityMs = nowMs;
    wakeStartUs = esp_timer_get_time();
    if (nowMs - restoreSettingsHoldStartedMs >= RESTORE_SETTINGS_HOLD_MS) {
      display.showMessage("Restoring settings...");
      delay(500);
      wifi.restoreFactoryDefaults();
      ESP.restart();
      return;
    }
  } else {
    restoreSettingsHoldStartedMs = 0;
  }

  if (!enterPressed && !upPressed && !downPressed && editStep == 0) return;

  menuLastPressMs = nowMs;
  menuLastActivityMs = nowMs;
  wakeStartUs = esp_timer_get_time();

  if (wifiTestActive) {
    bool advancePage = enterPressed;
    // A physical press is reported as the single-button menu's next action.
    advancePage = advancePage || upPressed || downPressed;
    if (!advancePage) return;

    singleButtonAdvanceArmed = false;
    if (wifiTestPage + 1 >= wifiTestPageCount) {
      wifiTestActive = false;
      showCurrentMenu();
      return;
    }

    ++wifiTestPage;
    const uint8_t firstNetwork =
      wifiTestPage * WIFI_TEST_NETWORKS_PER_PAGE;
    const uint8_t remainingNetworks = wifiTestNetworkCount - firstNetwork;
    const uint8_t pageNetworkCount =
      remainingNetworks < WIFI_TEST_NETWORKS_PER_PAGE
        ? remainingNetworks : WIFI_TEST_NETWORKS_PER_PAGE;
    display.showWifiNetworkList(
      wifiTestPage, wifiTestPageCount,
      &wifiTestSsids[firstNetwork], &wifiTestRssis[firstNetwork],
      pageNetworkCount);
    return;
  }

  if (aboutInfoActive) {
    aboutInfoActive = false;
    singleButtonAdvanceArmed = false;
    showCurrentMenu();
    return;
  }

  if (weatherInfoActive) {
    bool leaveWeatherInfo = enterPressed;
    // The one physical button initially appears as the menu's next action.
    leaveWeatherInfo = leaveWeatherInfo || upPressed || downPressed;
    if (!leaveWeatherInfo) return;

    weatherInfoActive = false;
    singleButtonAdvanceArmed = false;
    showCurrentMenu();
    return;
  }

  if (calendarActive) {
    return;
  }

  if (ledTestActive) {
    ledTestActive = false;
    utils.setLed(false);
    singleButtonAdvanceArmed = false;
    showCurrentMenu();
    return;
  }

  if (!menuActive) {
    if (enterPressed) {
      menuActive = true;
      menuSettingsActive = false;
      menuAboutActive = false;
      weatherInfoActive = false;
      calendarActive = false;
      menuEditingTimer = false;
      menuEditingAlarm = false;
      menuEditingDisplayMode = false;
      menuEditingBrightness = false;
      menuEditingTimeSync = false;
      menuEditingTime = false;
      menuEditingDate = false;
      menuEditingBatteryCapacity = false;
      menuEditingFlashlightColor = false;
      menuConfirmingReset = false;
      restoreSettingsHoldStartedMs = 0;
      menuSelectedIndex = MENU_BACK;
      showCurrentMenu();
    }
    return;
  }

  if (menuConfirmingReset) {
    if (upPressed) {
      pendingResetChoice = (ResetChoice)((pendingResetChoice + 1) % 3);
      showCurrentMenu();
    } else if (downPressed) {
      pendingResetChoice = (ResetChoice)((pendingResetChoice + 2) % 3);
      showCurrentMenu();
    } else if (enterPressed) {
      if (pendingResetChoice == RESET_CHOICE_YES) {
        menuConfirmingReset = false;
        display.showMessage("Resetting...");
        delay(500);
        ESP.restart();
      } else if (pendingResetChoice == RESET_CHOICE_NO) {
        menuConfirmingReset = false;
        aboutSelectedIndex = ABOUT_RESET;
        showCurrentMenu();
      } else {
        // A short press is intentionally insufficient for this destructive
        // choice. Keep the instruction visible until a five-second hold.
        showCurrentMenu();
      }
    }
    return;
  }

  if (menuEditingTimer) {
    if (upPressed) {
      timerMinutes = timerMinutes >= 60 ? 0 : timerMinutes + 5;
      showCurrentMenu();
    } else if (downPressed) {
      timerMinutes = timerMinutes == 0 ? 60 : timerMinutes - 5;
      showCurrentMenu();
    } else if (enterPressed) {
      menuEditingTimer = false;
      const int64_t timerStartUs = esp_timer_get_time();

      if (timerMinutes == 0) {
        resetTimerState(timerStartUs);
        display.showTimerSetMenu(timerMinutes, "Timer reset", false);
      } else {
        customAwakeDurationUs = (int64_t)timerMinutes * 60 * 1000000;
        customAwakeUntilUs = timerStartUs + customAwakeDurationUs;
        display.showTimerSetMenu(timerMinutes, "Timer saved", false);
        wakeStartUs = timerStartUs;
      }

      delay(1000);
      exitMenuToClock();
    }
    return;
  }


  if (menuEditingAlarm) {
    if (alarmEditField == 0 && (upPressed || downPressed)) {
      pendingAlarmMode = (pendingAlarmMode + (upPressed ? 1 : 2)) % 3;
      showCurrentMenu();
    } else if (alarmEditField > 0 && editStep != 0) {
      if (alarmEditField == 1) {
        pendingAlarmHour = (pendingAlarmHour + editStep + 24) % 24;
      } else {
        pendingAlarmMinute = (pendingAlarmMinute + editStep + 60) % 60;
      }
      showCurrentMenu();
    } else if (enterPressed) {
      if (alarmEditField == 0 && pendingAlarmMode == ALARM_OFF) {
        alarmEnabled = false;
        alarmOneTime = false;
        utils.saveAlarmSettings(alarmEnabled, alarmHour, alarmMinute, alarmOneTime);
        menuEditingAlarm = false;
        display.showMessage("Alarm off");
        delay(1000);
        exitMenuToClock();
      } else if (alarmEditField < 2) {
        ++alarmEditField;
        showCurrentMenu();
        armSingleButtonWait();
      } else {
        alarmEnabled = true;
        alarmOneTime = pendingAlarmMode == ALARM_ONCE;
        alarmLastFiredDateKey = -1;
        alarmHour = pendingAlarmHour;
        alarmMinute = pendingAlarmMinute;
        utils.saveAlarmSettings(alarmEnabled, alarmHour, alarmMinute, alarmOneTime);
        menuEditingAlarm = false;
        display.showMessage("Alarm saved");
        delay(1000);
        exitMenuToClock();
      }
    }
    return;
  }

  if (miscEditingIndex >= 0) {
    if (upPressed || downPressed) {
      pendingMiscOption = !pendingMiscOption;
      showCurrentMenu();
    } else if (enterPressed) {
      const MiscMenuItem savedItem = (MiscMenuItem)miscEditingIndex;
      miscEditingIndex = -1;
      if (savedItem == MISC_TIME_FORMAT) {
        wifi.setUse12HourTime(pendingMiscOption);
        display.setTimeFormat12Hour(pendingMiscOption);
      } else if (savedItem == MISC_TEMP_FORMAT) {
        wifi.setUseFahrenheit(pendingMiscOption);
        display.setTemperatureFahrenheit(pendingMiscOption);
      } else {
        wakeDisplaySeconds = pendingMiscOption ? 8 : 4;
        wifi.setWakeDisplaySeconds(wakeDisplaySeconds);
      }
      miscSelectedIndex = savedItem;
      showCurrentMenu();
    }
    return;
  }

  if (menuEditingDisplayMode) {
    bool saveDisplayMode = false;
    if (pendingDisplayMode == DISPLAY_MODE_OFF) menuChoosingScreenSaverStyle = false;
    // Off always finishes directly, including a stale style-picker state.
    if (enterPressed && pendingDisplayMode == DISPLAY_MODE_OFF) {
      saveDisplayMode = true;
    } else if (menuChoosingScreenSaverStyle) {
      if (upPressed || downPressed) {
        pendingAnalogScreenSaver = !pendingAnalogScreenSaver;
        showCurrentMenu();
      } else if (enterPressed) {
        saveDisplayMode = true;
      }
    } else {
      // Keep saved IDs stable while presenting Off, Battery saver,
      // Standard, Always on. Open on the current setting.
      static const uint8_t order[] = {
        DISPLAY_MODE_OFF, DISPLAY_MODE_BATTERY_SAVE,
        DISPLAY_MODE_STANDARD, DISPLAY_MODE_ALWAYS_ON
      };
      if (upPressed || downPressed) {
        uint8_t index = 0;
        while (index < 3 && order[index] != pendingDisplayMode) ++index;
        pendingDisplayMode = order[(index + (upPressed ? 1 : 3)) % 4];
        showCurrentMenu();
      } else if (enterPressed) {
        if (pendingDisplayMode == DISPLAY_MODE_OFF) saveDisplayMode = true;
        else {
          menuChoosingScreenSaverStyle = true;
          showCurrentMenu();
          armSingleButtonWait();
        }
      }
    }
    if (saveDisplayMode) {
      menuEditingDisplayMode = false;
      menuChoosingScreenSaverStyle = false;
      displayMode = pendingDisplayMode;
      analogScreenSaver = pendingAnalogScreenSaver;
      wifi.setDisplayMode(displayMode);
      wifi.setAnalogScreenSaver(analogScreenSaver);
      lastScreenSaverMinuteKey = -1;
      wakeStartUs = esp_timer_get_time();

      singleButtonAdvanceArmed = false;
      menuActive = true;
      menuSettingsActive = true;
      menuAboutActive = false;
      menuMiscActive = false;
      settingsSelectedIndex = SETTINGS_DISPLAY_ALWAYS_ON;
      menuLastActivityMs = millis();
      menuLastPressMs = menuLastActivityMs;
      showCurrentMenu();
    }
    return;
  }

  if (menuEditingBrightness) {
    if (upPressed) {
      // Forward order for the C3 button and S3 Up: Low, Medium, High.
      pendingBrightness = pendingBrightness == 3 ? 1 : pendingBrightness + 1;
      display.setBrightness(pendingBrightness);
      showCurrentMenu();
    } else if (downPressed) {
      pendingBrightness = pendingBrightness == 1 ? 3 : pendingBrightness - 1;
      display.setBrightness(pendingBrightness);
      showCurrentMenu();
    } else if (enterPressed) {
      menuEditingBrightness = false;
      brightlevel = pendingBrightness;
      display.setBrightness(brightlevel);
      wifi.setBrightness(brightlevel);
      setActiveBatteryLoad();
      display.showMenuValue(
        "Brightness saved",
        brightlevel == 1 ? "Low" : brightlevel == 2 ? "Medium" : "High");
      delay(1000);
      menuSettingsActive = true;
      settingsSelectedIndex = SETTINGS_BRIGHTNESS;
      showCurrentMenu();
    }
    return;
  }

  if (menuEditingTimeSync) {
    if (upPressed || downPressed) {
      if (pendingTimeSyncIntervalSeconds == 0) {
        pendingTimeSyncIntervalSeconds = BATTERY_SAVER_SYNC_INTERVAL_SECONDS;
      } else if (pendingTimeSyncIntervalSeconds == BATTERY_SAVER_SYNC_INTERVAL_SECONDS) {
        pendingTimeSyncIntervalSeconds = STANDARD_SYNC_INTERVAL_SECONDS;
      } else {
        pendingTimeSyncIntervalSeconds = 0;
      }
      showCurrentMenu();
    } else if (enterPressed) {
      menuEditingTimeSync = false;
      wifi.setTimeSyncIntervalSeconds(pendingTimeSyncIntervalSeconds);
      if (pendingTimeSyncIntervalSeconds == 0) {
        nextSyncUs = 0;
        display.showMenuValue("Update time saved", "Off");
      } else {
        const uint16_t syncCountBefore = numberOfSyncs;
        display.showMessage("Sync...");
        handleWifiAndNtp();
        display.showMessage(
          numberOfSyncs > syncCountBefore ? "Sync OK" : "Sync failed");
      }
      wakeStartUs = esp_timer_get_time();
      delay(1000);
      menuSettingsActive = true;
      settingsSelectedIndex = SETTINGS_UPDATE_TIME;
      showCurrentMenu();
    }
    return;
  }

  if (menuEditingTime) {
    if (editStep != 0) {
      if (timeEditField == 0) {
        editHour = (editHour + editStep + 24) % 24;
      } else if (timeEditField == 1) {
        editMinute = (editMinute + editStep + 60) % 60;
      } else {
        editSecond = (editSecond + editStep + 60) % 60;
      }
      showCurrentMenu();
    } else if (enterPressed) {
      if (timeEditField < 2) {
        ++timeEditField;
        showCurrentMenu();
        armSingleButtonWait();
      } else {
        menuEditingTime = false;
        display.showMessage(saveEditedDateTime() ? "Time saved" : "Time error");
        delay(1000);
        menuSettingsActive = true;
        settingsSelectedIndex = SETTINGS_SET_TIME;
        showCurrentMenu();
      }
    }
    return;
  }

  if (menuEditingDate) {
    if (editStep != 0) {
      if (dateEditField == DATE_EDIT_MONTH) {
        editMonth = editStep > 0 ? (editMonth >= 12 ? 1 : editMonth + 1) :
                                   (editMonth <= 1 ? 12 : editMonth - 1);
        uint8_t maxDay = utils.daysInMonth(editYear, editMonth);
        if (editDay > maxDay) editDay = maxDay;
      } else if (dateEditField == DATE_EDIT_DAY) {
        const uint8_t maxDay = utils.daysInMonth(editYear, editMonth);
        editDay = editStep > 0 ? (editDay >= maxDay ? 1 : editDay + 1) :
                                 (editDay <= 1 ? maxDay : editDay - 1);
      } else {
        editYear = editStep > 0 ? (editYear >= 2099 ? 2020 : editYear + 1) :
                                  (editYear <= 2020 ? 2099 : editYear - 1);
        uint8_t maxDay = utils.daysInMonth(editYear, editMonth);
        if (editDay > maxDay) editDay = maxDay;
      }
      showCurrentMenu();
    } else if (enterPressed) {
      if (dateEditField < DATE_EDIT_YEAR) {
        ++dateEditField;
        showCurrentMenu();
        armSingleButtonWait();
      } else {
        menuEditingDate = false;
        display.showMessage(saveEditedDateTime() ? "Date saved" : "Date error");
        delay(1000);
        menuSettingsActive = true;
        settingsSelectedIndex = SETTINGS_SET_DATE;
        showCurrentMenu();
      }
    }
    return;
  }


  if (menuAboutActive && upPressed) {
    aboutSelectedIndex = aboutSelectedIndex == 0 ?
      ABOUT_MENU_ITEM_COUNT - 1 : aboutSelectedIndex - 1;
    showCurrentMenu();
  } else if (menuAboutActive && downPressed) {
    aboutSelectedIndex = (aboutSelectedIndex + 1) % ABOUT_MENU_ITEM_COUNT;
    showCurrentMenu();
  } else if (menuMiscActive && upPressed) {
    miscSelectedIndex = miscSelectedIndex == 0 ?
      MISC_MENU_ITEM_COUNT - 1 : miscSelectedIndex - 1;
    showCurrentMenu();
  } else if (menuMiscActive && downPressed) {
    miscSelectedIndex = (miscSelectedIndex + 1) % MISC_MENU_ITEM_COUNT;
    showCurrentMenu();
  } else if (menuSettingsActive && upPressed) {
    settingsSelectedIndex = settingsSelectedIndex == 0 ?
      SETTINGS_MENU_ITEM_COUNT - 1 : settingsSelectedIndex - 1;
    showCurrentMenu();
  } else if (menuSettingsActive && downPressed) {
    settingsSelectedIndex =
      (settingsSelectedIndex + 1) % SETTINGS_MENU_ITEM_COUNT;
    showCurrentMenu();
  } else if (upPressed) {
    menuSelectedIndex = menuSelectedIndex == 0 ? MENU_ITEM_COUNT - 1 : menuSelectedIndex - 1;
    showCurrentMenu();
  } else if (downPressed) {
    menuSelectedIndex = (menuSelectedIndex + 1) % MENU_ITEM_COUNT;
    showCurrentMenu();
  } else if (enterPressed) {
    enterMenuItem();
  }
}

void updateLedTest(uint32_t nowMs) {
  if (!ledTestActive || nowMs - ledTestLastChangeMs < 750) return;
  ledTestLastChangeMs = nowMs;
  ledTestColor = !ledTestColor;
  utils.setLed(ledTestColor != 0);
  display.showMessage(ledTestColor ? "LED test: ON" : "LED test: OFF");
}
// Consume only the scheduled clock alarm; countdowns leave it armed.
bool isScheduledAlarmDue() {
  if (!utils.isAlarmDue(alarmEnabled, alarmHour, alarmMinute,
                        alarmLastFiredDateKey, wifi.isTimeSyncEnabled())) {
    return false;
  }
  if (alarmOneTime) {
    // Persist Off as it fires, so a restart cannot re-arm this alarm.
    alarmEnabled = false;
    alarmOneTime = false;
    utils.saveAlarmSettings(alarmEnabled, alarmHour, alarmMinute, alarmOneTime);
  }
  return true;
}

void stopTimerAlarm() {
  setActiveBatteryLoad();
  timerAlarmActive = false;
  timerAlarmOutputOn = false;
  utils.setLed(false);
  utils.buzzerEnd();
  // Repeat after I2S has completely stopped and released its resources.
  utils.setLed(false);
  setCpuFrequencyMhz(CPU_FREQ_MIN);
  buttonWasDown = gpio_get_level((gpio_num_t)BUTTON) == 0;
}


void startTimerAlarm(uint32_t nowMs, bool countdown = false, const char* message = nullptr) {
  Reminders::stopSync();
  reminderClearNoticeMs = 0;
  reminderAlertActive = message != nullptr;
  reminderAlertButtonArmed = gpio_get_level((gpio_num_t)BUTTON) != 0;
  reminderAlertReleaseMs = 0;
  // Keep the alarm peripherals at the active clock speed on either board.
  setCpuFrequencyMhz(CPU_FREQ_MAX);
  deviceAwake = true;
  flashlightActive = false;
  flashlightSOS = false;
  screenSaverActive = false;
  // Countdown and clock alarms always close and clear the chronograph.
  resetChronograph();
  if (menuEditingBrightness) display.setBrightness(brightlevel);
  timerAlarmActive = true;
  timerAlarmOutputOn = true;
  timerAlarmStartMs = nowMs;
  timerAlarmLastToggleMs = nowMs;
  menuActive = false;
  menuSettingsActive = false;
  menuAboutActive = false;
  aboutInfoActive = false;
  weatherInfoActive = false;
  calendarActive = false;
  ledTestActive = false;
  wifiTestActive = false;
  menuEditingTimer = false;
  menuEditingAlarm = false;
  menuEditingDisplayMode = false;
  menuEditingBrightness = false;
  menuEditingTimeSync = false;
  menuEditingTime = false;
  menuEditingDate = false;
  menuEditingBatteryCapacity = false;
  menuEditingFlashlightColor = false;
  menuConfirmingReset = false;
  restoreSettingsHoldStartedMs = 0;
  singleButtonAdvanceArmed = false;

  display.on();
  display.setBrightness(brightlevel);
  struct tm timeinfo;
  if (message) {
    display.showReminderAlert(message);
  } else if (utils.getClockTime(timeinfo, wifi.isTimeSyncEnabled())) {
    display.showAlarmAlert(timeinfo.tm_hour, timeinfo.tm_min, countdown);
  } else {
    display.showAlarmAlert(0, 0, countdown);
  }
  utils.setLed(true);
  if (!reminderAlertActive || Reminders::buzzerEnabled()) utils.buzzerOn();
}

bool ringDueReminder() {
  char message[Reminders::MESSAGE_LENGTH + 1];
  if (!Reminders::takeDue(reminderClockTime(), message)) return false;
  startTimerAlarm(millis(), false, message);
  return true;
}

bool handleTimerAlarm(uint32_t nowMs) {
  if (!timerAlarmActive) return false;

  // Any menu button dismisses the alarm immediately.
  const bool buttonDown = gpio_get_level((gpio_num_t)BUTTON) == 0;
  if (reminderAlertActive && !reminderAlertButtonArmed) {
    if (buttonDown) reminderAlertReleaseMs = 0;
    else if (reminderAlertReleaseMs == 0) reminderAlertReleaseMs = nowMs;
    else if (nowMs - reminderAlertReleaseMs >= WAKE_BUTTON_RELEASE_DEBOUNCE_MS)
      reminderAlertButtonArmed = true;
  }
  const bool dismiss = buttonDown && (!reminderAlertActive || reminderAlertButtonArmed);
  const uint32_t duration = reminderAlertActive ? Reminders::notificationSeconds() * 1000UL : TIMER_ALARM_MAX_MS;
  const bool timedOut = nowMs - timerAlarmStartMs >= duration;

  if (dismiss || timedOut) {
    stopTimerAlarm();
    if (!reminderAlertActive) {
      customAwakeDurationUs = 0;
      customAwakeUntilUs = 0;
    }
    reminderAlertActive = false;
    if (dismiss) {
      wakeStartUs = esp_timer_get_time();
      deviceAwake = true;
      showClockScreen();
    } else if (displayMode == DISPLAY_MODE_STANDARD || displayMode == DISPLAY_MODE_ALWAYS_ON) {
      deviceAwake = false;
      enterScreenSaver();
    } else {
      deviceAwake = false;
      display.off();
    }
    return true;
  }

  if (reminderAlertActive) display.updateReminderPage(nowMs - timerAlarmStartMs);
  if (nowMs - timerAlarmLastToggleMs >= TIMER_ALARM_TOGGLE_MS) {
    timerAlarmLastToggleMs = nowMs;
    // Blink the LED in step with the audible alert.
    timerAlarmOutputOn = !timerAlarmOutputOn;
    utils.setLed(timerAlarmOutputOn);
    if (timerAlarmOutputOn && (!reminderAlertActive || Reminders::buzzerEnabled())) {
      utils.buzzerOn();
    } else {
      utils.buzzerOff();
    }
  }

  wakeStartUs = esp_timer_get_time();
  return true;
}

void handleWifiAndNtp() {
  clockWeatherVisible = false;

  if (!canUseWirelessPower()) {
    wifiConnected = false;
    wifi.wifiOff();
    setCpuFrequencyMhz(CPU_FREQ_MIN);
    setActiveBatteryLoad();
    scheduleNextSync();
    return;
  }

  setCpuFrequencyMhz(CPU_FREQ_MAX);

  bool ntpOk = false;
  bool weatherOk = false;

  const bool wifiOk = wifi.tryReconnect(WIFI_CONNECT_TIMEOUT);
  if (wifiOk) {

    delay(800);  // tiempo suficiente para stack

    // ======================
    // 🔁 NTP (respuesta nueva confirmada)
    // ======================
    // A bounded retry sequence absorbs transient DNS/NTP failures without
    // keeping the device awake indefinitely.
    for (uint8_t i = 0; i < 4 && !ntpOk; i++) {
      ntpOk = wifi.syncNtpNow();

      if (!ntpOk) {
        delay(300);  // pequeño retry delay
      }
    }

    // Keep the IP location cached; retries should repeat only the forecast
    // request after a successful location lookup.
    for (uint8_t i = 0; i < 4 && !weatherOk; i++) {
      weatherOk = updateWeather();

      if (!weatherOk) {
        delay(300);
      }
    }

    // The indicator represents whether Wi-Fi connected.
    // Show clock weather only after both time and weather refresh succeed.
    wifiConnected = true;
    clockWeatherVisible = ntpOk && weatherOk;
    if (ntpOk) {
      numberOfSyncs++;
      recordLastSyncTime();
    }
  } else {
    wifiConnected = false;
    // Preserve the most recent successful weather snapshot for the menu.
    // A failed Wi-Fi, NTP, or forecast refresh must not erase known data.
  }

  wifi.wifiOff();
  delay(1000);

  setCpuFrequencyMhz(CPU_FREQ_MIN);
  setActiveBatteryLoad();
  scheduleNextSync();
}

// =======================================================
// Setup
// =======================================================

void enterBoardMismatchSafeMode() {
  utils.setLed(true);
  // Keep USB responsive when the OLED is absent or not wired correctly.
  while (true) delay(1000);
}
void setup() {
  // Reuse the retained RTC with its saved timezone, even without Wi-Fi.
  wifi.applyClockTimezone();
  struct tm retainedTime = {};
  utils.getClockTime(retainedTime, wifi.isTimeSyncEnabled());
  utils.setupPins();
  utils.loadAlarmSettings(alarmEnabled, alarmHour, alarmMinute, alarmOneTime);
  Reminders::load();
  setCpuFrequencyMhz(CPU_FREQ_MAX);
  if (!display.begin()) enterBoardMismatchSafeMode();
  display.showMessage("Booting...");
  delay(1000);

  // ---- Modo upgrade si BOOT presionado ----
  if (gpio_get_level((gpio_num_t)BUTTON) == 0) {
    display.showMessage("Upgrade?");
    while (true) {
      delay(1000);  // evita watchdog reset
      if (gpio_get_level((gpio_num_t)BUTTON) == 0) break;
    }
  }

  // readPowerInputVoltage() is before the diode/correction, so using it as
  // the cell voltage makes a healthy battery look empty. Do not block startup
  // while USB power is present either.
  while (!utils.isUsbConnected(utils.readPowerInputVoltage()) &&
         utils.getBatteryPercent(utils.readBatteryVoltage()) < 15) {
    display.showMessage("LOW BATT");
    delay(1000);
  }

  // -------- Portal de configuración / firmware update --------
  // The update page is only served from this access point, so the same power
  // gate protects both portal configuration and OTA uploads.
  if (canUseWirelessPower()) {
    wifi.startPortalAsync();
    IPAddress ip = WiFi.softAPIP();
    display.showConfigScreen(ip);

    unsigned long t0 = millis();
    // When booting from battery, the BOOT button may still be held from the
    // wake-up press. Ignore it until released so it does not close the portal.
    bool portalButtonWasDown = gpio_get_level((gpio_num_t)BUTTON) == 0;
    while (millis() - t0 < CONFIG_PORTAL_TIME_MS) {
      wifi.handlePortal();
      bool portalButtonDown = gpio_get_level((gpio_num_t)BUTTON) == 0;
      if (!portalButtonDown) portalButtonWasDown = false;
      if (wifi.isConfigured() || wifi.isPortalCancelled() ||
          (portalButtonDown && !portalButtonWasDown)) {
        break;
      }
      yield();
    }

    wifi.stopPortal();
    delay(500);
    WiFi.mode(WIFI_STA);
  } else {
    display.showMessage("LOW BATT...");
    delay(2000);
    wifi.wifiOff();
  }

  brightlevel = wifi.getBrightness();
  setActiveBatteryLoad();
  displayMode = wifi.getDisplayMode();
  analogScreenSaver = wifi.getAnalogScreenSaver();
  if (displayMode > DISPLAY_MODE_ALWAYS_ON) displayMode = DISPLAY_MODE_STANDARD;
  display.setTimeFormat12Hour(wifi.getUse12HourTime());
  display.setTemperatureFahrenheit(wifi.getUseFahrenheit());
  wakeDisplaySeconds = wifi.getWakeDisplaySeconds();
  display.setBrightness(brightlevel);
  // The portal may have changed the timezone or selected manual time.
  wifi.applyClockTimezone();
  display.showMessage("Sync...");

  // -------- Primer intento NTP --------
  const uint16_t bootSyncCountBefore = numberOfSyncs;
  handleWifiAndNtp();
  display.showMessage(
    numberOfSyncs > bootSyncCountBefore ? "Sync OK" : "Sync failed");
  delay(800);

  struct tm timeinfo;

  // A manual portal entry must override any retained RTC value. It is stored
  // and displayed as UTC+0; NTP mode instead applies the portal timezone.
  if (!wifi.isTimeSyncEnabled()) {
    wifi.applyManualTimeIfNeeded();
  }

  // A failed sync leaves the existing RTC running. Manual entry above wins.
  if (utils.getClockTime(timeinfo, wifi.isTimeSyncEnabled())) {

    char dateStr[Utils::CLOCK_DATE_BUFFER_SIZE];
    utils.formatDate(timeinfo, dateStr, sizeof(dateStr), wifi.getSpanishDate());

    display.showClock(
      timeinfo.tm_hour, timeinfo.tm_min, dateStr, wifiConnected,
      alarmEnabled, alarmOneTime, customAwakeUntilUs > esp_timer_get_time(),
      Reminders::count());

  } else {
    // 🔥 opcional: mostrar error claro
    display.showMessage("NO TIME");
  }

  delay(2000);
  wakeStartUs = esp_timer_get_time();
}

// =======================================================
// Loop
// =======================================================
void finishReminderSync(bool clearSchedule) {
  // Close the transfer before clearing so an in-flight sync cannot refill the list.
  Reminders::stopSync();
  setCpuFrequencyMhz(CPU_FREQ_MIN);
  const bool down = gpio_get_level((gpio_num_t)BUTTON) == 0;
  wakeButtonReleasePending = down;
  wakeButtonReleasedMs = 0;
  buttonWasDown = down;
  menuLastPressMs = millis();
  wakeStartUs = esp_timer_get_time();
  if (clearSchedule) {
    display.showMessage(Reminders::clear() ? "All reminders cleared" : "Clear failed");
    reminderClearNoticeMs = millis();
  } else {
    showClockScreen();
  }
}

void handleReminderSync(uint32_t nowMs) {
  const bool down = gpio_get_level((gpio_num_t)BUTTON) == 0;
  if (down != reminderSyncRawDown) {
    reminderSyncRawDown = down;
    reminderSyncButtonChangedMs = nowMs;
  }

  if (down != reminderSyncButtonDown &&
      nowMs - reminderSyncButtonChangedMs >= MENU_DEBOUNCE_MS) {
    reminderSyncButtonDown = down;
    if (down) {
      reminderSyncHoldStartedMs = reminderSyncButtonChangedMs;
    } else if (reminderSyncHoldStartedMs != 0) {
      finishReminderSync(reminderSyncButtonChangedMs - reminderSyncHoldStartedMs >=
                         CLEAR_REMINDERS_HOLD_MS);
      return;
    }
  }

  if (down && reminderSyncHoldStartedMs != 0 &&
      nowMs - reminderSyncHoldStartedMs >= CLEAR_REMINDERS_HOLD_MS) {
    finishReminderSync(true);
    return;
  }

  switch (Reminders::updateSync(reminderClockTime())) {
    case Reminders::SyncUpdate::Saved:
      display.showMessage("Sync OK");
      break;
    case Reminders::SyncUpdate::Finished:
      if (reminderSyncHoldStartedMs == 0) finishReminderSync(false);
      break;
    case Reminders::SyncUpdate::Waiting:
      break;
  }
}

void loop() {

  // Capture Enter before OLED transfers, battery saves, or other work.
  // A dimmed chronograph must pause/resume on this press, then show its text.
  if (chronographActive) {
    handleChronographButton(millis());
    if (!chronographActive) return;
  }

  int64_t nowUs = esp_timer_get_time();

  // Check before menus, flashlight mode, or sleep can return from the loop.
  if (handleTimerAlarm(millis())) return;
  if (customAwakeUntilUs > 0 && nowUs >= customAwakeUntilUs) {
    customAwakeDurationUs = 0;
    customAwakeUntilUs = 0;
    startTimerAlarm(millis(), true);
    return;
  }

  if (isScheduledAlarmDue()) {
    startTimerAlarm(millis());
    return;
  }
  if (ringDueReminder()) return;

  if (Reminders::syncing()) {
    handleReminderSync(millis());
    delay(10);
    return;
  }

  if (reminderClearNoticeMs != 0) {
    if (millis() - reminderClearNoticeMs < CLEAR_REMINDERS_NOTICE_MS) {
      delay(10);
      return;
    }
    reminderClearNoticeMs = 0;
    wakeStartUs = nowUs;
    showClockScreen();
  }

  if (flashlightActive) {
    updateFlashlight(millis());
    delay(5);
    return;
  }
  /* ===================== MODO DORMIDO ===================== */
  if (!deviceAwake) {

    if (customAwakeUntilUs > 0) {
      nowUs = esp_timer_get_time();
      int64_t remainingUs = customAwakeUntilUs - nowUs;

      if (remainingUs <= 0) {
        deviceAwake = true;
        wakeStartUs = nowUs;
        customAwakeDurationUs = 0;
        customAwakeUntilUs = 0;
        startTimerAlarm(millis(), true);
        return;
      }

      uint32_t remainingSeconds = utils.remainingUsToSeconds(remainingUs);
      if (remainingSeconds > 60) remainingSeconds = 60;
      if (screenSaverActive && displayMode == DISPLAY_MODE_STANDARD) {
        const uint32_t refreshSeconds = secondsUntilDisplayRefresh();
        if (refreshSeconds < remainingSeconds) remainingSeconds = refreshSeconds;
      }
      remainingSeconds = limitWakeToNextScheduledEvent(remainingSeconds, nowUs);
      sleepWakePurpose = WAKE_FOR_COUNTDOWN;
      utils.configureWakeSources(remainingSeconds, false);
    } else if (screenSaverActive) {
      uint32_t screenSaverWakeSeconds = secondsUntilDisplayRefresh();

      if (screenSaverWakeSeconds < 2) {
        screenSaverWakeSeconds = 2;
      }

      if (displayMode == DISPLAY_MODE_BATTERY_SAVE) {
        int64_t remainingUs =
          ((int64_t)BATTERY_SAVE_TIMEOUT_MS * 1000) - (nowUs - screenSaverStartUs);
        uint32_t batteryWakeSeconds = utils.remainingUsToSeconds(remainingUs);
        if (batteryWakeSeconds < 2) batteryWakeSeconds = 2;
        if (batteryWakeSeconds < screenSaverWakeSeconds) {
          screenSaverWakeSeconds = batteryWakeSeconds;
        }
      }

      screenSaverWakeSeconds =
        limitWakeToNextScheduledEvent(screenSaverWakeSeconds, nowUs);
      sleepWakePurpose = WAKE_FOR_SCREENSAVER;
      utils.configureWakeSources(screenSaverWakeSeconds, false);
    } else {
      sleepWakePurpose = WAKE_FOR_SYNC;
      uint32_t syncWakeSeconds =
        limitWakeToNextScheduledEvent(
          wifi.isTimeSyncEnabled() ? wifi.getTimeSyncIntervalSeconds()
                                   : STANDARD_SYNC_INTERVAL_SECONDS,
          nowUs);
      utils.configureWakeSources(syncWakeSeconds, false);
    }

    utils.preparePinsForSleep();
    esp_light_sleep_start();
    utils.setupPins();

    esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_cause();
    nowUs = esp_timer_get_time();

    // Ring before starting a potentially slow Wi-Fi synchronization.
    if (customAwakeUntilUs > 0 && nowUs >= customAwakeUntilUs) {
      customAwakeDurationUs = 0;
      customAwakeUntilUs = 0;
      startTimerAlarm(millis(), true);
      return;
    }

    // --- TIMER ---
    if (cause == ESP_SLEEP_WAKEUP_TIMER) {
      deviceAwake = true;
      wakeStartUs = nowUs;

      if (isScheduledAlarmDue()) {
        startTimerAlarm(millis());
        return;
      }
      if (ringDueReminder()) return;

      bool syncDue = wifi.isTimeSyncEnabled() &&
        (nextSyncUs <= 0 || nowUs >= nextSyncUs);
      if (syncDue) {
        handleWifiAndNtp();
        nowUs = esp_timer_get_time();
        wakeStartUs = nowUs;
      }

      if (sleepWakePurpose == WAKE_FOR_COUNTDOWN) {
        if (customAwakeUntilUs > 0 && nowUs < customAwakeUntilUs) {
          deviceAwake = false;
          if (displayMode == DISPLAY_MODE_OFF) {
            screenSaverActive = false;
            display.off();
          } else {
            screenSaverActive = true;
            showScreenSaverClock();
          }
          return;
        }

        customAwakeDurationUs = 0;
        customAwakeUntilUs = 0;
        sleepWakePurpose = WAKE_FOR_SYNC;
        startTimerAlarm(millis(), true);
        return;
      }

      if (sleepWakePurpose == WAKE_FOR_SCREENSAVER) {
        bool batterySaveExpired =
          displayMode == DISPLAY_MODE_BATTERY_SAVE &&
          (nowUs - screenSaverStartUs) >= ((int64_t)BATTERY_SAVE_TIMEOUT_MS * 1000);

        if (batterySaveExpired) {
          screenSaverActive = false;
          deviceAwake = false;
          display.off();
          return;
        }

        deviceAwake = false;
        showScreenSaverClock();
        return;
      }

      sleepWakePurpose = WAKE_FOR_SYNC;

      if (displayMode != DISPLAY_MODE_STANDARD && displayMode != DISPLAY_MODE_ALWAYS_ON) {
        deviceAwake = false;
        display.off();
        return;
      }

      // A background sync must not light Standard's display overnight.
      deviceAwake = false;
      enterScreenSaver();
      return;
    }

    // --- BOOT button ---
    if (cause == ESP_SLEEP_WAKEUP_GPIO && gpio_get_level((gpio_num_t)BUTTON) == 0) {
      deviceAwake = true;
      wakeStartUs = nowUs;
      buttonWasDown = true;
      wakeButtonReleasePending = true;
      wakeButtonReleasedMs = 0;
      menuLastPressMs = millis();
      exitScreenSaver();

      struct tm timeinfo;
      wakeUpSequence(timeinfo);
      return;
    }

    return;
  }

  /* ===================== MODO DESPIERTO ===================== */

  updateLedTest(millis());

  if (chronographActive) {
    updateChronographBrightness(millis());

    // A running countdown keeps priority over the chronograph.
    if (customAwakeUntilUs > 0 && nowUs >= customAwakeUntilUs) {
      customAwakeDurationUs = 0;
      customAwakeUntilUs = 0;
      startTimerAlarm(millis(), true);
      return;
    }

    // Enter was already serviced before any display or background work.
    if (chronographActive) {
      nowUs = esp_timer_get_time();
      showChronographScreen(nowUs);
      wakeStartUs = nowUs;
    }
    return;
  }

  if ((nowUs - lastLoopUs) > 10000) {
    lastLoopUs = nowUs;
    handleButtonMenu(millis());
  }

  // Give a newly opened mode control of the next loop.
  if (chronographActive || flashlightActive || Reminders::syncing()) return;

  if (menuActive) {
    static uint32_t lastCompactMenuRefreshMs = 0;
    if (millis() - lastCompactMenuRefreshMs >= 300) {
      lastCompactMenuRefreshMs = millis();
      if (aboutInfoActive) {
        display.showAbout(brightlevel, numberOfSyncs, wifi.lastCity,
                          wifi.getTimezoneOffsetMinutes());
      } else if (weatherInfoActive) {
      display.showWeatherInfo(
        weatherInfoValid, wifi.lastCity, weatherTemp, weatherHum,
        weatherSunriseHour, weatherSunriseMinute,
        weatherSunsetHour, weatherSunsetMinute,
        weatherUpdateYear, weatherUpdateMonth, weatherUpdateDay,
        weatherUpdateHour, weatherUpdateMinute);
      } else if (!calendarActive && !ledTestActive && !wifiTestActive) {
        showCurrentMenu();
      }
    }
    wakeStartUs = nowUs;
    return;
  }

  // Check near the real second boundary, but redraw only when the displayed
  // second changes. Screensaver and sleep refresh intervals remain unchanged.
  if (nextClockSecondCheckUs <= 0 || nowUs >= nextClockSecondCheckUs) {
    nextClockSecondCheckUs = nowUs + 100000LL;
    struct tm currentTime = {};
    if (utils.getClockTime(currentTime, wifi.isTimeSyncEnabled()) &&
        currentTime.tm_sec != lastClockDisplayedSecond) {
      showClockScreen();
      nowUs = esp_timer_get_time();
    }
  }

  // --- Timeout para volver a dormir ---
  bool customTimerDone = customAwakeUntilUs > 0 && nowUs >= customAwakeUntilUs;
  bool defaultTimerDone =
    customAwakeUntilUs == 0 &&
    (nowUs - wakeStartUs) > ((int64_t)wakeDisplaySeconds * 1000000LL);
  bool timerScreenShouldTurnOff =
    customAwakeUntilUs > 0 &&
    !screenSaverActive &&
    (nowUs - wakeStartUs) > ((int64_t)wakeDisplaySeconds * 1000000LL);

  if (customTimerDone) {
    customAwakeDurationUs = 0;
    customAwakeUntilUs = 0;
    startTimerAlarm(millis(), true);
    return;
  }

  if (timerScreenShouldTurnOff) {
    deviceAwake = false;
    if (displayMode == DISPLAY_MODE_OFF) {
      screenSaverActive = false;
      display.off();
    } else {
      enterScreenSaver();
    }
    return;
  }

  if (defaultTimerDone) {
    customAwakeDurationUs = 0;
    customAwakeUntilUs = 0;
    deviceAwake = false;
    if (displayMode == DISPLAY_MODE_OFF) {
      screenSaverActive = false;
      display.off();
    } else {
      enterScreenSaver();
    }
    return;
  }
}
