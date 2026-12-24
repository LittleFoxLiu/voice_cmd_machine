#include "animations/foxz.h"
#include "control/command_handler.h"
#include "control/microphone_control.h"

namespace {
void run() {
  setQuietDisplayTimer(false);
  FoxzAnimation::start();
}

// Any later Display command replaces this update callback automatically.
const CommandHandler handler{"foxz", CommandTarget::Display, run, FoxzAnimation::update};
}  // namespace
