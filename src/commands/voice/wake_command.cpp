#include "commands/wake_command.h"

#include <string.h>

#include "control/commands.h"
#include "output/log.h"
#include "voice/wake_config.h"
#include "voice/wake_gate.h"

namespace WakeCommand {
namespace {
VoiceRecognition::WakeGate gate;
VoiceRecognition::AcceptanceFilter acceptance;

Result processPrefix(const VoicePrediction &prediction, uint32_t now) {
  if (gate.observeWake(prediction.confidence, prediction.margin, now)) {
    acceptance.reset();
    executeCommand("voice", "ready");
    queueSerialText("Voice: wake word accepted; listening for one command.\n");
  }
  return {false, false, {}};
}

Result processRegularCommand(const VoicePrediction &prediction, int labelIndex,
                             bool production, uint32_t now) {
  // A non-prefix result interrupts a pending two-result prefix confirmation.
  gate.clearConfirmation();
  if (!gate.listening(now)) {
    acceptance.clearConfirmation();
    return {false, false, {}};
  }
  const bool hasCommand = prediction.command != nullptr && prediction.command[0] != '\0';
  const VoiceRecognition::Decision decision = acceptance.process(
      labelIndex, prediction.confidence, prediction.margin, hasCommand, production, now);
  if (decision.accepted) {
    gate.consume();
    executeCommand("recognized", prediction.label);
  }
  return {true, hasCommand, decision};
}
}

void reset() {
  gate.reset();
  acceptance.reset();
}

void resetAcceptance() { acceptance.reset(); gate.clearConfirmation(); }

void clearConfirmation() { acceptance.clearConfirmation(); gate.clearConfirmation(); }

Result process(const VoicePrediction &prediction, int labelIndex,
               bool production, uint32_t now) {
  // The prefix and regular command paths keep independent confirmation state.
  if (prediction.label != nullptr && strcmp(prediction.label, WakeConfig::LABEL) == 0)
    return processPrefix(prediction, now);
  return processRegularCommand(prediction, labelIndex, production, now);
}
}  // namespace WakeCommand
