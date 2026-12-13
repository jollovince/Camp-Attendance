#pragma once
// Time comes from the internet (NTP) only. The DS1302 RTC was removed on 2026-12-05 at the
// user's request. Without internet after a reboot the clock stays unset; scans are still
// saved, and the server then uses its own reception time for them.
#include <esp_sntp.h>
#include <time.h>

namespace Clock {
constexpr time_t VALID_AFTER = 1700000000; // 2023-11-14; anything earlier is "not set"

inline bool timeValid() { return time(nullptr) >= VALID_AFTER; }

// A valid epoch is the readiness signal. On a fresh boot the clock starts near 1970, so this
// remains false until SNTP has actually set wall time; no separate callback flag can get stuck.
inline bool networkTimeReady() { return timeValid(); }

inline void begin() {
  setenv("TZ", "PHT-8", 1); // Asia/Manila, no daylight saving
  tzset();
}

inline void poll() {}
} // namespace Clock
