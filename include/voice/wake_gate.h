#pragma once
#include <stdint.h>
namespace VoiceRecognition {
class WakeGate {
 public:
  void reset();
  bool observeWake(float confidence, float margin, uint32_t now);
  bool listening(uint32_t now);
  void consume();
 private:
  bool armed_ = false;
  uint32_t armedAt_ = 0;
};
}
