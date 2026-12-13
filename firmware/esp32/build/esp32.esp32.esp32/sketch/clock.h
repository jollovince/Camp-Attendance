#line 1 "C:\\Users\\DELL\\OneDrive\\Desktop\\Camp_Attendace\\firmware\\esp32\\clock.h"
#pragma once
// Time comes from the internet (NTP) only. The DS1302 RTC was removed on 2026-12-05 at the
// user's request. Without internet after a reboot the clock stays unset; scans are still
// saved, and the server then uses its own reception time for them.
#include <esp_sntp.h>
#include <time.h>

namespace Clock {
constexpr time_t VALID_AFTER = 1700000000; // 2023-11-14; anything earlier is "not set"
volatile bool ntpSynced = false;

inline bool timeValid() { return time(nullptr) >= VALID_AFTER; }

// HTTPS must wait for the first NTP sync: a DNS lookup started while SNTP is still resolving
// its server trips an lwIP core-lock assert in ESP32 core 3.3.
inline bool networkTimeReady() { return ntpSynced && timeValid(); }

inline void onNtpSync(struct timeval *) { ntpSynced = true; }

inline void begin() {
  setenv("TZ", "PHT-8", 1); // Asia/Manila, no daylight saving
  tzset();
  sntp_set_time_sync_notification_cb(onNtpSync);
}

inline void poll() {}
} // namespace Clock
