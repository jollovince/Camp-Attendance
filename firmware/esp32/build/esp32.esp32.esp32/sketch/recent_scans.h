#line 1 "C:\\Users\\DELL\\OneDrive\\Desktop\\Camp_Attendace\\firmware\\esp32\\recent_scans.h"
#pragma once
// Per-card memory on this terminal, used for the on-screen result right after a scan:
//  * a scan within 5 minutes of the same card's previous scan is not recorded
//  * the first scan of a Manila calendar day shows "Time in", later ones "Time out"
// The server applies the same rules across all terminals and is the official record.
#include <Preferences.h>
#include <time.h>

namespace RecentScans {
constexpr uint8_t CAPACITY = 64;
constexpr uint32_t DUPLICATE_SECONDS = 5 * 60;

struct Entry { char uid[30]; uint32_t lastScan; uint32_t firstScanDay; }; // day = YYYYMMDD (Manila)
struct Store { uint32_t version; uint8_t count; Entry entries[CAPACITY]; };
Store store{};
Preferences prefs;
bool ready = false;

enum Result : uint8_t { TIME_IN, TIME_OUT, DUPLICATE, UNKNOWN_TIME };

inline uint32_t manilaDay(time_t value) {
  struct tm t;
  localtime_r(&value, &t);
  return (uint32_t)(t.tm_year + 1900) * 10000 + (t.tm_mon + 1) * 100 + t.tm_mday;
}

inline void begin() {
  ready = prefs.begin("camp-recent", false);
  if (ready && prefs.isKey("recent-v1")) {
    Store saved{};
    if (prefs.getBytes("recent-v1", &saved, sizeof(saved)) == sizeof(saved) && saved.version == 1 && saved.count <= CAPACITY) store = saved;
  }
  store.version = 1;
}

inline void save() { if (ready) prefs.putBytes("recent-v1", &store, sizeof(store)); }

// Decides what this scan is. previousScan receives the earlier scan time for DUPLICATE.
inline Result classify(const char *uid, uint32_t now, uint32_t &previousScan) {
  previousScan = 0;
  if (now < 1700000000) return UNKNOWN_TIME;
  for (uint8_t i = 0; i < store.count; i++) {
    Entry &e = store.entries[i];
    if (strcmp(e.uid, uid)) continue;
    previousScan = e.lastScan;
    if (now >= e.lastScan && now - e.lastScan < DUPLICATE_SECONDS) return DUPLICATE;
    return e.firstScanDay == manilaDay(now) ? TIME_OUT : TIME_IN;
  }
  return TIME_IN;
}

// Remembers an accepted (recorded) scan.
inline void remember(const char *uid, uint32_t now, Result result) {
  if (now < 1700000000) return;
  int8_t slot = -1;
  for (uint8_t i = 0; i < store.count; i++) if (!strcmp(store.entries[i].uid, uid)) { slot = i; break; }
  if (slot < 0) {
    if (store.count < CAPACITY) slot = store.count++;
    else { // replace the card seen longest ago
      slot = 0;
      for (uint8_t i = 1; i < store.count; i++) if (store.entries[i].lastScan < store.entries[slot].lastScan) slot = i;
    }
    strlcpy(store.entries[slot].uid, uid, sizeof(store.entries[slot].uid));
  }
  store.entries[slot].lastScan = now;
  if (result == TIME_IN) store.entries[slot].firstScanDay = manilaDay(now);
  save();
}

inline void clear() {
  store = Store{};
  store.version = 1;
  if (ready) prefs.remove("recent-v1");
}
} // namespace RecentScans
