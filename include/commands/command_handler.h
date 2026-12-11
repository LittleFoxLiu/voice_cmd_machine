#pragma once

// Commands replace only the active command for their own hardware target.
enum class CommandTarget { LED, Display, Count };

struct CommandHandler {
  const char *name;
  CommandTarget target;
  void (*execute)();
  // Optional non-blocking work for a command that continues across loop calls.
  void (*update)();
};

namespace CommandHandlers {
// Add a handler declaration here and register it in src/commands.cpp.
extern const CommandHandler ledOn;
extern const CommandHandler ledOff;
extern const CommandHandler displayFull;
extern const CommandHandler displayHello;
extern const CommandHandler displayOff;
extern const CommandHandler displayGrid;
extern const CommandHandler displayImage;
}  // namespace CommandHandlers
