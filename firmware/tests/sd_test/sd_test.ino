// microSD module test for the ESP32. Results on the TFT (ILI9488) and in Serial Monitor (115200).
// The SD card has its own SPI bus (HSPI) so its wires go straight to the ESP32 without sharing TFT pins.
// Never formats or deletes: appends one line to /camp_sd_test.txt and reads it back.
// Re-upload esp32.ino afterwards; the attendance queue and Wi-Fi settings in flash are not touched.
//
// SD wiring:  CS -> G13   SCK -> G14   MOSI -> G33   MISO -> G32
//             GND -> ESP32 GND (right column, between G21 and G19)   VCC -> Mega 5V (Mega must be powered)
// TFT wiring unchanged: VCC->V5 GND->right-top GND CS->G5 RESET->G22 DC->G4 MOSI->G23 SCK->G18 LED->3V3

#include <SPI.h>
#include <SD.h>
#include <Arduino_GFX_Library.h>

constexpr int8_t TFT_SCK = 18, TFT_MOSI = 23, TFT_MISO = 19;
constexpr int8_t SD_CS = 13, SD_SCK = 14, SD_MOSI = 33, SD_MISO = 32;
constexpr int8_t TFT_CS = 5, TFT_DC = 4, TFT_RST = 22;

SPIClass sdSpi(HSPI);
Arduino_DataBus *bus = new Arduino_HWSPI(TFT_DC, TFT_CS, TFT_SCK, TFT_MOSI, TFT_MISO, &SPI, true);
Arduino_GFX *gfx = new Arduino_ILI9488_18bit(bus, TFT_RST, 1 /* landscape */);

uint16_t PAPER, OLIVE, INK, MUTED, GOOD, BAD;

void line(int16_t y, const String &text, uint16_t color, uint8_t size = 2) {
  gfx->fillRect(0, y, gfx->width(), size * 8 + 6, PAPER);
  gfx->setTextColor(color);
  gfx->setTextSize(size);
  gfx->setCursor(24, y);
  gfx->print(text);
}

void header(const char *status, uint16_t color) {
  gfx->fillRect(0, 0, gfx->width(), 52, OLIVE);
  gfx->setTextColor(gfx->color565(255, 255, 255));
  gfx->setTextSize(3);
  gfx->setCursor(16, 14);
  gfx->print("microSD test");
  gfx->fillRoundRect(gfx->width() - 120, 10, 104, 32, 6, color);
  gfx->setCursor(gfx->width() - 120 + (strlen(status) == 2 ? 34 : 16), 15);
  gfx->print(status);
}

bool runTest() {
  gfx->fillRect(0, 52, gfx->width(), gfx->height() - 52, PAPER);
  SD.end();
  if (!SD.begin(SD_CS, sdSpi, 4000000, "/sd", 5, false) || SD.cardType() == CARD_NONE) {
    Serial.println("SD FAIL: card not detected / mount failed.");
    header("FAIL", BAD);
    line(80, "Card not detected.", INK, 3);
    line(130, "Check: card pushed fully in", MUTED);
    line(160, "Check: card is FAT32", MUTED);
    line(190, "Check: VCC/GND on Mega, Mega powered", MUTED);
    line(220, "Check: CS G13, SCK G14, MOSI G33, MISO G32", MUTED);
    line(270, "Retrying every 10 s...", MUTED);
    return false;
  }

  const uint8_t type = SD.cardType();
  const char *typeName = type == CARD_SDHC ? "SDHC/SDXC" : type == CARD_SD ? "SDSC" : type == CARD_MMC ? "MMC" : "unknown";
  const uint64_t sizeMb = SD.cardSize() / (1024ULL * 1024ULL);

  File file = SD.open("/camp_sd_test.txt", FILE_APPEND);
  const bool wrote = file && file.printf("Camp of Coffee SD test, uptime %lu ms\r\n", millis()) > 0;
  if (file) file.close();
  file = SD.open("/camp_sd_test.txt", FILE_READ);
  size_t bytes = 0;
  if (file) { bytes = file.size(); file.close(); }
  const bool ok = wrote && bytes > 0;

  Serial.printf("SD %s: %s, %llu MB, test file %u bytes\n", ok ? "OK" : "FAIL", typeName, sizeMb, (unsigned)bytes);
  header(ok ? "OK" : "FAIL", ok ? GOOD : BAD);
  line(80, ok ? "Card works." : "Card found, write failed.", INK, 3);
  line(130, String("Type: ") + typeName, MUTED);
  line(160, String("Size: ") + String((unsigned long)(sizeMb / 1024)) + "." + String((unsigned long)((sizeMb % 1024) * 10 / 1024)) + " GB", MUTED);
  line(190, ok ? "Write + read back: OK" : "Write + read back: FAILED", ok ? GOOD : BAD);
  line(220, String("Test file: /camp_sd_test.txt (") + bytes + " bytes)", MUTED);
  return ok;
}

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("\nSD TEST starting");
  pinMode(SD_CS, OUTPUT);
  digitalWrite(SD_CS, HIGH); // keep the card quiet while the TFT starts
  sdSpi.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);
  gfx->begin(8000000);
  PAPER = gfx->color565(247, 248, 243); OLIVE = gfx->color565(89, 97, 53); INK = gfx->color565(48, 53, 31);
  MUTED = gfx->color565(98, 105, 81); GOOD = gfx->color565(46, 125, 50); BAD = gfx->color565(198, 40, 40);
  gfx->fillScreen(PAPER);
  runTest();
}

void loop() {
  static bool passed = false;
  static unsigned long next = millis() + 10000;
  if (!passed && (long)(millis() - next) >= 0) { passed = runTest(); next = millis() + 10000; }
  if (Serial.available() && toupper(Serial.read()) == 'R') passed = runTest();
}
