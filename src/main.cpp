#include <Arduino.h>

#include "commands.h"
#include "input/input.h"
#include "output/led.h"
#include "output/monitor.h"

void setup() {
  initializeInput(executeCommand);
  initializeLED();

  initializeDisplay();
}

void loop() {
  handleInput();
  blinkLED();
  delay(1);
}
