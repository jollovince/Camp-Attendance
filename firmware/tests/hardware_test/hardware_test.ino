// All-in-one ESP32 bring-up test: 4.0" SPI TFT + DS1302 RTC + microSD module.
// Results appear on the TFT and in Serial Monitor (115200 baud).
// Libraries: "GFX Library for Arduino", "Rtc by Makuna" (SD/SPI come with the ESP32 core).
// Re-upload esp32.ino afterwards; the attendance queue and Wi-Fi settings in flash are not touched.
//
// Wiring (module pin -> ESP32):
//   TFT  VCC->VIN(5V)  GND->GND  CS->GPIO5  RESET->GPIO22  DC/RS->GPIO4
//        SDI(MOSI)->GPIO23  SCK->GPIO18  LED->3V3  SDO and T_* pins: not connected
//   SD   VCC->VIN(5V)  GND->GND  CS->GPIO13  SCK->GPIO18  MOSI->GPIO23  MISO->GPIO19
//   RTC  VCC->3V3 (not 5V)  GND->GND  CLK->GPIO25  DAT->GPIO26  RST->GPIO27
//
// If the screen stays white or garbled, change TFT_DRIVER_ST7796 to 0 (ILI9488) and upload again.
// The SD test never formats or deletes: it appends one line to /camp_sd_test.txt.

#include <Arduino_GFX_Library.h>
#include <SPI.h>
#include <SD.h>
#include <ThreeWire.h>
#include <RtcDS1302.h>

#define TFT_DRIVER_ST7796 0 // this unit's TFT answered as ILI9488 in tft_test

constexpr int8_t SPI_SCK = 18, SPI_MOSI = 23, SPI_MISO = 19;
constexpr int8_t TFT_CS = 5, TFT_DC = 4, TFT_RST = 22;
constexpr int8_t SD_CS = 13;
constexpr uint8_t RTC_CLK = 25, RTC_DAT = 26, RTC_RST = 27;

// Shared SPI bus: the TFT and SD card take turns through SPI transactions.
Arduino_DataBus *bus = new Arduino_HWSPI(TFT_DC, TFT_CS, SPI_SCK, SPI_MOSI, SPI_MISO, &SPI, true);
#if TFT_DRIVER_ST7796
Arduino_GFX *gfx = new Arduino_ST7796(bus, TFT_RST, 1 /* landscape */);
#else
Arduino_GFX *gfx = new Arduino_ILI9488_18bit(bus, TFT_RST, 1 /* landscape */);
#endif

ThreeWire rtcWire(RTC_DAT, RTC_CLK, RTC_RST); // IO, SCLK, CE
RtcDS1302<ThreeWire> rtc(rtcWire);

uint16_t PAPER, OLIVE, INK, MUTED, GOOD, BAD;
bool tftOk = false, rtcOk = false, sdOk = false;
String rtcNote, sdNote;
unsigned long nextSdRetry = 0;

uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) { return gfx->color565(r, g, b); }

// ---------------------------------------------------------------- RTC

void testRtc() {
  rtc.Begin();
  const RtcDateTime compiled(__DATE__, __TIME__);
  if (rtc.GetIsWriteProtected()) rtc.SetIsWriteProtected(false);
  if (!rtc.GetIsRunning()) rtc.SetIsRunning(true);
  if (!rtc.IsDateTimeValid() || rtc.GetDateTime() < compiled) {
    rtc.SetDateTime(compiled);
    rtcNote = "time set from PC";
  } else rtcNote = "time kept";
  const RtcDateTime first = rtc.GetDateTime();
  delay(1100);
  const RtcDateTime second = rtc.GetDateTime();
  rtcOk = first.IsValid() && second.IsValid() && second.TotalSeconds() > first.TotalSeconds();
  if (!rtcOk) rtcNote = second.IsValid() ? "clock not ticking" : "no reply: check CLK/DAT/RST, 3V3";
  Serial.printf("RTC: %s (%s)\n", rtcOk ? "OK" : "FAIL", rtcNote.c_str());
}

// ---------------------------------------------------------------- SD

void testSd() {
  SD.end();
  if (!SD.begin(SD_CS, SPI, 4000000, "/sd", 5, false) || SD.cardType() == CARD_NONE) {
    sdOk = false;
    sdNote = "mount failed: 5V on VCC? FAT32? card in?";
    Serial.printf("SD: FAIL (%s)\n", sdNote.c_str());
    return;
  }
  File file = SD.open("/camp_sd_test.txt", FILE_APPEND);
  const bool wrote = file && file.printf("Camp of Coffee hardware test, uptime %lu ms\r\n", millis()) > 0;
  if (file) file.close();
  file = SD.open("/camp_sd_test.txt", FILE_READ);
  const bool readBack = file && file.size() > 0;
  if (file) file.close();
  sdOk = wrote && readBack;
  const unsigned long long gb10 = SD.cardSize() * 10ULL / (1024ULL * 1024ULL * 1024ULL);
  sdNote = String((unsigned long)(gb10 / 10)) + "." + String((unsigned long)(gb10 % 10)) + " GB, " +
           (sdOk ? "write + read OK" : "write/read failed");
  Serial.printf("SD: %s (%s)\n", sdOk ? "OK" : "FAIL", sdNote.c_str());
}

// ---------------------------------------------------------------- screen

void row(int16_t y, const char *label, bool ok, const String &note) {
  gfx->fillRect(0, y - 4, gfx->width(), 40, PAPER);
  gfx->fillRoundRect(16, y, 76, 28, 6, ok ? GOOD : BAD);
  gfx->setTextColor(rgb(255, 255, 255));
  gfx->setTextSize(2);
  gfx->setCursor(ok ? 37 : 31, y + 6);
  gfx->print(ok ? "OK" : "FAIL");
  gfx->setTextColor(INK);
  gfx->setCursor(106, y + 1);
  gfx->print(label);
  gfx->setTextColor(MUTED);
  gfx->setTextSize(1);
  gfx->setCursor(106, y + 20);
  gfx->print(note);
}

void drawStatic() {
  gfx->fillScreen(PAPER);
  gfx->fillRect(0, 0, gfx->width(), 48, OLIVE);
  gfx->setTextColor(rgb(255, 255, 255));
  gfx->setTextSize(3);
  gfx->setCursor(16, 13);
  gfx->print("Hardware test");
  row(66, "Display", true, "If you can read this, the TFT works.");
  row(112, "RTC clock", rtcOk, rtcNote);
  row(158, "microSD", sdOk, sdNote);
  gfx->drawFastHLine(16, 210, gfx->width() - 32, rgb(223, 227, 212));
}

void drawClock() {
  char text[24];
  if (rtcOk) {
    const RtcDateTime t = rtc.GetDateTime();
    snprintf(text, sizeof(text), "%02u:%02u:%02u", t.Hour(), t.Minute(), t.Second());
  } else snprintf(text, sizeof(text), "--:--:--");
  gfx->setTextColor(INK, PAPER);
  gfx->setTextSize(6);
  gfx->setCursor((gfx->width() - 8 * 36) / 2, 238);
  gfx->print(text);
}

// ---------------------------------------------------------------- main

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("\nHARDWARE TEST: TFT + RTC + microSD");
  pinMode(SD_CS, OUTPUT);
  digitalWrite(SD_CS, HIGH); // keep the SD card off the bus while the TFT starts

  tftOk = gfx->begin(8000000); // 8 MHz: reliable over jumper wires
  Serial.printf("TFT: %s, %d x %d (expected 480 x 320). Confirm by looking at the screen.\n",
                tftOk ? "started" : "begin() FAILED", gfx->width(), gfx->height());
  PAPER = rgb(247, 248, 243); OLIVE = rgb(89, 97, 53); INK = rgb(48, 53, 31);
  MUTED = rgb(98, 105, 81); GOOD = rgb(46, 125, 50); BAD = rgb(198, 40, 40);

  testRtc();
  testSd();
  drawStatic();
  Serial.println("Results are also shown on the TFT. Type R + Enter to repeat the SD test.");
}

void loop() {
  static unsigned long lastClock = 0;
  if (millis() - lastClock >= 1000) {
    lastClock = millis();
    drawClock();
    if (rtcOk) {
      const RtcDateTime t = rtc.GetDateTime();
      Serial.printf("RTC %04u-%02u-%02u %02u:%02u:%02u\n", t.Year(), t.Month(), t.Day(), t.Hour(), t.Minute(), t.Second());
    }
  }
  const bool manual = Serial.available() && toupper(Serial.read()) == 'R';
  if (manual || (!sdOk && (long)(millis() - nextSdRetry) >= 0)) {
    nextSdRetry = millis() + 10000;
    testSd();
    row(158, "microSD", sdOk, sdNote);
  }
}
