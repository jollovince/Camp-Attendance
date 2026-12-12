// Pin check for the Arduino Mega: RC522 and AS608 wiring.
// Each pin is read with the internal pull-up on. A pin that reads LOW is either shorted to GND
// or connected to a module that has no power (an unpowered chip clamps its inputs low).
// Then the RC522 version register is read over SPI (0x91 or 0x92 = OK, 0x00 = no answer).
// Serial Monitor 9600. Re-upload arduino-mega.ino afterwards; nothing is erased.
#include <SPI.h>

struct Pin { uint8_t pin; const char *name; };
const Pin PINS[] = {
  {53, "RC522 SDA (53)"}, {52, "RC522 SCK (52)"}, {51, "RC522 MOSI (51)"}, {50, "RC522 MISO (50)"}, {5, "RC522 RST (5)"},
  {17, "AS608 TX -> Mega 17"}, {16, "AS608 RX <- Mega 16"},
};

uint8_t readRc522Version() {
  pinMode(53, OUTPUT); digitalWrite(53, HIGH);
  pinMode(5, OUTPUT); digitalWrite(5, LOW); delay(5); digitalWrite(5, HIGH); delay(60);
  SPI.begin();
  SPI.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
  digitalWrite(53, LOW);
  SPI.transfer(0x80 | (0x37 << 1)); // read VersionReg
  const uint8_t v = SPI.transfer(0);
  digitalWrite(53, HIGH);
  SPI.endTransaction();
  return v;
}

void setup() {
  Serial.begin(9600);
  delay(500);
  Serial.println(F("PIN CHECK"));
  for (const Pin &p : PINS) {
    pinMode(p.pin, INPUT_PULLUP);
    delay(5);
    Serial.print(p.name);
    Serial.println(digitalRead(p.pin) ? F(": HIGH (ok / not shorted)") : F(": LOW (short to GND, or module has no power)"));
  }
  const uint8_t v = readRc522Version();
  Serial.print(F("RC522 version register: 0x")); Serial.println(v, HEX);
  Serial.println(v == 0x91 || v == 0x92 || v == 0x88 || v == 0x12 ? F("RC522 OK") : F("RC522 NOT answering"));
  Serial.println(F("DONE"));
}

void loop() {}
