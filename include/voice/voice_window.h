#pragma once

#include "voice/voice_features.h"

namespace VoiceFeatures {
constexpr size_t ALIGNED_RING_SAMPLES = SAMPLE_COUNT + FRAME_STEP;
struct WindowPosition {
  uint64_t start = 0;
  uint64_t end = 0;
  size_t lag = 0;
};

// Capture-side PCM storage only. FFT/feature work stays on the inference worker.
// One extra feature hop retains samples needed when a capture chunk ends between
// fixed-grid window boundaries. Storage is supplied by the caller, not allocated.
class AlignedPcmWindow {
 public:
  void reset(int16_t *storage);
  bool append(const int16_t *samples, size_t count);
  bool position(WindowPosition *position) const;
  bool copyLatest(int16_t *snapshot, size_t count) const;
 private:
  int16_t *storage_ = nullptr;
  size_t nextWrite_ = 0;
  uint64_t samples_ = 0;
};
}  // namespace VoiceFeatures
