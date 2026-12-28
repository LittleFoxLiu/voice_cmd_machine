#pragma once

// Commands replace only the active command for their own target.
enum class CommandTarget { LED, Display, Recording, VoiceTest, Log, Bluetooth, RecognizedVoice, DisplayData, Diagnostics, Count };
using CommandCallback = void (*)();
using CommandArgumentsCallback = void (*)(const char *arguments);

struct CommandHandler {
  const char *name;
  CommandTarget target;
  CommandCallback execute;
  CommandCallback update;
  CommandArgumentsCallback executeWithArguments = nullptr;

  // Define one const handler at namespace scope in the command's own .cpp file.
  // Its constructor registers it automatically before setup(), without running
  // the command or touching hardware. Omit onUpdate for a one-shot command.
  CommandHandler(const char *commandName, CommandTarget commandTarget,
                 CommandCallback onExecute, CommandCallback onUpdate = nullptr);
  // Argument-taking commands use the same automatic registration mechanism.
  CommandHandler(const char *commandName, CommandTarget commandTarget,
                 CommandArgumentsCallback onExecute, CommandCallback onUpdate = nullptr);
  CommandHandler(const CommandHandler &) = delete;
  CommandHandler &operator=(const CommandHandler &) = delete;

 private:
  const CommandHandler *next = nullptr;
  void registerCommand();
  friend void executeCommand(const char *command, const char *arguments);
};
