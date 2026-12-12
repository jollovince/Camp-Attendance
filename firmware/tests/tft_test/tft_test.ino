// 4.0" SPI TFT 480x320 test for the ESP32 (TFT only). Controller confirmed on this unit: ILI9488.
// Library: "GFX Library for Arduino". Serial Monitor: 115200 baud.
// Re-upload esp32.ino afterwards; the attendance queue and Wi-Fi settings in flash are not touched.
//
// Wiring (TFT pin -> ESP32):
//   VCC -> V5   GND -> GND (right column, top; NOT the "GND" beside V5)   CS -> G5   RESET -> G22
//   DC/RS -> G4   SDI(MOSI) -> G23   SCK -> G18   LED -> 3V3
//   SDO(MISO) and T_CLK / T_CS / T_DIN / T_DO / T_IRQ -> not connected

#include <Arduino_GFX_Library.h>

constexpr int8_t TFT_CS = 5, TFT_DC = 4, TFT_RST = 22, TFT_SCK = 18, TFT_MOSI = 23, TFT_MISO = 19;
constexpr int32_t SPI_HZ = 8000000; // safe for jumper wires

Arduino_DataBus *bus = new Arduino_HWSPI(TFT_DC, TFT_CS, TFT_SCK, TFT_MOSI, TFT_MISO, &SPI, true);
Arduino_GFX *gfx = new Arduino_ILI9488_18bit(bus, TFT_RST, 1 /* landscape */);

uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) { return gfx->color565(r, g, b); }

void colorBars() {
  const uint16_t colors[] = {rgb(255, 0, 0), rgb(0, 255, 0), rgb(0, 0, 255), rgb(255, 255, 255), rgb(0, 0, 0)};
  const int16_t w = gfx->width() / 5;
  for (int i = 0; i < 5; i++) gfx->fillRect(i * w, 0, w, gfx->height(), colors[i]);
}

void sampleScreen() {
  const uint16_t paper = rgb(247, 248, 243), olive = rgb(89, 97, 53), ink = rgb(48, 53, 31);
  gfx->fillScreen(paper);
  gfx->fillRect(0, 0, gfx->width(), 52, olive);
  gfx->setTextColor(rgb(255, 255, 255));
  gfx->setTextSize(3);
  gfx->setCursor(16, 14);
  gfx->print("Camp of Coffee");
  gfx->setTextColor(ink);
  gfx->setTextSize(8);
  gfx->setCursor(120, 110);
  gfx->print("08:02");
  gfx->setTextSize(3);
  gfx->setCursor(78, 240);
  gfx->print("Tap your RFID card");
  gfx->drawRect(0, 0, gfx->width(), gfx->height(), rgb(255, 0, 0));
}

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("\nTFT TEST (ILI9488) starting");
  if (!gfx->begin(SPI_HZ)) { Serial.println("TFT begin() failed. Check wiring."); return; }
  Serial.printf("TFT started: %d x %d\n", gfx->width(), gfx->height());
}

void loop() {
  colorBars();
  delay(3000);
  sampleScreen();
  delay(5000);
}
