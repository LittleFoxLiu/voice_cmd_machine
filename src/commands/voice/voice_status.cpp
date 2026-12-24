#include "control/command_handler.h"
#include "voice/voice_model.h"

namespace {
void run() { voice_model_report_status(); }
const CommandHandler handler{"voicestatus", CommandTarget::Recording, run};
}  // namespace
