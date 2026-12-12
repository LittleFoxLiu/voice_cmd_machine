#include <Arduino.h>

#include "commands.h"
#include "input/microphone_input.h"
#include "input/serial_input.h"
#include "output/led.h"
#include "output/monitor.h"

void setup() {
  // Start serial first so microphone initialization can print diagnostics.
  initializeSerialInput();
  initializeMicrophoneInput();
  initializeLED();

  if (initializeDisplay()) {
    executeCommand("full");
  }
}

void loop() {
  handleSerialInput();
  handleMicrophoneInput();
  updateCommands();
  delay(1);
}
