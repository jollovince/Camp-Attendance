// RC522 card test for the Arduino Mega: chip self-test, maximum antenna gain, then prints every
// card it sees. Same wiring as the attendance firmware (SDA 53, SCK 52, MOSI 51, MISO 50, RST 5)
// and the same 500 kHz SPI (local MFRC522 copy in src/). Serial Monitor 9600.
// Re-upload arduino-mega.ino afterwards; nothing is erased.
#include <SPI.h>
#include "src/MFRC522/MFRC522.h"

MFRC522 rfid(53, 5);
unsigned long lastBeat = 0;
uint32_t polls = 0;

void setup() {
  Serial.begin(9600);
  delay(500);
  SPI.begin();
  rfid.PCD_Init();
  delay(50);
  Serial.println(F("RFID CARD TEST"));
  Serial.print(F("Version: 0x")); Serial.println(rfid.PCD_ReadRegister(MFRC522::VersionReg), HEX);
  Serial.print(F("Self-test: ")); Serial.println(rfid.PCD_PerformSelfTest() ? F("PASSED") : F("FAILED"));
  rfid.PCD_Init(); // the self-test leaves the chip needing a fresh init
  rfid.PCD_SetAntennaGain(MFRC522::RxGain_max);
  rfid.PCD_AntennaOn();
  Serial.print(F("Antenna gain register: 0x")); Serial.println(rfid.PCD_GetAntennaGain(), HEX);
  Serial.print(F("TxControl (antenna on = bits 0-1 set): 0x")); Serial.println(rfid.PCD_ReadRegister(MFRC522::TxControlReg), HEX);
  Serial.println(F("Tap a card now."));
}

void loop() {
  polls++;
  if (rfid.PICC_IsNewCardPresent() && rfid.PICC_ReadCardSerial()) {
    Serial.print(F("CARD UID:"));
    for (byte i = 0; i < rfid.uid.size; i++) { Serial.print(rfid.uid.uidByte[i] < 0x10 ? F(" 0") : F(" ")); Serial.print(rfid.uid.uidByte[i], HEX); }
    Serial.print(F("  type: ")); Serial.println(rfid.PICC_GetTypeName(rfid.PICC_GetType(rfid.uid.sak)));
    rfid.PICC_HaltA();
    delay(800);
  }
  if (millis() - lastBeat > 5000) { lastBeat = millis(); Serial.print(F("waiting... polls: ")); Serial.println(polls); }
}
