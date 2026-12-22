#include "voice/voice_acceptance.h"
#include "voice/voice_model_config.h"

namespace VoiceRecognition {
namespace Config = VoiceModelConfig;

void AcceptanceFilter::clearConfirmation() {
  candidate_ = -1;
  confirmations_ = 0;
}

void AcceptanceFilter::reset() {
  clearConfirmation();
  lastDispatched_ = -1;
  lastDispatchedAt_ = 0;
  blockActive_ = false;
}

Decision AcceptanceFilter::process(int label, float confidence, float margin,
                                   bool hasCommand, bool production, uint32_t now) {
  const uint32_t elapsed = now - lastDispatchedAt_;
  if (blockActive_ && elapsed >= Config::COMMAND_BLOCK_MS) blockActive_ = false;
  const bool blocked = blockActive_;
  const bool confident = label >= 0 && confidence >= Config::MIN_CONFIDENCE &&
                         margin >= Config::MIN_MARGIN;
  if (blocked || !confident) {
    // Blocked predictions never count toward a later two-result confirmation.
    clearConfirmation();
  } else if (candidate_ == label) {
    if (confirmations_ < Config::CONFIRMATIONS) ++confirmations_;
  } else {
    candidate_ = label;
    confirmations_ = 1;
  }
  // A weak command score does not rearm the same phrase. A reject label does.
  if (!hasCommand) lastDispatched_ = -1;
  const bool confirmed = confirmations_ >= Config::CONFIRMATIONS ||
                         confidence > Config::SINGLE_RESULT_CONFIDENCE;
  // Report the gate as it was when this result arrived, before updating it.
  const bool duplicate = hasCommand && label >= 0 && label == lastDispatched_;
  const bool accepted = production && !blocked && confident && confirmed &&
                        hasCommand && !duplicate;
  if (accepted) {
    lastDispatched_ = label;
    lastDispatchedAt_ = now;
    blockActive_ = Config::COMMAND_BLOCK_MS > 0;
  }
  const char *reason = accepted ? "accepted" : !production ? "nonproduction"
      : !hasCommand ? "reject_label" : blocked ? "cooldown"
      : !(confidence >= Config::MIN_CONFIDENCE) ? "confidence"
      : !(margin >= Config::MIN_MARGIN) ? "margin"
      : !confirmed ? "confirmation" : duplicate ? "duplicate" : "unexplained";
  return {accepted, duplicate, confirmations_,
          blocked ? Config::COMMAND_BLOCK_MS - elapsed : 0, reason};
}
}  // namespace VoiceRecognition
