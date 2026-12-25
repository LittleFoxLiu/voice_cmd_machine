#include "voice/wake_gate.h"
#include "voice/wake_config.h"

namespace VoiceRecognition {
void WakeGate::clearConfirmation() { prefixConfirmations_ = 0; }
void WakeGate::reset() { armed_ = false; armedAt_ = 0; clearConfirmation(); }

bool WakeGate::observeWake(float confidence, float margin, uint32_t now) {
  // Rolling inference cannot extend an already-open opportunity.
  if (listening(now)) return false;
  if (!(confidence >= WakeConfig::MIN_CONFIDENCE) ||
      !(margin >= WakeConfig::MIN_MARGIN)) {
    clearConfirmation();
    return false;
  }
  if (prefixConfirmations_ < WakeConfig::CONFIRMATIONS) ++prefixConfirmations_;
  if (confidence < WakeConfig::SINGLE_RESULT_CONFIDENCE &&
      prefixConfirmations_ < WakeConfig::CONFIRMATIONS) return false;
  clearConfirmation();
  armedAt_ = now;
  armed_ = true;
  return true;
}

bool WakeGate::listening(uint32_t now) {
  if (armed_ && static_cast<uint32_t>(now - armedAt_) >= WakeConfig::LISTEN_MS) {
    armed_ = false;
    clearConfirmation();
  }
  return armed_;
}
void WakeGate::consume() { armed_ = false; clearConfirmation(); }
}  // namespace VoiceRecognition
