#pragma once

// Commands replace only the active command for their own hardware target.
enum class CommandTarget { LED, Display, Count };
using CommandCallback = void (*)();

struct CommandHandler {
  const char *name;
  CommandTarget target;
  CommandCallback execute;
  CommandCallback update;

  // Define one const handler at namespace scope in the command's own .cpp file.
  // Its constructor registers it automatically before setup(), without running
  // the command or touching hardware. Omit onUpdate for a one-shot command.
  CommandHandler(const char *commandName, CommandTarget commandTarget,
                 CommandCallback onExecute, CommandCallback onUpdate = nullptr);
  CommandHandler(const CommandHandler &) = delete;
  CommandHandler &operator=(const CommandHandler &) = delete;

 private:
  const CommandHandler *next = nullptr;
  friend void executeCommand(const char *command);
};
