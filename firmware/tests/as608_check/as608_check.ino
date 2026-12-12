// AS608 connection check for the Arduino Mega (Serial2: sensor TX -> pin 17, sensor RX -> pin 16).
// Tries every common baud rate and reports whether ANY bytes come back from the sensor.
// Serial Monitor: 9600 baud. Re-upload arduino-mega.ino afterwards; nothing is erased.
#include <Adafruit_Fingerprint.h>

Adafruit_Fingerprint finger(&Serial2);
const uint32_t RATES[] = {57600, 9600, 19200, 38400, 115200};

void setup() {
  Serial.begin(9600);
  delay(500);
  Serial.println(F("AS608 CHECK"));
  for (uint32_t rate : RATES) {
    finger.begin(rate);
    delay(300);
    while (Serial2.available()) Serial2.read();
    const bool ok = finger.verifyPassword();
    uint16_t stray = 0;
    const unsigned long until = millis() + 300;
    while (millis() < until) if (Serial2.available()) { Serial2.read(); stray++; }
    Serial.print(F("Baud ")); Serial.print(rate);
    Serial.print(ok ? F(": SENSOR FOUND") : F(": no answer"));
    Serial.print(F(" (extra bytes: ")); Serial.print(stray); Serial.println(F(")"));
    if (ok) {
      if (finger.getTemplateCount() == FINGERPRINT_OK) { Serial.print(F("Stored fingerprints: ")); Serial.println(finger.templateCount); }
      Serial.println(F("RESULT OK"));
      return;
    }
  }
  Serial.println(F("RESULT NOT FOUND at any baud rate."));
}

void loop() {
  // Passive listen: any byte here means the sensor's TX reaches Mega pin 17.
  static unsigned long last = 0;
  static uint32_t bytes = 0;
  while (Serial2.available()) { Serial2.read(); bytes++; }
  if (millis() - last > 3000) { last = millis(); Serial.print(F("Bytes heard from sensor so far: ")); Serial.println(bytes); }
}
