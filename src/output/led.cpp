#include "output/led.h"

#include <Arduino.h>

namespace {
constexpr uint8_t LED_PIN = 8;
// Preserve the existing GPIO8 LED's HIGH level for off (active low).
constexpr uint8_t LED_OFF_LEVEL = HIGH;
constexpr uint8_t LED_ON_LEVEL = LOW;
constexpr unsigned long BLINK_INTERVAL_MS = 200;

bool blinkingEnabled = false;
uint8_t ledLevel = LED_OFF_LEVEL;
unsigned long lastBlinkTime = 0;
}  // namespace

void initializeLED() {
  blinkingEnabled = false;
  ledLevel = LED_OFF_LEVEL;
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, ledLevel);
}

void startLEDBlinking() {
  blinkingEnabled = true;
  ledLevel = LED_ON_LEVEL;
  digitalWrite(LED_PIN, ledLevel);
  lastBlinkTime = millis();
}

void stopLEDBlinking() {
  blinkingEnabled = false;
  ledLevel = LED_OFF_LEVEL;
  digitalWrite(LED_PIN, ledLevel);
}

void blinkLED() {
  if (blinkingEnabled && millis() - lastBlinkTime >= BLINK_INTERVAL_MS) {
    ledLevel = (ledLevel == LED_ON_LEVEL) ? LED_OFF_LEVEL : LED_ON_LEVEL;
    digitalWrite(LED_PIN, ledLevel);
    lastBlinkTime = millis();
  }
}
