#pragma once

#include <stddef.h>
#include <stdint.h>

#ifndef VOICE_FIXED_FFT
#define VOICE_FIXED_FFT 1  // Integer FFT with 64 Mel bands; float-trained model retained.
#endif
#ifndef VOICE_FIXED_FFT_CHECKS
#define VOICE_FIXED_FFT_CHECKS 0
#endif

// This preprocessing contract is shared with voice_recog/features.py.
namespace VoiceFeatures {
constexpr size_t SAMPLE_RATE = 0x3E80;
constexpr size_t SAMPLE_COUNT = 0x3E80;
constexpr size_t FRAME_LENGTH = 0x01E0;
constexpr size_t FFT_SIZE = 0x0200;
constexpr size_t FRAME_STEP = 0x0140;
constexpr size_t MEL_BINS = 0x40;  // detail64: 64 Mel bands.
constexpr size_t FRAME_COUNT = 1 + (SAMPLE_COUNT - FRAME_LENGTH) / FRAME_STEP;
constexpr size_t FEATURE_COUNT = FRAME_COUNT * MEL_BINS;  // 49 x 64 = 3136.
static_assert(MEL_BINS <= 0x80, "Sparse Mel indices must fit signed int8 storage.");
constexpr float LOWER_HZ = 80.0f;
constexpr float UPPER_HZ = 7600.0f;
constexpr float LOG_FLOOR = 0.000001f;

class Extractor {
 public:
  Extractor();
  // oldest is the index of the oldest sample in a full circular PCM16 window.
  bool extract(const int16_t *pcm, size_t sampleCount, size_t oldest,
               float *features, size_t featureCount);
  // Extract one row using the exact same arithmetic as a full window.
  bool extractFrame(const int16_t *pcm, size_t sampleCount, size_t oldest,
                    size_t frame, float *features, size_t featureCount);
 private:
  void fft();
#if VOICE_FIXED_FFT
  int32_t window_[FRAME_LENGTH];
  int32_t twiddleReal_[FFT_SIZE / 2];
  int32_t twiddleImag_[FFT_SIZE / 2];
#else
  float window_[FRAME_LENGTH];
  float twiddleReal_[FFT_SIZE / 2];
  float twiddleImag_[FFT_SIZE / 2];
#endif
  int8_t melIndex_[FFT_SIZE / 2 + 1][2];
  float melWeight_[FFT_SIZE / 2 + 1][2];
#if VOICE_FIXED_FFT
  int32_t real_[FFT_SIZE];
  int32_t imag_[FFT_SIZE];
#else
  float real_[FFT_SIZE];
  float imag_[FFT_SIZE];
#endif
};
}  // namespace VoiceFeatures
