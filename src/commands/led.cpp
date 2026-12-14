#include "control/command_handler.h"

#include <Arduino.h>
#include <string.h>

#include "output/led.h"

namespace {
constexpr unsigned long BLINK_INTERVAL_MS = 0xC8;
unsigned long lastBlinkTime = 0;
bool ledIsOn = false;
bool blinkEnabled = false;

void turnOn(const char *mode) {
  if (mode != nullptr && mode[0] != '\0' && strcmp(mode, "steady") != 0) {
    Serial.println("LED: unsupported on mode.");
    return;
  }
  blinkEnabled = mode == nullptr || mode[0] == '\0';
  const LEDHardware &led = getLEDHardware();
  ledIsOn = true;
  digitalWrite(led.pin, led.onLevel);
  lastBlinkTime = millis();
}

void stopBlinking() {
  blinkEnabled = false;
  const LEDHardware &led = getLEDHardware();
  ledIsOn = false;
  digitalWrite(led.pin, led.offLevel);
}

void updateBlinking() {
  if (!blinkEnabled) return;
  const unsigned long now = millis();
  if (now - lastBlinkTime >= BLINK_INTERVAL_MS) {
    const LEDHardware &led = getLEDHardware();
    ledIsOn = !ledIsOn;
    digitalWrite(led.pin, ledIsOn ? led.onLevel : led.offLevel);
    lastBlinkTime = now;
  }
}

// Both commands self-register and replace only the active LED command.
const CommandHandler onHandler{"on", CommandTarget::LED, turnOn, updateBlinking};
const CommandHandler offHandler{"off", CommandTarget::LED, stopBlinking};
}  // namespace
