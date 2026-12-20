#pragma once
#include <stdint.h>

namespace VoiceRecognition {
struct Decision {
  bool accepted;
  bool duplicate;
  uint8_t confirmations;
  uint32_t blockRemainingMs;
  const char *reason;
};

// Main-loop decision state only. Audio collection and inference remain independent.
class AcceptanceFilter {
 public:
  void reset();
  // Inference failure clears pending evidence without releasing duplicate/block state.
  void clearConfirmation();
  Decision process(int label, float confidence, float margin, bool hasCommand,
                   bool production, uint32_t now);
 private:
  int candidate_ = -1;
  int lastDispatched_ = -1;
  uint8_t confirmations_ = 0;
  uint32_t lastDispatchedAt_ = 0;
  bool blockActive_ = false;
};
}  // namespace VoiceRecognition
