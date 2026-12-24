#include "voice/wake_gate.h"
#include "voice/wake_config.h"
namespace VoiceRecognition {
void WakeGate::reset() { armed_ = false; armedAt_ = 0; }
bool WakeGate::observeWake(float confidence, float margin, uint32_t now) {
  if (confidence < WakeConfig::MIN_CONFIDENCE || margin < WakeConfig::MIN_MARGIN) return false;
  armedAt_ = now;
  armed_ = true;
  return true;
}
bool WakeGate::listening(uint32_t now) {
  if (armed_ && static_cast<uint32_t>(now - armedAt_) >= WakeConfig::LISTEN_MS) armed_ = false;
  return armed_;
}
void WakeGate::consume() { armed_ = false; }
}
