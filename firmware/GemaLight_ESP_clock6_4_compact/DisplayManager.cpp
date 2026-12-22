#include "DisplayManager.h"
#include <math.h>

DisplayManager display;
DisplayManager::DisplayManager() : u8g2(U8G2_R0, U8X8_PIN_NONE) {}

bool DisplayManager::begin() {
  if (!Wire.begin(OLED_SDA_PIN, OLED_SCL_PIN)) return false;
  Wire.setTimeOut(OLED_I2C_TIMEOUT_MS);
  Wire.setClock(400000);
  bool found = false;
  for (uint8_t i = 0; i < OLED_INIT_ATTEMPTS; ++i) {
    Wire.beginTransmission(OLED_I2C_ADDRESS);
    if (Wire.endTransmission() == 0) { found = true; break; }
    delay(20);
  }
  if (!found) return false;
  u8g2.setI2CAddress(OLED_I2C_ADDRESS << 1);
  u8g2.begin();
  u8g2.setClipWindow(xOffset, yOffset, xOffset + width, yOffset + height);
  setBrightness(DEFAULT_BRIGHTNESS);
  return true;
}

void DisplayManager::setBrightness(int level) {
  switch (level) {

    case 0:
      // Extra-dim level reserved for the screensaver.
      u8g2.setContrast(5);
      u8g2.sendF("ca", 0xDB, 0x00);
      u8g2.sendF("ca", 0xD9, 0x22);
      break;

    case 1:
      u8g2.setContrast(20);
      u8g2.sendF("ca", 0xDB, 0x00);
      u8g2.sendF("ca", 0xD9, 0x22);
      break;

    case 2:
      u8g2.setContrast(90);
      u8g2.sendF("ca", 0xDB, 0x20);
      u8g2.sendF("ca", 0xD9, 0x55);
      break;

    default:
    case 3:
      u8g2.setContrast(255);
      u8g2.sendF("ca", 0xDB, 0x30);
      u8g2.sendF("ca", 0xD9, 0xF1);  // safer than 0xFF
      break;
  }
}
void DisplayManager::setTimeFormat12Hour(bool enabled) { timeFormat12Hour = enabled; }
void DisplayManager::setTemperatureFahrenheit(bool enabled) { temperatureFahrenheit = enabled; }

// Small text always stays inside the physical glass. Long menu labels scroll.
void DisplayManager::textLine(const String& text, int baseline, bool centered, const uint8_t* font) {
  u8g2.setFont(font);
  int w = u8g2.getStrWidth(text.c_str());
  int x = xOffset + (centered && w <= width ? (width - w) / 2 : 0);
  if (w > width) {
    const uint32_t step = (millis() / 300) % (w - width + 17);
    x -= constrain((int)step - 8, 0, w - width);
  }
  u8g2.drawStr(x, yOffset + baseline, text.c_str());
}

void DisplayManager::drawBatteryIcon() {
  const int percent = utils.getBatteryDisplayPercent(utils.readBatteryVoltage());
  u8g2.drawFrame(xOffset, yOffset, 12, 7);
  u8g2.drawBox(xOffset + 12, yOffset + 2, 2, 3);
  if (percent > 0) u8g2.drawBox(xOffset + 1, yOffset + 1, 10 * percent / 100, 5);
}
void DisplayManager::drawWifiIcon(bool connected) {
  for (int i = 0; i < 4; ++i) {
    const int x = xOffset + width - 11 + i * 3;
    u8g2.drawVLine(x, yOffset + 6 - (connected ? i * 2 : 0), connected ? i * 2 + 1 : 1);
  }
}
void DisplayManager::drawAlarmIcon(int x, bool oneTime) {
  static const uint8_t bell[] = {
    0x10,0x00, 0x28,0x00, 0x44,0x00, 0x44,0x00,
    0x82,0x00, 0xFE,0x00, 0x10,0x00
  };
  static const uint8_t one[] = {0x02,0x03,0x02,0x02,0x02,0x02,0x07};
  u8g2.drawXBMP(x, yOffset, 9, 7, bell);
  if (oneTime) u8g2.drawXBMP(x + 10, yOffset, 3, 7, one);
}
void DisplayManager::drawTimerIcon(int x) {
  static const uint8_t hourglass[] = {0x1F,0x0A,0x04,0x04,0x0A,0x11,0x1F};
  u8g2.drawXBMP(x, yOffset, 5, 7, hourglass);
}
void DisplayManager::drawReminderCount(int x, uint8_t count) {
  // Opposing curved arrows, matching the reference at the glass's scale.
  static const uint8_t sync[] = {0x1C,0x42,0xE1,0x87,0x42,0x20,0x1C};
  u8g2.drawXBMP(x, yOffset, 8, 7, sync);
  char value[4];
  snprintf(value, sizeof(value), "%u", static_cast<unsigned>(count));
  u8g2.setFont(u8g2_font_6x10_tf);
  u8g2.drawStr(x + 9, yOffset + 7, value);
}

void DisplayManager::showClock(int h, int m, const char* dateStr,
    bool connected, bool alarmOn, bool alarmOneTime, bool timerOn,
    uint8_t reminderCount) {
  u8g2.clearBuffer();
  drawBatteryIcon();
  if (timerOn) drawTimerIcon(xOffset + 17);
  if (alarmOn) drawAlarmIcon(xOffset + 24, alarmOneTime);
  if (reminderCount) drawReminderCount(xOffset + 38, reminderCount);
  drawWifiIcon(connected);

  // Main clock deliberately has hours and minutes only.
  const int hour = timeFormat12Hour ? (h + 11) % 12 + 1 : h;
  char value[8];
  snprintf(value, sizeof(value), "%d:%02d", hour, m);
  u8g2.setFont(u8g2_font_logisoso20_tn);
  u8g2.drawStr(xOffset + (width - u8g2.getStrWidth(value)) / 2, yOffset + 30, value);
  if (timeFormat12Hour) {
    u8g2.setFont(u8g2_font_4x6_tf);
    u8g2.drawStr(xOffset + width - 8, yOffset + height - 1, h < 12 ? "AM" : "PM");
  }
  // Leave room at the right for AM/PM in twelve-hour mode.
  u8g2.setFont(u8g2_font_6x10_tf);
  const int dateArea = timeFormat12Hour ? width - 10 : width;
  u8g2.drawUTF8(xOffset + (dateArea - u8g2.getUTF8Width(dateStr)) / 2, yOffset + 39, dateStr);
  u8g2.sendBuffer();
}

void DisplayManager::showConfigScreen(IPAddress ip) {
  u8g2.clearBuffer();
  // Three larger rows; BOOT still closes setup, without a fourth hint row.
  textLine("ClockSetup", 10, true, u8g2_font_6x10_tf);
  textLine("PS:12345678", 24, true, u8g2_font_6x10_tf);
  textLine(ip.toString(), 38, true, u8g2_font_6x10_tf);
  u8g2.sendBuffer();
}
void DisplayManager::showMessage(const char* text) {
  u8g2.clearBuffer();
  const uint8_t* font = u8g2_font_helvB14_tr;
  u8g2.setFont(font);
  if (u8g2.getStrWidth(text) <= width) {
    const int baseline = (height + u8g2.getAscent() + u8g2.getDescent()) / 2;
    textLine(text, baseline, true, font);
  } else {
    font = u8g2_font_7x13B_tf;
    u8g2.setFont(font);
    constexpr int lineHeight = 13;
    const int charsPerLine = width / 7;
    String lines[3];
    int lineCount = 0;
    String remaining(text);
    while (remaining.length() && lineCount < 3) {
      int count = min((int)remaining.length(), charsPerLine);
      if (count < (int)remaining.length()) {
        const int space = remaining.lastIndexOf(' ', count);
        if (space > 0) count = space;
      }
      lines[lineCount++] = remaining.substring(0, count);
      remaining.remove(0, count);
      remaining.trim();
    }
    const int baseline =
      (height + u8g2.getAscent() + u8g2.getDescent() - (lineCount - 1) * lineHeight) / 2;
    for (int i = 0; i < lineCount; ++i) {
      textLine(lines[i], baseline + i * lineHeight, true, font);
    }
  }
  u8g2.sendBuffer();
}
// Give the selected item the available middle area; keep only the hints small.
void DisplayManager::largeMenuLabel(const String& label) {
  const uint8_t* const font = u8g2_font_7x13B_tf;
  u8g2.setFont(font);
  if (u8g2.getStrWidth(label.c_str()) <= width) {
    textLine(label, 25, true, font);
    return;
  }

  int split = -1;
  int bestWidth = width + 1;
  for (unsigned int i = 1; i < label.length(); ++i) {
    if (label[i] != ' ') continue;
    const int left = u8g2.getStrWidth(label.substring(0, i).c_str());
    const int right = u8g2.getStrWidth(label.substring(i + 1).c_str());
    const int widest = max(left, right);
    if (widest < bestWidth) {
      split = i;
      bestWidth = widest;
    }
  }
  if (split >= 0) {
    textLine(label.substring(0, split), 17, true, font);
    textLine(label.substring(split + 1), 31, true, font);
  } else {
    textLine(label, 25, true, font);
  }
}
void DisplayManager::showMenu(const char* title, const char* const* items, uint8_t count, uint8_t selected, bool oneTime) {
  u8g2.clearBuffer();
  if (count == 0) { u8g2.sendBuffer(); return; }
  selected %= count;
  char counter[12];
  snprintf(counter, sizeof(counter), "%u/%u", selected + 1, count);
  textLine(title, 6, false, u8g2_font_4x6_tf);
  const int counterX = xOffset + width - u8g2.getStrWidth(counter);
  u8g2.drawStr(counterX, yOffset + 6, counter);
  const String label = String(items[selected]) +
    (oneTime && String(items[selected]) == "ALARM" ? " 1" : "");
  largeMenuLabel(label);
  textLine("Press > Wait 3s=OK", 39, true, u8g2_font_4x6_tf);
  u8g2.sendBuffer();
}
void DisplayManager::showMenuValue(const char* title, const char* value) {
  u8g2.clearBuffer();
  textLine(title, 6, true, u8g2_font_4x6_tf);
  largeMenuLabel(value);
  textLine("Press/hold; 3s=OK", 39, true, u8g2_font_4x6_tf);
  u8g2.sendBuffer();
}
void DisplayManager::showWifiNetworkList(uint8_t page, uint8_t totalPages,
    const String* ssids, const int* rssis, uint8_t count) {
  u8g2.clearBuffer();
  char line[28];
  snprintf(line, sizeof(line), "WiFi %u/%u", page + 1, totalPages);
  textLine(line, 8);
  if (!count) textLine("No networks", 22);
  for (uint8_t i = 0; i < count && i < 3; ++i) {
    String name = ssids[i].substring(0, 12);
    snprintf(line, sizeof(line), "%s %d", name.c_str(), rssis[i]);
    textLine(line, 16 + 9 * i, false);
  }
  u8g2.sendBuffer();
}
void DisplayManager::showTimerSetMenu(uint8_t minutes, const char* title, bool editing) {
  char value[4]; snprintf(value, sizeof(value), "%u", minutes);
  u8g2.clearBuffer();
  textLine(String(title) + " (min)", 6, true, u8g2_font_4x6_tf);
  textLine(value, 31, true, u8g2_font_logisoso22_tn);
  if (editing) textLine("Press/hold 3s=OK", 39, true, u8g2_font_4x6_tf);
  u8g2.sendBuffer();
}
void DisplayManager::editor(const char* title, const char* field, const char* value) {
  u8g2.clearBuffer();
  textLine(String(title) + ": " + field, 6, true, u8g2_font_4x6_tf);
  textLine(value, 31, true, u8g2_font_logisoso22_tn);
  textLine("Hold=+ 3s=next", 39, true, u8g2_font_4x6_tf);
  u8g2.sendBuffer();
}
void DisplayManager::showTimeSetMenu(uint8_t h, uint8_t m, uint8_t s, uint8_t field) {
  const char* names[] = {"Hours", "Minutes", "Seconds"};
  char value[4]; snprintf(value, sizeof(value), "%02u", field == 0 ? h : field == 1 ? m : s);
  editor("Time", names[min(field, (uint8_t)2)], value);
}
void DisplayManager::showAlarmSetMenu(uint8_t h, uint8_t m, uint8_t field) {
  char value[4]; snprintf(value, sizeof(value), "%02u", field == 0 ? h : m);
  editor("Alarm", field == 0 ? "Hours" : "Minutes", value);
}
void DisplayManager::showDateSetMenu(uint8_t day, uint8_t month, int year, uint8_t field) {
  const char* names[] = {"Month", "Day", "Year"};
  char value[8]; snprintf(value, sizeof(value), "%d", field == 0 ? month : field == 1 ? day : year);
  editor("Date", names[min(field, (uint8_t)2)], value);
}
void DisplayManager::showDisplayModeMenu(uint8_t mode) {
  showMenuValue("Display always on", mode == 0 ? "Standard" : mode == 1 ? "Battery saver" :
                mode == 3 ? "Always on" : "Off");
}
void DisplayManager::showChronograph(uint8_t hours, uint8_t minutes, uint8_t seconds, bool running, bool showText) {
  u8g2.clearBuffer();
  textLine(running ? ">" : "||", 7);
  char value[12]; snprintf(value, sizeof(value), "%02u:%02u:%02u", hours, minutes, seconds);
  u8g2.setFont(u8g2_font_7x13B_tf);
  u8g2.drawStr(xOffset + (width - u8g2.getStrWidth(value)) / 2, yOffset + 25, value);
  if (showText) textLine("Hold BOOT=exit", 39);
  u8g2.sendBuffer();
}
void DisplayManager::showScreenSaverClock(int h, int m, uint8_t position, bool timerOn, uint8_t percent) {
  u8g2.clearBuffer();
  char value[8]; snprintf(value, sizeof(value), "%d:%02d", timeFormat12Hour ? (h + 11) % 12 + 1 : h, m);
  u8g2.setFont(u8g2_font_logisoso16_tn);
  const int w = u8g2.getStrWidth(value);
  const int x = xOffset + 1 + (position % 3) * (width - w - 2) / 2;
  const int y = yOffset + 19 + (position % 9 / 3) * 6;
  u8g2.drawStr(x, y, value);
  if (timeFormat12Hour) {
    u8g2.setFont(u8g2_font_4x6_tf);
    u8g2.drawStr(xOffset + width - 8, yOffset + height - 1, h < 12 ? "AM" : "PM");
  }
  if (timerOn) u8g2.drawHLine(xOffset, yOffset, min(percent, (uint8_t)100) * width / 100);
  u8g2.sendBuffer();
}
void DisplayManager::showAnalogScreenSaverClock(int h, int m, uint8_t position, bool timerOn, uint8_t percent) {
  u8g2.clearBuffer();
  const int cx = xOffset + 36 + ((int)(position % 3) - 1) * 12;
  const int cy = yOffset + 20 + ((int)(position % 9 / 3) - 1);
  constexpr float turn = 6.28318530718f;
  for (int i = 0; i < 12; ++i) {
    const float a = i * turn / 12;
    const int r = i % 3 == 0 ? 12 : 14;
    u8g2.drawLine(cx + lroundf(sinf(a) * r), cy - lroundf(cosf(a) * r),
                  cx + lroundf(sinf(a) * 16), cy - lroundf(cosf(a) * 16));
  }
  const float hour = ((h % 12) + m / 60.0f) * turn / 12;
  const float minute = m * turn / 60;
  u8g2.drawLine(cx, cy, cx + lroundf(sinf(hour) * 8), cy - lroundf(cosf(hour) * 8));
  u8g2.drawLine(cx, cy, cx + lroundf(sinf(minute) * 12), cy - lroundf(cosf(minute) * 12));
  u8g2.drawDisc(cx, cy, 1);
  if (timerOn) u8g2.drawHLine(xOffset, yOffset, min(percent, (uint8_t)100) * width / 100);
  u8g2.sendBuffer();
}
void DisplayManager::showAlarmAlert(int h, int m, bool countdown) {
  char value[12];
  snprintf(value, sizeof(value), "%d:%02d", timeFormat12Hour ? (h + 11) % 12 + 1 : h, m);
  String label = countdown ? "TIMER" : "ALARM";
  if (timeFormat12Hour) label += (h < 12 ? " AM" : " PM");
  u8g2.clearBuffer();
  textLine(label, 10, true, u8g2_font_7x13B_tf);
  u8g2.setFont(u8g2_font_logisoso24_tn);
  textLine(value, 38, true, u8g2.getStrWidth(value) <= width ?
           u8g2_font_logisoso24_tn : u8g2_font_logisoso22_tn);
  u8g2.sendBuffer();
}

void DisplayManager::showReminderAlert(const char* message) {
  // Two rows of eight bold glyphs per page. Wrap words when the rest still fits.
  const size_t length = strlen(message);
  size_t start = 0;
  reminderRows = 0;
  while (start < length && reminderRows < 4) {
    size_t count = min(size_t(8), length - start);
    if (start + count < length && message[start + count] != ' ') {
      for (size_t split = count; split > 1; --split) {
        if (message[start + split - 1] == ' ' &&
            length - start - split <= 8U * (3 - reminderRows)) {
          count = split - 1;
          break;
        }
      }
    }
    char* line = reminderLines[reminderRows++];
    memcpy(line, message + start, count);
    line[count] = 0;
    start += count;
    while (message[start] == ' ') ++start;
  }
  reminderPage = 255;
  updateReminderPage(0);
}

void DisplayManager::updateReminderPage(uint32_t elapsedMs) {
  const uint8_t page = reminderRows > 2 ? (elapsedMs / 2500) % 2 : 0;
  if (page == reminderPage) return;
  reminderPage = page;
  u8g2.clearBuffer();
  textLine(reminderRows <= 2 ? "REMINDER" : (page ? "REMINDER 2/2" : "REMINDER 1/2"),
           6, true, u8g2_font_4x6_tf);
  const uint8_t row = 2 * page;
  const bool twoLines = row + 1 < reminderRows;
  textLine(reminderLines[row], twoLines ? 19 : 27, true, u8g2_font_9x15B_tf);
  if (twoLines) textLine(reminderLines[row + 1], 35, true, u8g2_font_9x15B_tf);
  u8g2.sendBuffer();
}

void DisplayManager::showReminderSync(uint32_t pin) {
  char code[7];
  snprintf(code, sizeof(code), "%06lu", static_cast<unsigned long>(pin));
  u8g2.clearBuffer();
  textLine("REMINDER SYNC", 7, true, u8g2_font_4x6_tf);
  textLine(code, 26, true, u8g2_font_10x20_tr);
  textLine("Tap to cancel", 33, true, u8g2_font_4x6_tf);
  textLine("Hold 5s to clear", 39, true, u8g2_font_4x6_tf);
  u8g2.sendBuffer();
}

void DisplayManager::showAbout(int brightness, int syncs, const String& city, int offset) {
  // Two automatic pages retain the newer information on the smaller screen.
  u8g2.clearBuffer();
  char line[40];
  if ((millis() / 4000) % 2 == 0) {
    const float voltage = utils.readBatteryVoltage();
    snprintf(line, sizeof(line), "Bat:%d%% %.2fV", utils.getBatteryDisplayPercent(voltage), voltage);
    textLine(line, 8);
    textLine(String("FW ") + FIRMWARE_VERSION, 17, true, u8g2_font_4x6_tf);
    snprintf(line, sizeof(line), "Brightness:%d", brightness); textLine(line, 27);
    snprintf(line, sizeof(line), "Syncs:%d", syncs); textLine(line, 39);
  } else {
    textLine("City:", 8); textLine(city, 18);
    snprintf(line, sizeof(line), "UTC%c%d:%02d", offset < 0 ? '-' : '+', abs(offset) / 60, abs(offset) % 60);
    textLine(line, 29); textLine("BOOT=back", 39);
  }
  u8g2.sendBuffer();
}
void DisplayManager::showWeatherInfo(bool available, const String& city, float temperature, float humidity,
    uint8_t riseH, uint8_t riseM, uint8_t setH, uint8_t setM, int year, uint8_t month,
    uint8_t day, uint8_t hour, uint8_t minute) {
  if (!available) { showMessage("NO INFO"); return; }
  u8g2.clearBuffer();
  char line[40];
  if ((millis() / 4000) % 2 == 0) {
    textLine(city, 8);
    if (temperatureFahrenheit) temperature = temperature * 1.8f + 32;
    snprintf(line, sizeof(line), "%ld\xB0%c H:%.0f%%", lroundf(temperature), temperatureFahrenheit ? 'F' : 'C', humidity);
    textLine(line, 17);
    if (timeFormat12Hour) {
      snprintf(line, sizeof(line), "R:%u:%02u%s", (riseH + 11) % 12 + 1, riseM, riseH < 12 ? "AM" : "PM");
      textLine(line, 27);
      snprintf(line, sizeof(line), "S:%u:%02u%s", (setH + 11) % 12 + 1, setM, setH < 12 ? "AM" : "PM");
      textLine(line, 39);
    } else {
      snprintf(line, sizeof(line), "Rise:%02u:%02u", riseH, riseM); textLine(line, 27);
      snprintf(line, sizeof(line), "Set:%02u:%02u", setH, setM); textLine(line, 39);
    }
  } else {
    textLine("Updated:", 8);
    snprintf(line, sizeof(line), "%04d-%u-%u", year, month, day); textLine(line, 18);
    snprintf(line, sizeof(line), "%02u:%02u", hour, minute); textLine(line, 29);
    textLine("BOOT=back", 39);
  }
  u8g2.sendBuffer();
}
void DisplayManager::showCalendar(bool available, int year, uint8_t month, uint8_t currentDay) {
  if (!available || month < 1 || month > 12 || currentDay < 1 ||
      currentDay > utils.daysInMonth(year, month)) { showMessage("NO DATE"); return; }
  u8g2.clearBuffer();
  const char* months[] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN",
                          "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
  const char* weekdays[] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
  char line[20];
  snprintf(line, sizeof(line), "%s %04d", months[month - 1], year);
  textLine(line, 8, true, u8g2_font_6x10_tf);
  const int offsets[] = {0,3,2,5,0,3,5,1,4,6,2,4};
  const int y = year - (month < 3);
  const int weekday = (y + y / 4 - y / 100 + y / 400 + offsets[month - 1] + currentDay) % 7;
  snprintf(line, sizeof(line), "%s %u", weekdays[weekday], currentDay);
  textLine(line, 29, true, u8g2_font_10x20_tr);
  const int previousMonth = month == 1 ? 12 : month - 1;
  const int previousYear = year - (month == 1);
  const int previousDay = currentDay == 1 ? utils.daysInMonth(previousYear, previousMonth) : currentDay - 1;
  const int nextDay = currentDay == utils.daysInMonth(year, month) ? 1 : currentDay + 1;
  snprintf(line, sizeof(line), "%s %d < > %s %d", weekdays[(weekday + 6) % 7], previousDay,
           weekdays[(weekday + 1) % 7], nextDay);
  textLine(line, 39, true, u8g2_font_4x6_tf);
  u8g2.sendBuffer();
}
void DisplayManager::off() { u8g2.clearBuffer(); u8g2.sendBuffer(); u8g2.setPowerSave(1); delay(2); }
void DisplayManager::on() { u8g2.setPowerSave(0); }
