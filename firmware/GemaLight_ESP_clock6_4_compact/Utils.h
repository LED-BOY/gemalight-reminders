#ifndef UTILS_H
#define UTILS_H

#include <Arduino.h>
#include <time.h>
#include <esp_timer.h>
#include <esp_sleep.h>
#include <pins.h>
#include "driver/gpio.h"
#include "hal/gpio_ll.h"
#include "soc/gpio_struct.h"

class Utils {
public:

  // Formatea fecha en DD/MM
  static constexpr size_t CLOCK_DATE_BUFFER_SIZE = sizeof("MIÉ 31 DIC");
  void formatDate(const tm &t, char *buffer, size_t bufferSize, bool spanish);

  bool getClockTime(struct tm &timeinfo, bool useLocalTime);
  bool setDateTime(int year, uint8_t month, uint8_t day,
                   uint8_t hour, uint8_t minute, uint8_t second);
  int dateKey(const struct tm &timeinfo);
  uint8_t daysInMonth(int year, uint8_t month);

  void loadAlarmSettings(bool &enabled, uint8_t &hour, uint8_t &minute,
                         bool &oneTime);
  void saveAlarmSettings(bool enabled, uint8_t hour, uint8_t minute,
                         bool oneTime);
  bool isAlarmDue(bool enabled, uint8_t hour, uint8_t minute,
                  int &lastFiredDateKey, bool useLocalTime);
  uint32_t limitWakeToNextAlarm(uint32_t requestedSeconds, bool enabled,
                                uint8_t hour, uint8_t minute,
                                bool useLocalTime);
  uint32_t limitWakeToDeadline(uint32_t requestedSeconds,
                               int64_t deadlineUs, int64_t nowUs);

  void configureWakeSources(uint32_t syncInterval, bool alignToHour = true);
  void configureButtonWakeOnly();
  uint32_t remainingUsToSeconds(int64_t remainingUs);
  uint8_t getTimerRemainingPercent(int64_t untilUs, int64_t durationUs);
  bool setSystemTime(time_t newTime);
  int getBatteryPercent(float v);
  int getBatteryDisplayPercent(float voltage);
  float readPowerInputVoltage();
  float readBatteryVoltage();
  bool isUsbConnected(float powerInputVoltage);
  void setupPins();
  void preparePinsForSleep(bool keepLedOn = false);
  void gpioOutputLow(uint8_t pin);
  void gpioOutputHigh(uint8_t pin);
  void setLed(bool on);
  void buzzerOn();
  void buzzerOff();
  void buzzerEnd();
};


extern Utils utils;
#endif
