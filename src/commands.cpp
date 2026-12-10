#include "commands.h"

#include <Arduino.h>
#include <string.h>

#include "output/led.h"

void executeCommand(const char *command) {
  if (strcmp(command, "on") == 0) {
    startLEDBlinking();
  } else if (strcmp(command, "off") == 0) {
    stopLEDBlinking();
  } else {
    Serial.println("Unknown command.");
  }
}
