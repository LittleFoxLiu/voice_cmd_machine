#include "control/commands.h"

#include <stddef.h>
#include <string.h>

#include "control/command_handler.h"
#include "diagnostics/error_manager.h"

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
  registerCommand();
}

CommandHandler::CommandHandler(const char *commandName, CommandTarget commandTarget,
                               CommandArgumentsCallback onExecute, CommandCallback onUpdate)
    : name(commandName), target(commandTarget), execute(nullptr), update(onUpdate),
      executeWithArguments(onExecute) {
  registerCommand();
}

void CommandHandler::registerCommand() {
  if (name == nullptr || name[0] == '\0' ||
      (execute == nullptr && executeWithArguments == nullptr) ||
      static_cast<size_t>(target) >= static_cast<size_t>(CommandTarget::Count)) {
    return;
  }
  next = registeredCommands();
  registeredCommands() = this;
}

void executeCommand(const char *command, const char *arguments) {
  if (command == nullptr || command[0] == '\0') {
    return;
  }

  const CommandHandler *match = nullptr;
  for (const CommandHandler *handler = registeredCommands(); handler != nullptr;
       handler = handler->next) {
    if (strcmp(command, handler->name) == 0) {
      if (match != nullptr) {
        REPORT_ERROR(ErrorCode::DuplicateCommand);
        return;
      }
      match = handler;
    }
  }
  if (match == nullptr) {
    REPORT_ERROR(ErrorCode::UnknownCommand);
    return;
  }

  activeCommands[static_cast<size_t>(match->target)] = match;
  if (match->executeWithArguments != nullptr) {
    match->executeWithArguments(arguments);
  } else {
    match->execute();
  }
}

void updateCommands() {
  for (const CommandHandler *handler : activeCommands) {
    if (handler != nullptr && handler->update != nullptr) {
      handler->update();
    }
  }
}
