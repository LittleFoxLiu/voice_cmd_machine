#include "commands.h"

#include <Arduino.h>
#include <stddef.h>
#include <string.h>

#include "commands/command_handler.h"

namespace {
// Initialized on first use, so command files can register in any startup order.
// The handlers themselves form the registry; no heap allocation or manual list.
const CommandHandler *&registeredCommands() {
  static const CommandHandler *first = nullptr;
  return first;
}

const CommandHandler *activeCommands[static_cast<size_t>(CommandTarget::Count)] = {};
}  // namespace

CommandHandler::CommandHandler(const char *commandName, CommandTarget commandTarget,
                               CommandCallback onExecute, CommandCallback onUpdate)
    : name(commandName), target(commandTarget), execute(onExecute), update(onUpdate) {
  if (name == nullptr || name[0] == '\0' || execute == nullptr ||
      static_cast<size_t>(target) >= static_cast<size_t>(CommandTarget::Count)) {
    return;
  }
  next = registeredCommands();
  registeredCommands() = this;
}

void executeCommand(const char *command) {
  if (command == nullptr || command[0] == '\0') {
    return;
  }

  const CommandHandler *match = nullptr;
  for (const CommandHandler *handler = registeredCommands(); handler != nullptr;
       handler = handler->next) {
    if (strcmp(command, handler->name) == 0) {
      if (match != nullptr) {
        Serial.println("Duplicate command name.");
        return;
      }
      match = handler;
    }
  }
  if (match == nullptr) {
    Serial.println("Unknown command.");
    return;
  }

  activeCommands[static_cast<size_t>(match->target)] = match;
  match->execute();
}

void updateCommands() {
  for (const CommandHandler *handler : activeCommands) {
    if (handler != nullptr && handler->update != nullptr) {
      handler->update();
    }
  }
}
