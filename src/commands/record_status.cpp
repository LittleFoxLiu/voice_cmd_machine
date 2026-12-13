#include "commands/command_handler.h"

#include "voice/recording.h"

namespace {
void run() {
  recording_report_status();
}
const CommandHandler handler{"recordstatus", CommandTarget::Recording, run};
}  // namespace
