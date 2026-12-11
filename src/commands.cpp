#include "commands.h"

#include <Arduino.h>
#include <stddef.h>
#include <string.h>

#include "commands/command_handler.h"

namespace {
// Command names, targets, and implementations live in the individual handlers.
const CommandHandler *const handlers[] = {
    &CommandHandlers::ledOn,
    &CommandHandlers::ledOff,
    &CommandHandlers::displayFull,
    &CommandHandlers::displayHello,
    &CommandHandlers::displayOff,
    &CommandHandlers::displayGrid,
    &CommandHandlers::displayImage,
};
const CommandHandler *activeCommands[static_cast<size_t>(CommandTarget::Count)] = {};
}  // namespace

void executeCommand(const char *command) {
  if (command == nullptr || command[0] == '\0') {
    return;
  }
  for (const CommandHandler *handler : handlers) {
    if (strcmp(command, handler->name) == 0) {
      activeCommands[static_cast<size_t>(handler->target)] = handler;
      handler->execute();
      return;
    }
  }
  Serial.println("Unknown command.");
}

void updateCommands() {
  for (const CommandHandler *handler : activeCommands) {
    if (handler != nullptr && handler->update != nullptr) {
      handler->update();
    }
  }
}
