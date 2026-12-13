#include <WiFi.h>
#include <NetworkClientSecure.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <esp_system.h>
#include <time.h>
#include "secrets.h"
#include "uart_protocol.h"
#include "sd_backup.h"
#include "wifi_setup.h"
#include "clock.h"
#include "display.h"
#include "recent_scans.h"

// Send the RTC/NTP capture time to the server (accepted by ingest-attendance since the
// 2026-11-21 attendance rules). Set to 0 only if talking to an older server.
#ifndef SEND_CAPTURED_AT
#define SEND_CAPTURED_AT 1
#endif

HardwareSerial MegaSerial(2);
Preferences storage;
constexpr uint8_t QUEUE_CAPACITY = 20;

// Version 1 layout (firmware before the RTC): kept only to migrate saved scans.
struct PendingEventV1 { char eventId[49]; char uid[30]; uint16_t fingerprintId; };
struct DurableQueueV1 { uint32_t version; uint8_t count; PendingEventV1 events[QUEUE_CAPACITY]; };

struct PendingEvent {
  char eventId[49];
  char uid[30];
  uint16_t fingerprintId;
  uint32_t capturedAt; // UTC seconds; 0 = clock was not set at capture
};
struct DurableQueue {
  uint32_t version;
  uint8_t count;
  PendingEvent events[QUEUE_CAPACITY];
};
DurableQueue pending{};
bool storageReady = false;
char inputLine[192];
size_t inputSize = 0;
bool discardLine = false;
unsigned long nextUpload = 0;
uint32_t retryDelay = 2000;
#include "enrollment_bridge.h"

bool persistQueue(const DurableQueue &next);

// USB command FACTORY_RESET_CONFIRM: fresh start for this terminal. Clears queued scans,
// the per-card memory, enrollment state and the SD files. Keeps the Wi-Fi settings.
void factoryReset() {
  DurableQueue empty{};
  empty.version = 2;
  const bool queueCleared = persistQueue(empty);
  RecentScans::clear();
  EnrollmentState none{};
  none.version = 1;
  saveEnrollment(none);
  megaEnrollmentConfirmed = false; firstEnrollmentCommand = 0; lastEnrollmentCommand = 0;
#if CAMP_SD_BACKUP_ENABLED
  if (sdAvailable()) {
    for (const char *path : {"/attendance.csv", "/pending_overflow.csv", "/pending_overflow.tmp", "/camp_sd_test.txt"})
      if (SD.exists(path)) Serial.printf("SD: removed %s: %s\n", path, SD.remove(path) ? "yes" : "FAILED");
    AttendanceBackup::overflowCount = 0;
  } else Serial.println("SD not available: card files were NOT cleared.");
#endif
  Serial.printf("FACTORY RESET DONE (queue %s). Wi-Fi settings kept.\n", queueCleared ? "cleared" : "NOT cleared");
  Ui::showStatus("Reset complete", "All saved scans cleared", Ui::NEUTRAL, 3000);
}

void readConsole() {
  static char command[240];
  static size_t length = 0;
  auto hexValue = [](char c) -> int {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
  };
  auto decodeHex = [&](const char *src, char *dst, size_t maxBytes) -> int {
    const size_t n = strlen(src);
    if ((n & 1) || n / 2 > maxBytes) return -1;
    for (size_t i = 0; i < n / 2; ++i) {
      const int hi = hexValue(src[i * 2]), lo = hexValue(src[i * 2 + 1]);
      if (hi < 0 || lo < 0) return -1;
      dst[i] = (char)((hi << 4) | lo);
    }
    dst[n / 2] = '\0';
    return (int)(n / 2);
  };
  while (Serial.available()) {
    const char ch = (char)Serial.read();
    if (ch == '\r') continue;
    if (ch == '\n') {
      command[length] = '\0';
      if (strcmp(command, "SD_STATUS") == 0) printSdBackupStatus();
      else if (strcmp(command, "FACTORY_RESET_CONFIRM") == 0) factoryReset();
      else if (strncmp(command, "WIFI_CONFIG:", 12) == 0) {
        char *ssidHex = command + 12;
        char *separator = strchr(ssidHex, ':');
        if (separator) {
          *separator++ = '\0';
          char ssid[33]{}, password[64]{};
          const int ssidLength = decodeHex(ssidHex, ssid, 32);
          const int passwordLength = decodeHex(separator, password, 63);
          if (ssidLength > 0 && (passwordLength == 0 || passwordLength >= 8)) {
            stationSsid = ssid;
            stationPassword = password;
            wifiCredentialsNeedSave = true;
            credentialsPending = true;
            if (setupActive) {
              wifiSetupServer.stop(); wifiSetupDns.stop(); WiFi.softAPdisconnect(true);
              setupActive = false;
            }
            WiFi.disconnect();
            WiFi.mode(WIFI_STA);
            WiFi.begin(stationSsid.c_str(), stationPassword.c_str());
            wifiAttemptStarted = millis();
            wifiRetryAt = wifiAttemptStarted + WIFI_ATTEMPT_MS;
            wifiSaveRetryAt = 0;
            Serial.println("WIFI_CONFIG_RECEIVED; connecting.");
          } else Serial.println("WIFI_CONFIG_REJECTED; check SSID/password length.");
        } else Serial.println("WIFI_CONFIG_REJECTED; malformed command.");
      }
      length = 0;
    } else if (length < sizeof(command) - 1) command[length++] = ch;
    else length = 0;
  }
}

bool persistQueue(const DurableQueue &next) {
  if (!storageReady || storage.putBytes("queue-v2", &next, sizeof(next)) != sizeof(next)) {
    Serial.println("ERROR: Could not persist queue. Event has NOT been acknowledged.");
    return false;
  }
  pending = next;
  return true;
}

uint32_t waitingCount() { return pending.count + sdOverflowCount(); }

bool inFlashQueue(const char *eventId) {
  for (uint8_t i = 0; i < pending.count; i++) if (strcmp(pending.events[i].eventId, eventId) == 0) return true;
  return false;
}

void acceptLine(const char *line) {
  if (strncmp(line, "LCD,", 4) == 0) { Ui::megaText(line); return; }
  if (handleEnrollmentLine(line)) return;
  HardwareScan scan{};
  if (!parseHardwareScan(line, scan)) {
    Serial.println("UART rejected: malformed verification message.");
    return;
  }
  PendingEvent event{};
  snprintf(event.eventId, sizeof(event.eventId), "%08lx%08lx%08lx%08lx",
    (unsigned long)esp_random(), (unsigned long)esp_random(),
    (unsigned long)esp_random(), (unsigned long)esp_random());
  strlcpy(event.uid, scan.uid, sizeof(event.uid));
  event.fingerprintId = scan.fingerprintId;
  event.capturedAt = Clock::timeValid() ? (uint32_t)time(nullptr) : 0;

  uint32_t previousScan = 0;
  const RecentScans::Result kind = RecentScans::classify(event.uid, event.capturedAt, previousScan);
  if (kind == RecentScans::DUPLICATE) {
    Serial.printf("Scan NOT recorded: card %s was already scanned within 5 minutes.\n", event.uid);
    MegaSerial.println("DUPLICATE");
    Ui::alreadyRecorded((time_t)previousScan);
    return;
  }

  // Keep upload order: once scans spill to the SD card, new scans follow them there.
  bool stored = false;
  if (pending.count < QUEUE_CAPACITY && sdOverflowCount() == 0) {
    DurableQueue next = pending;
    next.events[next.count++] = event;
    stored = persistQueue(next);
  }
#if CAMP_SD_BACKUP_ENABLED
  if (!stored) stored = AttendanceBackup::overflowPush(event.eventId, event.uid, event.fingerprintId, event.capturedAt);
  if (!stored && pending.count < QUEUE_CAPACITY) { // SD failed but flash has room
    DurableQueue next = pending;
    next.events[next.count++] = event;
    stored = persistQueue(next);
  }
#endif
  if (!stored) {
    Serial.println("ERROR: Storage full. Scan NOT saved. Stop scanning until upload recovers.");
    MegaSerial.println("QUEUE_FULL");
    Ui::showStatus("Not saved", "Storage full - call admin", Ui::BAD, 4000);
    return;
  }
#if CAMP_SD_BACKUP_ENABLED
  Ui::setSdProblem(!writeSdBackup(event.eventId, event.uid, event.fingerprintId, "captured", event.capturedAt));
#endif
  Serial.printf("UART verified event saved. Waiting for upload: %lu.\n", (unsigned long)waitingCount());
  MegaSerial.print("QUEUED,"); MegaSerial.println(event.eventId);
  RecentScans::remember(event.uid, event.capturedAt, kind);
  Ui::attendanceSaved((time_t)event.capturedAt, WiFi.status() != WL_CONNECTED,
                      kind == RecentScans::TIME_IN ? 0 : kind == RecentScans::TIME_OUT ? 1 : 2);
}

void readMega() {
  while (MegaSerial.available()) {
    const char ch = (char)MegaSerial.read();
    if (ch == '\r') continue;
    if (ch == '\n') {
      if (!discardLine && inputSize) { inputLine[inputSize] = '\0'; acceptLine(inputLine); }
      inputSize = 0;
      discardLine = false;
    } else if (!discardLine) {
      if (inputSize < sizeof(inputLine) - 1) inputLine[inputSize++] = ch;
      else { discardLine = true; Serial.println("UART rejected: line too long."); }
    }
  }
}

// Moves the oldest SD-overflow scan into the flash queue whenever a slot frees up.
void refillFromOverflow() {
#if CAMP_SD_BACKUP_ENABLED
  static unsigned long nextTry = 0;
  if (pending.count >= QUEUE_CAPACITY || !sdOverflowCount() || (long)(millis() - nextTry) < 0) return;
  nextTry = millis() + 200;
  PendingEvent event{};
  if (!AttendanceBackup::overflowPeek(event.eventId, sizeof(event.eventId), event.uid, sizeof(event.uid),
                                      event.fingerprintId, event.capturedAt) ||
      strlen(event.eventId) != 32 || !event.fingerprintId) {
    nextTry = millis() + 10000;
    return;
  }
  if (!inFlashQueue(event.eventId)) {
    DurableQueue next = pending;
    next.events[next.count++] = event;
    if (!persistQueue(next)) { nextTry = millis() + 10000; return; }
  }
  // If this fails the scan stays in both places; the same event ID uploads only once.
  if (!AttendanceBackup::overflowPop()) nextTry = millis() + 10000;
#endif
}

void uploadOldest() {
  if (!pending.count || WiFi.status() != WL_CONNECTED || !Clock::networkTimeReady()) return;
  if (strlen(INGEST_URL) == 0 || strlen(DEVICE_TOKEN) < 32) return;
  if (!String(INGEST_URL).startsWith("https://")) {
    Serial.println("ERROR: Ingestion URL must use verified HTTPS.");
    nextUpload = millis() + 60000;
    return;
  }
  const PendingEvent event = pending.events[0];
  String body = "{\"version\":1,\"deviceId\":\"" + String(DEVICE_ID) +
    "\",\"eventId\":\"" + event.eventId + "\",\"rfidUid\":\"" + event.uid +
    "\",\"fingerprintTemplateId\":" + String(event.fingerprintId);
#if SEND_CAPTURED_AT
  if (event.capturedAt) body += ",\"capturedAt\":" + String(event.capturedAt);
#endif
  body += "}";
  NetworkClientSecure tls;
  tls.useBuiltinCACertBundle();
  tls.setHandshakeTimeout(8);
  HTTPClient http;
  http.setConnectTimeout(5000);
  http.setTimeout(5000);
  http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
  if (!http.begin(tls, INGEST_URL)) { nextUpload = millis() + retryDelay; return; }
  http.addHeader("Content-Type", "application/json");
  http.addHeader("Authorization", String("Bearer ") + DEVICE_TOKEN);
  const int status = http.POST(body);
  const String receipt = status > 0 ? http.getString() : "";
  http.end();
  // A card/finger the server does not know will never be accepted. Park it in the SD
  // journal for the admin, then let the scans behind it upload. Without a working SD
  // card it stays at the head of the queue so nothing is lost.
  const bool mappingRejected = status == 403 && receipt.indexOf("mapping") >= 0;
  if (mappingRejected) {
    Serial.printf("SERVER REJECTED card %s / finger %u: not registered online.\n", event.uid, event.fingerprintId);
#if CAMP_SD_BACKUP_ENABLED
    if (writeSdBackup(event.eventId, event.uid, event.fingerprintId, "rejected_mapping", event.capturedAt)) {
      DurableQueue next = pending;
      for (uint8_t i = 1; i < next.count; i++) next.events[i - 1] = next.events[i];
      memset(&next.events[--next.count], 0, sizeof(PendingEvent));
      if (persistQueue(next)) Serial.println("Rejected scan saved to SD (/attendance.csv, rejected_mapping) and removed from the upload queue.");
      retryDelay = 2000;
      nextUpload = millis() + retryDelay;
      return;
    }
    Serial.println("SD unavailable: rejected scan kept in the queue so it is not lost.");
#endif
  }
  if ((status == 200 || status == 201) && receipt.indexOf(String(event.eventId)) >= 0) {
    DurableQueue next = pending;
    for (uint8_t i = 1; i < next.count; i++) next.events[i - 1] = next.events[i];
    memset(&next.events[--next.count], 0, sizeof(PendingEvent));
    if (persistQueue(next)) {
      Serial.printf("SERVER CONFIRMED: event stored (HTTP %d). Waiting: %lu\n", status, (unsigned long)waitingCount());
      MegaSerial.println("SERVER_CONFIRMED");
#if CAMP_SD_BACKUP_ENABLED
      writeSdBackup(event.eventId, event.uid, event.fingerprintId, "server_confirmed", event.capturedAt); // best-effort log
#endif
    }
    retryDelay = 2000;
  } else {
    Serial.printf("Upload not confirmed (HTTP %d). Event retained with same ID.\n", status);
    if (status >= 400 && status < 500 && status != 408 && status != 429) {
      Serial.println("Configuration/mapping error: fix server or device config; queue retained.");
      retryDelay = 60000;
    } else retryDelay = min(retryDelay * 2, (uint32_t)60000);
  }
  nextUpload = millis() + retryDelay;
}

void loadQueue() {
  pending.version = 2;
  if (!storageReady) return;
  if (storage.isKey("queue-v2")) {
    DurableQueue saved{};
    const size_t bytes = storage.getBytes("queue-v2", &saved, sizeof(saved));
    if (bytes == sizeof(saved) && saved.version == 2 && saved.count <= QUEUE_CAPACITY) pending = saved;
    else { storageReady = false; Serial.println("ERROR: Queue corrupt; storage preserved for recovery."); }
    return;
  }
  if (storage.isKey("queue-v1")) {
    DurableQueueV1 old{};
    const size_t bytes = storage.getBytes("queue-v1", &old, sizeof(old));
    if (bytes != sizeof(old) || old.version != 1 || old.count > QUEUE_CAPACITY) {
      storageReady = false; Serial.println("ERROR: Old queue corrupt; storage preserved for recovery."); return;
    }
    DurableQueue migrated{};
    migrated.version = 2;
    migrated.count = old.count;
    for (uint8_t i = 0; i < old.count; i++) {
      strlcpy(migrated.events[i].eventId, old.events[i].eventId, sizeof(migrated.events[i].eventId));
      strlcpy(migrated.events[i].uid, old.events[i].uid, sizeof(migrated.events[i].uid));
      migrated.events[i].fingerprintId = old.events[i].fingerprintId;
      migrated.events[i].capturedAt = 0; // capture time was not recorded by the old firmware
    }
    if (persistQueue(migrated)) { storage.remove("queue-v1"); Serial.printf("Migrated %u saved scans to queue v2.\n", migrated.count); }
  }
}

void setup() {
  Serial.begin(115200);
  MegaSerial.setRxBufferSize(8192);
  MegaSerial.begin(9600, SERIAL_8N1, 16, 17);
  Ui::begin();
  Clock::begin();
  storageReady = storage.begin("camp-attend", false);
  loadQueue();
  RecentScans::begin();
  Serial.println("ESP32 ATTENDANCE BRIDGE READY - UART RX16/TX17 at 9600, TFT, SD");
  Serial.printf("Restored pending events: %u\n", pending.count);
  if (!strlen(INGEST_URL)) Serial.println("CLOUD NOT CONFIGURED: UART events will be saved locally only.");
  beginSdBackup();
  beginEnrollmentBridge();
  beginWifiConnection();
  configTzTime("PHT-8", "time.google.com", "pool.ntp.org");
  Ui::requestIdle();
}

void loop() {
  readMega();
  readConsole();
  pollWifiConnection();
  Clock::poll();
  refillFromOverflow();
  if ((long)(millis() - nextUpload) >= 0) uploadOldest();
  pollEnrollment();
#if CAMP_SD_BACKUP_ENABLED
  static unsigned long nextSdCheck = 0;
  if ((long)(millis() - nextSdCheck) >= 0) { nextSdCheck = millis() + 10000; Ui::setSdProblem(!sdAvailable()); }
#endif
  Ui::setNetwork(WiFi.status() == WL_CONNECTED, setupActive);
  Ui::setPending(waitingCount());
  Ui::poll();
  delay(5);
}
