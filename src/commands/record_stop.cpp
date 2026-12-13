#include "commands/command_handler.h"

#include "voice/recording.h"

namespace {
void run() {
  recording_stop();
}
const CommandHandler handler{"stoprecord", CommandTarget::Recording, run};
}  // namespace
