#include <Arduino.h>

#include "commands.h"
#include "input/input.h"
#include "output/led.h"
#include "output/monitor.h"

void setup() {
  initializeInput(executeCommand);
  initializeLED();

  if (initializeDisplay()) {
    executeCommand("full");
  }
}

void loop() {
  handleInput();
  updateCommands();
  delay(1);
}
