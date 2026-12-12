// DS1302 RTC test for the ESP32. Shows the clock on the TFT (ILI9488) and in Serial Monitor (115200).
// Libraries: "Rtc by Makuna", "GFX Library for Arduino".
// Re-upload esp32.ino afterwards; the attendance queue and Wi-Fi settings in flash are not touched.
//
// RTC wiring: VCC -> 3V3 (shared with TFT LED via breadboard)   GND -> GND (left, between G13 and G12)
//             CLK -> G25   DAT -> G26   RST -> G27   CR2032 cell inserted
// TFT wiring unchanged: VCC->V5 GND->right-top GND CS->G5 RESET->G22 DC->G4 MOSI->G23 SCK->G18 LED->3V3
//
// If the clock is invalid, stopped, or older than this sketch's compile time, it is set to the
// compile time (the PC's local clock). A valid newer time is kept.

#include <ThreeWire.h>
#include <RtcDS1302.h>
#include <Arduino_GFX_Library.h>

constexpr uint8_t RTC_CLK = 25, RTC_DAT = 26, RTC_RST = 27;
constexpr int8_t TFT_CS = 5, TFT_DC = 4, TFT_RST = 22, TFT_SCK = 18, TFT_MOSI = 23, TFT_MISO = 19;

ThreeWire rtcWire(RTC_DAT, RTC_CLK, RTC_RST); // IO, SCLK, CE
RtcDS1302<ThreeWire> rtc(rtcWire);
Arduino_DataBus *bus = new Arduino_HWSPI(TFT_DC, TFT_CS, TFT_SCK, TFT_MOSI, TFT_MISO, &SPI, true);
Arduino_GFX *gfx = new Arduino_ILI9488_18bit(bus, TFT_RST, 1 /* landscape */);

uint16_t PAPER, OLIVE, INK, MUTED, GOOD, BAD;
String note;

void header(const char *status, uint16_t color) {
  gfx->fillRect(0, 0, gfx->width(), 52, OLIVE);
  gfx->setTextColor(gfx->color565(255, 255, 255));
  gfx->setTextSize(3);
  gfx->setCursor(16, 14);
  gfx->print("RTC test");
  gfx->fillRoundRect(gfx->width() - 120, 10, 104, 32, 6, color);
  gfx->setCursor(gfx->width() - 120 + (strlen(status) == 2 ? 34 : 16), 15);
  gfx->print(status);
}

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("\nRTC TEST starting");

  gfx->begin(8000000);
  PAPER = gfx->color565(247, 248, 243); OLIVE = gfx->color565(89, 97, 53); INK = gfx->color565(48, 53, 31);
  MUTED = gfx->color565(98, 105, 81); GOOD = gfx->color565(46, 125, 50); BAD = gfx->color565(198, 40, 40);
  gfx->fillScreen(PAPER);

  rtc.Begin();
  const RtcDateTime compiled(__DATE__, __TIME__);
  if (rtc.GetIsWriteProtected()) rtc.SetIsWriteProtected(false);
  if (!rtc.GetIsRunning()) { rtc.SetIsRunning(true); Serial.println("RTC was stopped; started it."); }
  if (!rtc.IsDateTimeValid() || rtc.GetDateTime() < compiled) {
    rtc.SetDateTime(compiled);
    note = "Time was set from the PC clock.";
  } else note = "Kept the time already in the RTC.";
  Serial.println(note);

  gfx->setTextColor(MUTED, PAPER);
  gfx->setTextSize(2);
  gfx->setCursor(24, 280);
  gfx->print(note);
}

void loop() {
  static uint32_t lastSeconds = 0;
  static uint8_t stuckCount = 0;
  const RtcDateTime now = rtc.GetDateTime();
  const bool valid = now.IsValid();
  const uint32_t seconds = now.TotalSeconds();
  stuckCount = valid && seconds == lastSeconds ? stuckCount + 1 : 0;
  lastSeconds = seconds;
  const bool ok = valid && stuckCount < 3;

  header(ok ? "OK" : "FAIL", ok ? GOOD : BAD);
  char timeText[12], dateText[16];
  snprintf(timeText, sizeof(timeText), "%02u:%02u:%02u", now.Hour(), now.Minute(), now.Second());
  snprintf(dateText, sizeof(dateText), "%04u-%02u-%02u", now.Year(), now.Month(), now.Day());

  gfx->setTextColor(INK, PAPER);
  gfx->setTextSize(8);
  gfx->setCursor(48, 110);
  gfx->print(valid ? timeText : "--:--:--");
  gfx->setTextColor(MUTED, PAPER);
  gfx->setTextSize(3);
  gfx->setCursor(150, 210);
  gfx->print(valid ? dateText : "no reply     ");

  if (ok) Serial.printf("RTC %s %s\n", dateText, timeText);
  else Serial.println(valid ? "RTC FAIL: clock is not ticking (check battery / crystal)."
                            : "RTC FAIL: no reply. Check CLK=G25, DAT=G26, RST=G27, VCC=3V3, GND.");
  delay(1000);
}
