#pragma once
#include <stdint.h>
#include "voice/voice_acceptance.h"
#include "voice/voice_model.h"

// Main-loop routing for live model results. The model owns inference and logging;
// this command module owns the wake opportunity and accepted-command dispatch.
namespace WakeCommand {
struct Result {
  bool logDecision;
  bool hasCommand;
  VoiceRecognition::Decision decision;
};
void reset();
void resetAcceptance();
void clearConfirmation();
Result process(const VoicePrediction &prediction, int labelIndex,
               bool production, uint32_t now);
}  // namespace WakeCommand
