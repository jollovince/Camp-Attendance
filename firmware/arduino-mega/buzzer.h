#pragma once
#include <Arduino.h>

// Buzzer: red (+) -> Mega pin 9, black (-) -> GND.
// tone() sounds on both active and passive buzzers, so the type does not matter.
constexpr uint8_t BUZZER_PIN = 9;

inline void buzzerBegin() {
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);
}

inline void beep(unsigned int ms, unsigned int hz = 2700) {
  tone(BUZZER_PIN, hz);
  delay(ms);
  noTone(BUZZER_PIN);
  digitalWrite(BUZZER_PIN, LOW);
}

inline void beepCardRead() { beep(70); }                         // one short: card accepted
inline void beepSuccess() { beep(80); delay(90); beep(80); }     // two short: attendance verified
inline void beepError() { beep(600, 900); }                      // one long: rejected / error
