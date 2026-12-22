#ifndef DISPLAY_MANAGER_H
#define DISPLAY_MANAGER_H

#include <Arduino.h>
#include <Wire.h>
#include <U8g2lib.h>
#include <WiFi.h>
#include "Utils.h"
#include "pins.h"
#include <deafultValues.h>

class DisplayManager {
public:
  DisplayManager();

  bool begin();
  void showClock(int h, int m, const char* dateStr, bool connected,
                 bool alarmOn = false, bool alarmOneTime = false,
                 bool timerOn = false, uint8_t reminderCount = 0);
  void showConfigScreen(IPAddress ip);
  void showMessage(const char* text);
  void showMenu(const char* title, const char* const* items, uint8_t itemCount, uint8_t selectedIndex,
                bool alarmOneTime = false);
  void showMenuValue(const char* title, const char* value);
  void showWifiNetworkList(uint8_t page, uint8_t totalPages,
                           const String* ssids, const int* rssis,
                           uint8_t networkCount);
  void showTimerSetMenu(uint8_t minutes, const char* title = "Timer",
                        bool editing = true);
  void showChronograph(uint8_t hours, uint8_t minutes, uint8_t seconds,
                       bool running, bool showText);
  void showTimeSetMenu(uint8_t hour, uint8_t minute, uint8_t second,
                       uint8_t field);
  void showAlarmSetMenu(uint8_t hour, uint8_t minute, uint8_t field);
  void showDateSetMenu(uint8_t day, uint8_t month, int year, uint8_t field);
  void showDisplayModeMenu(uint8_t mode);
  void showScreenSaverClock(int h, int m, uint8_t position, bool timerOn = false, uint8_t timerPercent = 100);
  void showAnalogScreenSaverClock(int h, int m, uint8_t position,
                                 bool timerOn = false, uint8_t timerPercent = 100);
  void showAlarmAlert(int h, int m, bool countdown = false);
  void showReminderAlert(const char* message);
  void updateReminderPage(uint32_t elapsedMs);
  void showReminderSync(uint32_t pin);

  void off();
  void on();

  void setBrightness(int level);
  void setTimeFormat12Hour(bool enabled);
  void setTemperatureFahrenheit(bool enabled);
  void showAbout(int brillo, int syncCount, const String& city,
                 int timezoneOffsetMinutes);
  void showWeatherInfo(bool available, const String& city,
                       float temperature, float humidity,
                       uint8_t sunriseHour, uint8_t sunriseMinute,
                       uint8_t sunsetHour, uint8_t sunsetMinute,
                       int updateYear, uint8_t updateMonth,
                       uint8_t updateDay, uint8_t updateHour,
                       uint8_t updateMinute);
  void showCalendar(bool available, int year, uint8_t month,
                    uint8_t currentDay);

private:
  U8G2_SSD1306_128X64_NONAME_F_HW_I2C u8g2;

  // Same controller RAM window as the 4.5 hardware.
  const int xOffset = 28;
  const int yOffset = 24;
  char reminderLines[4][9] = {};
  uint8_t reminderRows = 0;
  uint8_t reminderPage = 0;
  const int width = 72;
  const int height = 40;
  bool timeFormat12Hour = false;
  bool temperatureFahrenheit = false;

  void drawWifiIcon(bool connected);
  void drawBatteryIcon();
  void drawAlarmIcon(int x, bool oneTime = false);
  void drawTimerIcon(int x);
  void drawReminderCount(int x, uint8_t count);
  void textLine(const String& text, int baseline, bool centered = true,
                const uint8_t* font = u8g2_font_5x8_tf);
  void largeMenuLabel(const String& label);
  void editor(const char* title, const char* field, const char* value);
};

extern DisplayManager display;
#endif
