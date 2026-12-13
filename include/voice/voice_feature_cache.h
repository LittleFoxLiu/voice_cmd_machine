#pragma once

#include "voice/voice_features.h"

namespace VoiceFeatures {
// Worker-owned cache for stable, contiguous one-second snapshots on the fixed
// FRAME_STEP sample grid. Reset on every recording/audio epoch boundary.
class WindowFeatureCache {
 public:
  void reset();
  bool extract(const int16_t *pcm, size_t sampleCount, uint64_t windowStart,
               float *features, size_t featureCount);
  size_t computedFrames() const { return computedFrames_; }
 private:
  Extractor extractor_;
  float rows_[FEATURE_COUNT] = {};
  uint64_t previousStart_ = 0;
  size_t computedFrames_ = 0;
  bool valid_ = false;
};
}  // namespace VoiceFeatures
