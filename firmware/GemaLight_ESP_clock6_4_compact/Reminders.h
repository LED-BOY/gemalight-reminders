#pragma once

#include <stdint.h>

namespace Reminders {
constexpr uint8_t CAPACITY = 16;
constexpr uint8_t MESSAGE_LENGTH = 32;

void load();
uint8_t count();
bool clear();
uint32_t limitSleep(uint32_t seconds, uint32_t now);
bool takeDue(uint32_t now, char (&message)[MESSAGE_LENGTH + 1]);

bool startSync(uint32_t& pin, int32_t displayOffsetSeconds);
uint8_t notificationSeconds();
bool buzzerEnabled();
bool syncing();
enum class SyncUpdate : uint8_t { Waiting, Saved, Finished };
SyncUpdate updateSync(uint32_t clockTime);
void stopSync();
bool forgetPairedPhones();
}
