#ifndef PINS_H
#define PINS_H
#include <Arduino.h>
#include "deafultValues.h"
constexpr uint8_t SDA_PIN = 5;
constexpr uint8_t SCL_PIN = 6;
constexpr uint8_t OLED_SDA_PIN = SDA_PIN;
constexpr uint8_t OLED_SCL_PIN = SCL_PIN;
constexpr uint8_t OLED_I2C_ADDRESS = 0x3C;
constexpr uint8_t BUTTON = 9;  // ESP32-C3 BOOT, active-low
constexpr uint8_t LED_PIN = 8; // conventional LED: LOW=on, HIGH=off
constexpr uint8_t BUZZER_PIN = 7;
constexpr bool BATTERY_MONITOR_ENABLED = true;
constexpr uint8_t BATTERY_PIN = 3;
// BAT+ -> 100k -> GPIO3 -> 100k -> GND; no series diode.
constexpr float BATTERY_VOLTAGE_CORRECTION_V = 0.0f;
static_assert(BUTTON != BATTERY_PIN && LED_PIN != BUZZER_PIN, "Hardware pin conflict");
#endif
