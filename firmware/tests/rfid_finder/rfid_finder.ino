// RFID wiring finder for the Arduino Mega. The RC522 has power but does not answer, so a wire
// is probably on a neighbouring pin. This tries every assignment of SDA/SCK/MOSI/MISO over
// pins 40-53 (24,024 combinations) with bit-banged SPI and reports the one where the RC522
// version register answers (0x91/0x92). Unused pins stay as weak pull-ups (keeps RST high).
// Serial Monitor 9600. Re-upload arduino-mega.ino afterwards; nothing is erased.
const uint8_t CANDIDATES[] = {40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53};

// Weak pull-up on every free pin, wherever the RST wire is (skips the serial pins 0,1,14-19).
void releaseAll() {
  for (uint8_t p = 2; p <= 53; p++) if (p < 14 || p > 19) pinMode(p, INPUT_PULLUP);
}

uint8_t transfer(uint8_t sck, uint8_t mosi, uint8_t miso, uint8_t out) {
  uint8_t in = 0;
  for (int8_t bit = 7; bit >= 0; bit--) {
    digitalWrite(mosi, (out >> bit) & 1);
    delayMicroseconds(4);
    digitalWrite(sck, HIGH);
    delayMicroseconds(4);
    in = (in << 1) | digitalRead(miso);
    digitalWrite(sck, LOW);
  }
  return in;
}

uint8_t versionWith(uint8_t ss, uint8_t sck, uint8_t mosi, uint8_t miso) {
  releaseAll();
  pinMode(ss, OUTPUT); digitalWrite(ss, HIGH);
  pinMode(sck, OUTPUT); digitalWrite(sck, LOW);
  pinMode(mosi, OUTPUT);
  pinMode(miso, INPUT);
  delayMicroseconds(50);
  digitalWrite(ss, LOW);
  transfer(sck, mosi, miso, 0x80 | (0x37 << 1));
  const uint8_t v = transfer(sck, mosi, miso, 0x00);
  digitalWrite(ss, HIGH);
  return v;
}

void setup() {
  Serial.begin(9600);
  delay(500);
  releaseAll();
  delay(100);
  Serial.println(F("RFID FINDER: trying pins 40-53"));
  uint16_t found = 0;
  for (uint8_t a : CANDIDATES) for (uint8_t b : CANDIDATES) for (uint8_t c : CANDIDATES) for (uint8_t d : CANDIDATES) {
    if (a == b || a == c || a == d || b == c || b == d || c == d) continue;
    const uint8_t v = versionWith(a, b, c, d);
    if (v == 0x91 || v == 0x92 || v == 0x88 || v == 0x12) {
      Serial.print(F("FOUND: SDA=")); Serial.print(a); Serial.print(F(" SCK=")); Serial.print(b);
      Serial.print(F(" MOSI=")); Serial.print(c); Serial.print(F(" MISO=")); Serial.print(d);
      Serial.print(F(" (version 0x")); Serial.print(v, HEX); Serial.println(F(")"));
      found++;
    }
  }
  releaseAll();
  if (!found) Serial.println(F("NOT FOUND on pins 40-53: check that the RFID wires are on this header at all, and the RST wire on pin 5."));
  Serial.println(F("DONE"));
}

void loop() {}
