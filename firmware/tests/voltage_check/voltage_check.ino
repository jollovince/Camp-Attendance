// Measures the Mega's 3.3V output. Wiring: one jumper from Mega 3.3V (power header) to A0.
// Uses the 1.1 V internal band-gap to measure the real 5 V supply first, so the reading does
// not depend on the USB voltage. Serial Monitor 9600. Re-upload arduino-mega.ino afterwards.

long readVccMillivolts() {
  // Measure the internal 1.1 V reference against AVcc (ATmega2560: MUX5:0 = 011110).
  ADMUX = _BV(REFS0) | _BV(MUX4) | _BV(MUX3) | _BV(MUX2) | _BV(MUX1);
  ADCSRB &= ~_BV(MUX5);
  delay(5);
  ADCSRA |= _BV(ADSC);
  while (bit_is_set(ADCSRA, ADSC)) {}
  const long raw = ADC;
  return raw ? 1125300L / raw : 0; // 1.1 V * 1023 * 1000
}

void setup() {
  Serial.begin(9600);
  delay(500);
  Serial.println(F("VOLTAGE CHECK: Mega 3.3V -> A0"));
}

void loop() {
  const long vcc = readVccMillivolts();
  analogRead(A0); // settle the multiplexer after the band-gap read
  delay(5);
  long sum = 0;
  for (int i = 0; i < 16; i++) sum += analogRead(A0);
  const long a0 = (sum / 16) * vcc / 1023;
  Serial.print(F("5V supply: ")); Serial.print(vcc / 1000.0, 2);
  Serial.print(F(" V   |   3.3V pin (A0): ")); Serial.print(a0 / 1000.0, 2); Serial.print(F(" V   ->  "));
  if (a0 > 3000 && a0 < 3600) Serial.println(F("OK"));
  else if (a0 < 500) Serial.println(F("NO 3.3V (dead or not connected to A0)"));
  else Serial.println(F("ABNORMAL"));
  delay(1000);
}
