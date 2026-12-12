// Buzzer test for the Arduino Mega (red + -> pin 9, black - -> GND).
// Plays the three attendance sounds three times, then stops. Serial Monitor 9600.
// Re-upload arduino-mega.ino afterwards; nothing is erased.
const uint8_t BUZZER_PIN = 9;

void beep(unsigned int ms, unsigned int hz = 2700) {
  tone(BUZZER_PIN, hz);
  delay(ms);
  noTone(BUZZER_PIN);
  digitalWrite(BUZZER_PIN, LOW);
}

void setup() {
  Serial.begin(9600);
  pinMode(BUZZER_PIN, OUTPUT);
  delay(800);
  for (int round = 1; round <= 3; round++) {
    Serial.print(F("Round ")); Serial.println(round);
    Serial.println(F("  1 short beep  (card read)"));      beep(70);                         delay(900);
    Serial.println(F("  2 short beeps (verified)"));       beep(80); delay(90); beep(80);    delay(900);
    Serial.println(F("  1 long beep   (rejected)"));       beep(600, 900);                   delay(1500);
  }
  Serial.println(F("BUZZER TEST DONE"));
}

void loop() {}
