# GemaLight ESP Clock 6.5.0 Compact

GemaLight targets the **ESP32-C3 SuperMini with a built-in 0.42-inch OLED
and ceramic antenna**. The firmware uses a 72 × 40 visible OLED area, the BOOT
button, an LED, and an external passive buzzer. Version 6.4 adds up to 16 dated
reminders with messages of up to 32 printable ASCII characters. The sync icon
on the main clock shows how many pending reminders are saved. The icon and
number disappear when the list is empty.

<img src="assets/esp32-c3-supermini-oled-board.jpg" alt="ESP32-C3 SuperMini with built-in 0.42-inch OLED, front view" width="240">

*Board-only reference image adapted from the supplied product photo.*

**[Open the GemaLight Reminders web app](https://led-boy.github.io/gemalight-reminders/)**

## Install the firmware

1. Select **Code → Download ZIP** on GitHub and extract it.
2. In Arduino IDE 2, install **esp32 by Espressif Systems** (build verified with
   3.3.12) and the **U8g2** library (build verified with 2.36.19).
3. Open [GemaLight_ESP_clock6_5_0_compact.ino](firmware/GemaLight_ESP_clock6_5_0_compact/GemaLight_ESP_clock6_5_0_compact.ino).
   Keep the sketch and its accompanying files together. For USB-only use
   without the GPIO 3 battery divider, set `BATTERY_MONITOR_ENABLED` to
   `false` in [pins.h](firmware/GemaLight_ESP_clock6_5_0_compact/pins.h)
   before compiling. This avoids the startup low-battery check on an
   unconnected ADC input.
4. Select **ESP32C3 Dev Module**, choose the clock's USB port, and set **Tools →
   Partition Scheme → RainMaker 4MB**. This layout includes two OTA app slots.
5. Use USB if switching to the RainMaker partition layout. Once that layout
   is installed, the clock's Wi-Fi setup portal can be used for subsequent
   OTA updates. Set the time manually or sync over Bluetooth or Wi-Fi.

## Clock date language

The main clock shows the date as `TUE 8 DEC` in English by default.
In the Wi-Fi setup portal, open **Misc Options → Clock date language**,
choose **English** or **Español** (`MAR 8 DIC`), and press **Save**.
This setting applies to the main clock's date line.

## Sync reminders

Save and sync up to 25 reminders. Older clocks receive the next 16. Sync again as reminders expire to send the rest. Multiboard 6.5.1 advertises 25 slots. Compact 6.5.0 supports 16. Entries labeled **Browser only** will not alert on the clock until transferred. A time-only sync leaves the clock’s reminder list unchanged.

1. Open the web app in **Chrome on Android** or **Chrome or Edge on a
   compatible computer**. Sync requires a nearby Bluetooth-capable computer or
   phone. Safari and Firefox can display the editor and require a compatible
   browser for clock sync. See [Web Bluetooth compatibility](https://developer.mozilla.org/en-US/docs/Web/API/Navigator/bluetooth#browser_compatibility).
2. Add reminders using the date and time shown on the GemaLight clock.
3. On the clock, use **BOOT** to wake the screen, then press again to open the
   menu. Press to advance to **REMINDER SYNC** and wait about three seconds
   to select it. The OLED displays a six-digit code.
4. In the web app, tap **Sync time and reminders** and choose **GemaLight**. Enter
   the OLED code if your phone asks to pair. With firmware 6.4.1, the clock
   and phone reuse that pairing on later syncs. If pairing fails after a
   reset, forget GemaLight in the phone's Bluetooth settings and pair again.
5. Wait for **Sync OK** on the clock and the saved count in the app. Bluetooth
   shuts off within a few seconds after syncing. Tap **BOOT** to cancel or
   wait for the two-minute timeout.

With firmware 6.5.0, **Sync time and reminders** sets the displayed date and time
from your phone or computer. **Sync time only** leaves all saved reminders intact.
Your Wi-Fi and time zone settings are preserved. If NTP is enabled, its next
update uses the clock's configured time zone. On 6.4.x, the combined button
sends reminders only. Update the firmware for time sync, About and settings.

Each list sync replaces the clock's pending reminders and skips entries
at or before its current time. Drafts stay in the browser and reminders are
transferred directly to the clock over Bluetooth.

If About or settings are missing after a firmware update, refresh the web app.
If the problem continues, forget GemaLight in the phone or computer's Bluetooth
settings. Reopen **REMINDER SYNC** and pair with the new code on the clock.
This does not require a factory reset.

## Options and About

**Options** saves English or Spanish in this browser independently of the
clock's date language. Open **REMINDER SYNC** on the clock to read or save
reminder settings. Choose **LED only** for a silent reminder or **LED and
buzzer** (default), and 30, 60 or 120 seconds. The OLED always shows the
message. Timer and alarm sounds and durations stay unchanged.

**About → Read from GemaLight** shows the firmware version, displayed time
and battery percentage using the clock's own battery scale. Without the
battery monitor, the app reports that no reading is available.

Reminder messages use larger bold letters. Longer messages alternate between
two pages every 2.5 seconds. Timer and alarm alerts show the time in larger
digits with AM or PM in the heading when enabled.

## Completed notifications and history

When a reminder's scheduled time is reached, the web app removes it from the
upcoming list and from future Bluetooth syncs. The latest past notification
stays highlighted as **Last notification**. Use **History** to see the last
10 past notifications, newest first. History and the latest notification are
saved in this browser and are never sent back to the clock.

The app checks while open and when reopened or brought back into focus.
It uses this device's date and time, so keep them aligned with the clock.
This tracks the scheduled time, rather than confirmation that an alert was
dismissed on the clock. Existing saved drafts are migrated automatically.

Use the trash button in **History** to delete past notifications in this browser only.

## Clear reminders

- **On the clock:** Open **REMINDER SYNC** and hold **BOOT** for five seconds.
  The display shows **All reminders cleared**.
- **In the app:** Open **REMINDER SYNC** on the clock, choose **Clear all reminders**
  in the app, and confirm. The app clears its upcoming list after the clock
  confirms. Notification history and the highlighted last notification remain.

The clock stores reminders in flash and can wake from sleep to ring and show
the message when they are due. Press **BOOT** to dismiss; otherwise, the alert
stops after the selected duration (30 seconds by default). Reminders due together are shown one at a time. After
full power loss, restore the clock's date and time so it can evaluate the
saved schedule. Factory restore and the OTA settings reset erase reminders.
Factory restore also clears remembered Bluetooth pairings.

## Wiring

| Function | Connection |
| --- | --- |
| OLED SDA / SCL | GPIO 5 / GPIO 6 |
| OLED I²C address | 0x3C |
| BOOT | GPIO 9, active-low |
| LED | GPIO 8, active-low |
| External passive buzzer | GPIO 7 |
| Optional battery sensing | GPIO 3, with `BAT+ → 100 kΩ → GPIO 3 → 100 kΩ → GND` |

The table lists the firmware's pin assignments. Check the pinout of your
board revision before wiring the buzzer or battery divider.

## Repository layout

- [Firmware](firmware/GemaLight_ESP_clock6_5_0_compact) is the complete Arduino sketch.
- [Web app](docs) is the static GitHub Pages site. It needs no server or cloud account to store reminders.

The firmware was compiled for ESP32-C3. The web editor and a simulated
16-reminder transfer were checked. Pairing and alarms on physical hardware
remain to be verified.

The reminder lifecycle tests use Node's built-in test runner: run `npm test`
with Node.js 20 or later. They cover expiration, the 10-item history limit,
draft migration, persistence, local wall-time comparison, and ensuring that
past notifications are excluded from Bluetooth packets.
