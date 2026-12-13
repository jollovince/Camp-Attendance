#line 1 "C:\\Users\\DELL\\OneDrive\\Desktop\\Camp_Attendace\\firmware\\esp32\\display.h"
#pragma once
// 4.0" 480x320 SPI TFT (ILI9488) on the ESP32's VSPI bus.
// Wiring: VCC V5, GND right-top GND, CS G5, RESET G22, DC G4, MOSI G23, SCK G18, LED 3V3.
// The Mega reports every scan step as "LCD,<line 1>|<line 2>" (its 16x2 LCD text);
// this file turns those into full-screen messages. The ESP32 adds its own
// "Attendance saved" screen, the clock, and the network/pending header.
#include <Arduino_GFX_Library.h>
#include <time.h>

namespace Ui {
constexpr int8_t TFT_CS = 5, TFT_DC = 4, TFT_RST = 22, TFT_SCK = 18, TFT_MOSI = 23, TFT_MISO = 19;
constexpr int32_t TFT_SPI_HZ = 8000000; // reliable over jumper wires
constexpr unsigned long STUCK_SCREEN_MS = 45000; // longer than the Mega's 30 s finger timeout

Arduino_DataBus *bus = new Arduino_HWSPI(TFT_DC, TFT_CS, TFT_SCK, TFT_MOSI, TFT_MISO, &SPI, true);
Arduino_GFX *gfx = new Arduino_ILI9488_18bit(bus, TFT_RST, 1 /* landscape */);

enum Tone : uint8_t { NEUTRAL, GOOD, BAD, WARN };
uint16_t PAPER, OLIVE, OLIVE_SOFT, INK, MUTED, WHITE, GREEN, RED, AMBER;
bool ready = false, idle = true, idleRequested = false, headerDirty = true;
bool netOnline = false, netSetup = false, sdProblem = false;
uint32_t pendingCount = 0;
int lastMinute = -1;
unsigned long holdUntil = 0, shownAt = 0, lastSavedAt = 0;

inline void centered(const char *s, int16_t y, uint8_t size, uint16_t fg, uint16_t bg) {
  int16_t x = (gfx->width() - (int16_t)strlen(s) * 6 * size) / 2;
  gfx->setTextSize(size);
  gfx->setTextColor(fg, bg);
  gfx->setCursor(x < 4 ? 4 : x, y);
  gfx->print(s);
}

inline void drawHeader() {
  gfx->fillRect(0, 0, gfx->width(), 52, OLIVE);
  gfx->setTextSize(2);
  gfx->setTextColor(WHITE, OLIVE);
  gfx->setCursor(16, 19);
  gfx->print("Camp of Coffee");
  char right[32];
  const char *net = netSetup ? "Wi-Fi setup" : netOnline ? "Online" : "Offline";
  if (pendingCount) snprintf(right, sizeof(right), "%s  %lu queued", net, (unsigned long)(pendingCount > 999 ? 999 : pendingCount));
  else snprintf(right, sizeof(right), "%s", net);
  const int16_t w = strlen(right) * 12;
  const int16_t x = gfx->width() - 16 - w;
  gfx->fillCircle(x - 12, 26, 5, netOnline ? GREEN : netSetup ? AMBER : RED);
  gfx->setTextSize(2);
  gfx->setCursor(x, 19);
  gfx->print(right);
  headerDirty = false;
}

inline void drawIdle() {
  gfx->fillRect(0, 52, gfx->width(), gfx->height() - 52, PAPER);
  const time_t now = time(nullptr);
  if (now >= 1700000000) {
    struct tm t;
    localtime_r(&now, &t);
    char hm[12], date[32];
    strftime(hm, sizeof(hm), "%I:%M %p", &t);
    if (hm[0] == '0') memmove(hm, hm + 1, strlen(hm));
    strftime(date, sizeof(date), "%A, %B %d", &t);
    centered(hm, 96, 9, INK, PAPER);
    centered(date, 186, 3, MUTED, PAPER);
    lastMinute = t.tm_min;
  } else {
    centered("--:--", 86, 10, MUTED, PAPER);
    centered("Clock not set yet", 186, 3, MUTED, PAPER);
    lastMinute = -2;
  }
  gfx->fillRoundRect(60, 230, 360, 56, 10, OLIVE_SOFT);
  centered("Tap your RFID card", 247, 3, OLIVE, OLIVE_SOFT);
  if (sdProblem) centered("SD card problem - check the card", 298, 2, RED, PAPER);
}

inline void begin() {
  if (!gfx->begin(TFT_SPI_HZ)) { Serial.println("TFT not responding; continuing without display."); return; }
  PAPER = gfx->color565(247, 248, 243); OLIVE = gfx->color565(89, 97, 53); OLIVE_SOFT = gfx->color565(237, 240, 227);
  INK = gfx->color565(48, 53, 31); MUTED = gfx->color565(98, 105, 81); WHITE = gfx->color565(255, 255, 255);
  GREEN = gfx->color565(46, 125, 50); RED = gfx->color565(198, 40, 40); AMBER = gfx->color565(176, 112, 0);
  ready = true;
  drawHeader();
  gfx->fillRect(0, 52, gfx->width(), gfx->height() - 52, PAPER);
  centered("Starting up...", 160, 3, MUTED, PAPER);
  idle = false;
  shownAt = millis();
}

// holdMs: minimum time on screen before the idle clock may replace it.
inline void showStatus(const char *title, const char *subtitle, Tone tone, uint32_t holdMs = 0) {
  if (!ready) return;
  const uint16_t bg = tone == GOOD ? GREEN : tone == BAD ? RED : tone == WARN ? AMBER : PAPER;
  const uint16_t fg = tone == NEUTRAL ? INK : WHITE;
  const uint16_t subFg = tone == NEUTRAL ? MUTED : WHITE;
  gfx->fillRect(0, 52, gfx->width(), gfx->height() - 52, bg);
  centered(title, 130, 4, fg, bg);
  if (subtitle && *subtitle) centered(subtitle, 200, 3, subFg, bg);
  idle = false;
  idleRequested = false;
  holdUntil = millis() + holdMs;
  shownAt = millis();
}

inline void requestIdle() {
  if (!ready) return;
  if ((long)(millis() - holdUntil) < 0) { idleRequested = true; return; }
  idle = true;
  idleRequested = false;
  drawIdle();
}

// kind: 0 = time in, 1 = time out, 2 = unknown (clock not set)
inline void attendanceSaved(time_t capturedAt, bool willUploadLater, uint8_t kind) {
  char sub[40];
  if (capturedAt >= 1700000000) {
    struct tm t;
    localtime_r(&capturedAt, &t);
    strftime(sub, sizeof(sub), "%I:%M:%S %p", &t);
  } else snprintf(sub, sizeof(sub), "Clock not set yet");
  showStatus(kind == 0 ? "Time in recorded" : kind == 1 ? "Time out recorded" : "Attendance saved", sub, GOOD, 3000);
  if (willUploadLater) centered("Will upload when online", 250, 2, WHITE, GREEN);
  lastSavedAt = millis();
}

// Same card again within 5 minutes: nothing is recorded.
inline void alreadyRecorded(time_t previousScan) {
  char sub[40];
  struct tm t;
  localtime_r(&previousScan, &t);
  strftime(sub, sizeof(sub), "Last scan %I:%M %p", &t);
  showStatus("Already recorded", sub, WARN, 3500);
  centered("Wait 5 minutes to scan again", 250, 2, WHITE, AMBER);
  lastSavedAt = millis(); // also hides the Mega's "ID verified" follow-up
}

struct MegaScreen { const char *line1; const char *title; const char *subtitle; Tone tone; uint16_t holdMs; };
const MegaScreen MEGA_SCREENS[] = {
  {"Starting sensor", "Starting up", "Please wait", NEUTRAL, 0},
  {"Sensor error", "Sensor error", "Check fingerprint sensor", BAD, 0},
  {"Card not found", "Card not registered", "Use your own card", BAD, 2500},
  {"RFID verified", "Card accepted", "Place your finger", NEUTRAL, 0},
  {"Scan fingerprint", "Place your finger", "on the scanner", NEUTRAL, 0},
  {"Image unclear", "Not clear", "Lift and try again", WARN, 0},
  {"Checking finger", "Checking...", "Please wait", NEUTRAL, 0},
  {"Finger matched", "Finger matched", "Remove your finger", GOOD, 0},
  {"Wrong finger", "Wrong finger", "Remove your finger", BAD, 0},
  {"No finger match", "No match", "Lift and try again", BAD, 0},
  {"Not verified", "Not verified", "Tap your card again", BAD, 2500},
  {"Enroll employee", "Enrollment", "Tap the NEW card", NEUTRAL, 0},
  {"Enroll finger", "Enrollment", "Place your finger", NEUTRAL, 0},
  {"First scan OK", "First scan OK", "Lift your finger", NEUTRAL, 0},
  {"Same finger", "Same finger", "Place it again", NEUTRAL, 0},
  {"Enrollment saved", "Enrollment saved", "Finish on the website", GOOD, 2500},
  {"Enroll failed", "Enrollment failed", "Check the website", BAD, 2500},
};

// line = "LCD,<line 1>|<line 2>" from the Mega.
inline void megaText(const char *line) {
  if (!ready) return;
  char copy[64];
  strlcpy(copy, line + 4, sizeof(copy));
  char *second = strchr(copy, '|');
  if (second) *second++ = '\0';
  for (char *end = copy + strlen(copy); end > copy && end[-1] == ' '; ) *--end = '\0';
  if (strcmp(copy, "Camp of Coffee") == 0) { requestIdle(); return; }
  if (strcmp(copy, "ID verified") == 0) {
    // The ESP32 already showed "Attendance saved" for this scan; keep it.
    if (millis() - lastSavedAt < 4000) return;
    showStatus("Verified", "Saving attendance...", GOOD, 0);
    return;
  }
  for (const MegaScreen &screen : MEGA_SCREENS) {
    if (strcmp(copy, screen.line1) == 0) { showStatus(screen.title, screen.subtitle, screen.tone, screen.holdMs); return; }
  }
  showStatus(copy, second ? second : "", NEUTRAL, 0); // unknown message: show it as sent
}

inline void setNetwork(bool online, bool setupMode) {
  if (online == netOnline && setupMode == netSetup) return;
  netOnline = online; netSetup = setupMode; headerDirty = true;
}
inline void setPending(uint32_t count) { if (count != pendingCount) { pendingCount = count; headerDirty = true; } }
inline void setSdProblem(bool problem) {
  if (problem == sdProblem) return;
  sdProblem = problem;
  if (ready && idle) drawIdle();
}

inline void poll() {
  if (!ready) return;
  if (headerDirty) drawHeader();
  if (idle) {
    const time_t now = time(nullptr);
    struct tm t;
    localtime_r(&now, &t);
    const int minute = now >= 1700000000 ? t.tm_min : -2;
    if (minute != lastMinute) drawIdle();
  } else if ((idleRequested && (long)(millis() - holdUntil) >= 0) || millis() - shownAt > STUCK_SCREEN_MS) {
    idle = true;
    idleRequested = false;
    drawIdle();
  }
}
} // namespace Ui
