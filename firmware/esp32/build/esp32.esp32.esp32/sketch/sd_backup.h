#line 1 "C:\\Users\\DELL\\OneDrive\\Desktop\\Camp_Attendace\\firmware\\esp32\\sd_backup.h"
#pragma once
#include "sd_config.h"

// Two files on the card:
//  /attendance.csv          append-only journal of every scan (captured / server_confirmed rows)
//  /pending_overflow.csv    scans waiting for upload once the 20-slot flash queue is full
// The journal is best-effort and never blocks cloud upload. The overflow file is a real
// queue: a scan stored there is only acknowledged after it was written and read back.

#if CAMP_SD_BACKUP_ENABLED
#include <SPI.h>
#include <SD.h>

namespace AttendanceBackup {
SPIClass sdSpi(HSPI);
bool mounted = false;
unsigned long nextMountAttempt = 0;
uint32_t overflowCount = 0;
const char *const logPath = "/attendance.csv";
const char *const overflowPath = "/pending_overflow.csv";
const char *const overflowTemp = "/pending_overflow.tmp";
const char *const header = "event_id,device_id,rfid_uid,fingerprint_template_id,record_type,recorded_at_utc,captured_at_utc\r\n";

void isoTime(time_t value, char *out, size_t size) {
  if (value < 1700000000) { out[0] = '\0'; return; } // never invent a time
  struct tm utc{};
  gmtime_r(&value, &utc);
  strftime(out, size, "%Y-%m-%dT%H:%M:%SZ", &utc);
}

uint32_t countOverflowLines() {
  File file = SD.open(overflowPath, FILE_READ);
  if (!file) return 0;
  uint32_t lines = 0;
  while (file.available()) if (file.read() == '\n') lines++;
  file.close();
  return lines;
}

bool mount() {
  if (mounted) return true;
  if ((long)(millis() - nextMountAttempt) < 0) return false;
  nextMountAttempt = millis() + 10000;
  SD.end();
  sdSpi.begin(SD_BACKUP_SCK, SD_BACKUP_MISO, SD_BACKUP_MOSI, SD_BACKUP_CS);
  // Never format a card automatically.
  if (!SD.begin(SD_BACKUP_CS, sdSpi, 4000000, "/sd", 5, false) || SD.cardType() == CARD_NONE) {
    Serial.println("SD UNAVAILABLE: using the 20-event flash queue only. Retrying every 10 s.");
    return false;
  }
  // Recover an interrupted overflow rewrite: the original file wins if both exist.
  if (SD.exists(overflowTemp)) {
    if (SD.exists(overflowPath)) SD.remove(overflowTemp);
    else SD.rename(overflowTemp, overflowPath);
  }
  mounted = true;
  overflowCount = countOverflowLines();
  Serial.printf("SD mounted. Journal %s, overflow queue: %lu scans.\n", logPath, (unsigned long)overflowCount);
  return true;
}

bool fail(const char *what) {
  mounted = false;
  nextMountAttempt = millis() + 10000;
  Serial.printf("SD WRITE FAILED (%s): check card and free space.\n", what);
  return false;
}

// Appends text and verifies the bytes on the card before reporting success.
bool appendVerified(const char *path, const String &text, const char *fileHeader) {
  File file = SD.open(path, FILE_APPEND);
  if (!file) return fail(path);
  if (!file.size() && fileHeader) {
    // New file: write the header and reopen, so size() below includes it.
    const bool headerOk = file.print(fileHeader) == strlen(fileHeader);
    file.flush();
    file.close();
    if (!headerOk) return fail(path);
    file = SD.open(path, FILE_APPEND);
    if (!file) return fail(path);
  }
  const size_t start = file.size();
  bool ok = file.print(text) == text.length();
  file.flush();
  ok = ok && file.getWriteError() == 0;
  file.close();
  if (!ok) return fail(path);
  File verify = SD.open(path, FILE_READ);
  if (!verify || verify.size() != start + text.length() || !verify.seek(start)) { if (verify) verify.close(); return fail(path); }
  for (size_t i = 0; i < text.length(); i++) {
    if (verify.read() != (uint8_t)text[i]) { verify.close(); return fail(path); }
  }
  verify.close();
  return true;
}

bool journal(const char *eventId, const char *uid, uint16_t fingerprintId, const char *recordType, time_t capturedAt) {
  if (!mount()) return false;
  char recorded[25], captured[25];
  isoTime(time(nullptr), recorded, sizeof(recorded));
  isoTime(capturedAt, captured, sizeof(captured));
  const String line = String(eventId) + "," + DEVICE_ID + "," + uid + "," + String(fingerprintId) + "," +
                      recordType + "," + recorded + "," + captured + "\r\n";
  return appendVerified(logPath, line, header);
}

bool overflowPush(const char *eventId, const char *uid, uint16_t fingerprintId, uint32_t capturedAt) {
  if (!mount()) return false;
  const String line = String(eventId) + "," + uid + "," + String(fingerprintId) + "," + String(capturedAt) + "\n";
  if (!appendVerified(overflowPath, line, nullptr)) return false;
  overflowCount++;
  return true;
}

// Reads the oldest overflow scan without removing it.
bool overflowPeek(char *eventId, size_t eventSize, char *uid, size_t uidSize, uint16_t &fingerprintId, uint32_t &capturedAt) {
  if (!overflowCount || !mount()) return false;
  File file = SD.open(overflowPath, FILE_READ);
  if (!file) return fail("overflow read");
  const String line = file.readStringUntil('\n');
  file.close();
  const int a = line.indexOf(','), b = line.indexOf(',', a + 1), c = line.indexOf(',', b + 1);
  if (a <= 0 || b <= a || c <= b) { Serial.println("SD overflow: damaged first row; check /pending_overflow.csv."); return false; }
  strlcpy(eventId, line.substring(0, a).c_str(), eventSize);
  strlcpy(uid, line.substring(a + 1, b).c_str(), uidSize);
  fingerprintId = (uint16_t)line.substring(b + 1, c).toInt();
  capturedAt = (uint32_t)strtoul(line.substring(c + 1).c_str(), nullptr, 10);
  return true;
}

// Removes the oldest overflow scan (call only after it is safely in the flash queue).
bool overflowPop() {
  if (!overflowCount || !mount()) return false;
  File in = SD.open(overflowPath, FILE_READ);
  if (!in) return fail("overflow pop");
  in.readStringUntil('\n');
  File out = SD.open(overflowTemp, FILE_WRITE);
  if (!out) { in.close(); return fail("overflow temp"); }
  uint8_t buffer[256];
  while (in.available()) {
    const int n = in.read(buffer, sizeof(buffer));
    if (n <= 0 || out.write(buffer, n) != (size_t)n) { in.close(); out.close(); SD.remove(overflowTemp); return fail("overflow copy"); }
  }
  in.close();
  out.flush();
  out.close();
  if (!SD.remove(overflowPath) || !SD.rename(overflowTemp, overflowPath)) return fail("overflow swap");
  overflowCount--;
  return true;
}
} // namespace AttendanceBackup
#endif

inline void beginSdBackup() {
#if CAMP_SD_BACKUP_ENABLED
  AttendanceBackup::mount();
#else
  Serial.println("SD backup disabled. Using persistent ESP32 flash queue and cloud upload.");
#endif
}

inline bool sdAvailable() {
#if CAMP_SD_BACKUP_ENABLED
  return AttendanceBackup::mount();
#else
  return false;
#endif
}

inline uint32_t sdOverflowCount() {
#if CAMP_SD_BACKUP_ENABLED
  return AttendanceBackup::overflowCount;
#else
  return 0;
#endif
}

inline bool writeSdBackup(const char *eventId, const char *uid, uint16_t fingerprintId, const char *recordType, time_t capturedAt) {
#if CAMP_SD_BACKUP_ENABLED
  return AttendanceBackup::journal(eventId, uid, fingerprintId, recordType, capturedAt);
#else
  (void)eventId; (void)uid; (void)fingerprintId; (void)recordType; (void)capturedAt;
  return true;
#endif
}

// Read-only USB diagnostic: send SD_STATUS at 115200 baud.
inline void printSdBackupStatus() {
#if CAMP_SD_BACKUP_ENABLED
  if (!AttendanceBackup::mount()) return;
  Serial.printf("SD CARD CAPACITY: %llu MB\n", (unsigned long long)(SD.cardSize() / (1024ULL * 1024ULL)));
  Serial.printf("SD OVERFLOW QUEUE: %lu scans\n", (unsigned long)AttendanceBackup::overflowCount);
  File file = SD.open(AttendanceBackup::logPath, FILE_READ);
  if (!file) { Serial.println("SD CSV not created yet. Waiting for a real scan."); return; }
  const size_t size = file.size();
  Serial.printf("SD CSV SIZE: %u bytes\n", (unsigned int)size);
  if (size > 2048) {
    file.seek(size - 2048);
    while (file.available() && file.read() != '\n') {}
  }
  Serial.println("SD_CSV_BEGIN");
  while (file.available()) Serial.write(file.read());
  Serial.println("SD_CSV_END");
  file.close();
#else
  Serial.println("SD backup disabled in this firmware.");
#endif
}
