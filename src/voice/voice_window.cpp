#include "voice/voice_window.h"

#include <string.h>

namespace VoiceFeatures {
void AlignedPcmWindow::reset(int16_t *storage) {
  storage_ = storage;
  nextWrite_ = 0;
  samples_ = 0;
}

bool AlignedPcmWindow::append(const int16_t *samples, size_t count) {
  if (storage_ == nullptr || (samples == nullptr && count != 0)) return false;
  for (size_t i = 0; i < count; ++i) {
    storage_[nextWrite_] = samples[i];
    nextWrite_ = (nextWrite_ + 1) % ALIGNED_RING_SAMPLES;
  }
  samples_ += count;
  return true;
}

bool AlignedPcmWindow::position(WindowPosition *position) const {
  if (storage_ == nullptr || position == nullptr || samples_ < SAMPLE_COUNT) return false;
  const size_t lag = static_cast<size_t>(samples_ % FRAME_STEP);
  const uint64_t end = samples_ - lag;
  if (end < SAMPLE_COUNT) return false;
  *position = {end - SAMPLE_COUNT, end, lag};
  return true;
}

bool AlignedPcmWindow::copyLatest(int16_t *snapshot, size_t count) const {
  WindowPosition current;
  if (snapshot == nullptr || count != SAMPLE_COUNT || !position(&current)) return false;
  const size_t oldest = (nextWrite_ + ALIGNED_RING_SAMPLES - SAMPLE_COUNT - current.lag) % ALIGNED_RING_SAMPLES;
  const size_t remaining = ALIGNED_RING_SAMPLES - oldest;
  const size_t tail = remaining < SAMPLE_COUNT ? remaining : SAMPLE_COUNT;
  memcpy(snapshot, storage_ + oldest, tail * sizeof(int16_t));
  memcpy(snapshot + tail, storage_, (SAMPLE_COUNT - tail) * sizeof(int16_t));
  return true;
}
}  // namespace VoiceFeatures
