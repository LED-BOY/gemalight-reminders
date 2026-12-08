#ifndef DEFAULTVALUES_H
#define DEFAULTVALUES_H

#include <Arduino.h>

// Dedicated ESP32-C3 compact hardware. Pin assignments are in pins.h.

// =======================
// firmware version
// =======================
static constexpr const char* FIRMWARE_VERSION = "6.4.2-compact";

// =======================
// CPU Frequency
// =======================
constexpr uint32_t CPU_FREQ_MIN = 10; // cambiar acá
constexpr uint32_t CPU_FREQ_MAX = 80; // cambiar acá

// =======================
// Timing
// =======================

constexpr uint8_t DEFAULT_WAKE_DISPLAY_SECONDS = 4;
constexpr uint32_t BATTERY_SAVE_TIMEOUT_MS = 3600000UL; // 1 hour
constexpr uint32_t CONFIG_PORTAL_TIME_MS = 60000UL; // 60 s
constexpr uint16_t OLED_I2C_TIMEOUT_MS = 50;
constexpr uint8_t OLED_INIT_ATTEMPTS = 3;
// =======================
// Menu
// =======================
constexpr uint32_t MENU_DEBOUNCE_MS = 40;
constexpr uint32_t WAKE_BUTTON_RELEASE_DEBOUNCE_MS = 50;
constexpr uint32_t MENU_TIMEOUT_MS = 4000;
constexpr uint32_t SINGLE_BUTTON_ENTER_WAIT_MS = 3000;
constexpr uint32_t EDIT_HOLD_INITIAL_MS = 350;
constexpr uint32_t EDIT_HOLD_REPEAT_MS = 200;
constexpr uint32_t CHRONOGRAPH_EXIT_HOLD_MS = 2200;
constexpr uint32_t CHRONOGRAPH_DIM_TIMEOUT_MS = 2000;
constexpr uint32_t CHRONOGRAPH_MAX_SECONDS = 99UL * 3600UL + 59UL * 60UL + 59UL;

// =======================
// Timer alarm
// =======================
constexpr uint32_t TIMER_ALARM_MAX_MS = 30000;
constexpr uint32_t TIMER_ALARM_TOGGLE_MS = 250;
constexpr uint16_t BUZZER_FREQ_HZ = 4000;

// =======================
// Display
// =======================

constexpr uint8_t DEFAULT_BRIGHTNESS = 1;
constexpr uint32_t DISPLAY_REFRESH_INTERVAL_SECONDS = 60;


// =======================
// Wireless power gate
// =======================
constexpr uint8_t MIN_BATTERY_PERCENT_FOR_WIFI = 20;

// =======================
// Sync
// =======================

constexpr uint32_t STANDARD_SYNC_INTERVAL_SECONDS = 3600;       // 1 hour
constexpr uint32_t BATTERY_SAVER_SYNC_INTERVAL_SECONDS = 21600; // 6 hours
constexpr uint16_t SYNC_INTERVAL_BEFORE_SLEEP = 1800;   // 30 min

// =======================
// Timezone
// =======================

// Until automatic IP detection succeeds, the neutral fallback is UTC+0.
constexpr int DEFAULT_TIMEZONE_OFFSET = 0;
constexpr int DEFAULT_MANUAL_TIMEZONE_OFFSET = 0;

// =======================
// WiFi
// =======================

constexpr uint32_t WIFI_CONNECT_TIMEOUT = 8000;

// =======================
// Year
// =======================
constexpr int DEFAULT_YEAR = 2026;

#endif
