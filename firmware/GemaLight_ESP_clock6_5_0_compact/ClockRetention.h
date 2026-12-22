#ifndef CLOCK_RETENTION_H
#define CLOCK_RETENTION_H

#include <stdint.h>

namespace ClockRetention {
constexpr uint32_t MAGIC = 0x47434C4B;
constexpr int64_t MIN_EPOCH_US = 1577836800LL * 1000000LL; // 2020-01-01

struct Snapshot {
  int64_t epochUs;
  uint64_t rtcUs;
  uint32_t checksum;
  uint32_t magic;
};

constexpr uint32_t checksum(int64_t epochUs, uint64_t rtcUs) {
  return uint32_t(epochUs) ^ uint32_t(uint64_t(epochUs) >> 32) ^
         uint32_t(rtcUs) ^ uint32_t(rtcUs >> 32) ^ MAGIC;
}

constexpr Snapshot snapshot(int64_t epochUs, uint64_t rtcUs) {
  return {epochUs, rtcUs, checksum(epochUs, rtcUs), MAGIC};
}

// Return zero when the RTC lost power, the counter restarted, or the saved
// record is invalid. Never present a pre-power-loss timestamp as current time.
constexpr int64_t recover(const Snapshot& saved, uint64_t rtcNowUs, bool coldStart) {
  if (coldStart || saved.magic != MAGIC || saved.epochUs < MIN_EPOCH_US ||
      saved.checksum != checksum(saved.epochUs, saved.rtcUs) ||
      rtcNowUs < saved.rtcUs) return 0;
  const uint64_t elapsed = rtcNowUs - saved.rtcUs;
  if (elapsed > uint64_t(INT64_MAX - saved.epochUs)) return 0;
  return saved.epochUs + int64_t(elapsed);
}
}
#endif
