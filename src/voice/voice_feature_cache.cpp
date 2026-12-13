#include "voice/voice_feature_cache.h"

#include <string.h>

namespace VoiceFeatures {
void WindowFeatureCache::reset() {
  valid_ = false;
  computedFrames_ = 0;
}

bool WindowFeatureCache::extract(const int16_t *pcm, size_t sampleCount,
                                 uint64_t windowStart, float *features,
                                 size_t featureCount) {
  if (pcm == nullptr || features == nullptr || sampleCount != SAMPLE_COUNT ||
      featureCount != FEATURE_COUNT || windowStart % FRAME_STEP != 0) {
    reset();
    return false;
  }
  size_t retained = 0;
  if (valid_ && windowStart >= previousStart_) {
    const uint64_t advance = (windowStart - previousStart_) / FRAME_STEP;
    if (advance < FRAME_COUNT) {
      retained = FRAME_COUNT - static_cast<size_t>(advance);
      memmove(rows_, rows_ + static_cast<size_t>(advance) * MEL_BINS,
              retained * MEL_BINS * sizeof(float));
    }
  }
  computedFrames_ = FRAME_COUNT - retained;
  for (size_t frame = retained; frame < FRAME_COUNT; ++frame) {
    if (!extractor_.extractFrame(pcm, sampleCount, 0, frame,
                                 rows_ + frame * MEL_BINS, MEL_BINS)) {
      reset();
      return false;
    }
  }
  previousStart_ = windowStart;
  valid_ = true;
  memcpy(features, rows_, sizeof(rows_));
  return true;
}
}  // namespace VoiceFeatures
