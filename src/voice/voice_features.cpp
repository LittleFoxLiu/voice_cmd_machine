#include "voice/voice_features.h"

#include <math.h>
#include <string.h>

namespace VoiceFeatures {
namespace {
constexpr double PI = 3.14159265358979323846;
constexpr float PCM_SCALE = 32768.0f;
double toMel(double hz) { return 2595.0 * log10(1.0 + hz / 700.0); }
double fromMel(double mel) { return 700.0 * (pow(10.0, mel / 2595.0) - 1.0); }
}  // namespace

Extractor::Extractor() {
  for (size_t i = 0; i < FRAME_LENGTH; ++i) {
    window_[i] = static_cast<float>(0.5 - 0.5 * cos(2.0 * PI * i / FRAME_LENGTH));
  }
  for (size_t i = 0; i < FFT_SIZE / 2; ++i) {
    twiddleReal_[i] = static_cast<float>(cos(2.0 * PI * i / FFT_SIZE));
    twiddleImag_[i] = static_cast<float>(-sin(2.0 * PI * i / FFT_SIZE));
  }
  double edges[MEL_BINS + 2];
  const double first = toMel(LOWER_HZ);
  const double last = toMel(UPPER_HZ);
  for (size_t i = 0; i < MEL_BINS + 2; ++i) {
    edges[i] = fromMel(first + (last - first) * i / (MEL_BINS + 1));
  }
  for (size_t bin = 0; bin <= FFT_SIZE / 2; ++bin) {
    melIndex_[bin][0] = melIndex_[bin][1] = -1;
    melWeight_[bin][0] = melWeight_[bin][1] = 0;
    const double hz = static_cast<double>(bin) * SAMPLE_RATE / FFT_SIZE;
    size_t slot = 0;
    for (size_t mel = 0; mel < MEL_BINS && slot < 2; ++mel) {
      const double rising = (hz - edges[mel]) / (edges[mel + 1] - edges[mel]);
      const double falling = (edges[mel + 2] - hz) / (edges[mel + 2] - edges[mel + 1]);
      const double weight = rising < falling ? rising : falling;
      if (weight > 0) {
        melIndex_[bin][slot] = static_cast<int8_t>(mel);
        melWeight_[bin][slot++] = static_cast<float>(weight);
      }
    }
  }
}

void Extractor::fft() {
  for (size_t i = 1, j = 0; i < FFT_SIZE; ++i) {
    size_t bit = FFT_SIZE >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) {
      const float temp = real_[i]; real_[i] = real_[j]; real_[j] = temp;
    }
  }
  for (size_t width = 2; width <= FFT_SIZE; width <<= 1) {
    const size_t half = width / 2;
    const size_t stride = FFT_SIZE / width;
    for (size_t base = 0; base < FFT_SIZE; base += width) {
      for (size_t j = 0; j < half; ++j) {
        const size_t left = base + j, right = left + half;
        const float wr = twiddleReal_[j * stride], wi = twiddleImag_[j * stride];
        const float tr = wr * real_[right] - wi * imag_[right];
        const float ti = wr * imag_[right] + wi * real_[right];
        real_[right] = real_[left] - tr; imag_[right] = imag_[left] - ti;
        real_[left] += tr; imag_[left] += ti;
      }
    }
  }
}

bool Extractor::extractFrame(const int16_t *pcm, size_t sampleCount, size_t oldest,
                             size_t frame, float *features, size_t featureCount) {
  if (pcm == nullptr || features == nullptr || sampleCount != SAMPLE_COUNT ||
      oldest >= SAMPLE_COUNT || frame >= FRAME_COUNT || featureCount != MEL_BINS) return false;
  memset(real_, 0, sizeof(real_));
  memset(imag_, 0, sizeof(imag_));
  for (size_t i = 0; i < FRAME_LENGTH; ++i) {
    const size_t index = (oldest + frame * FRAME_STEP + i) % SAMPLE_COUNT;
    real_[i] = (pcm[index] / PCM_SCALE) * window_[i];
  }
  fft();
  float energies[MEL_BINS] = {};
  for (size_t bin = 0; bin <= FFT_SIZE / 2; ++bin) {
    const float power = real_[bin] * real_[bin] + imag_[bin] * imag_[bin];
    for (size_t slot = 0; slot < 2; ++slot) {
      const int8_t index = melIndex_[bin][slot];
      if (index >= 0) energies[static_cast<size_t>(index)] += power * melWeight_[bin][slot];
    }
  }
  for (size_t mel = 0; mel < MEL_BINS; ++mel) {
    features[mel] = logf(energies[mel] > LOG_FLOOR ? energies[mel] : LOG_FLOOR);
  }
  return true;
}

bool Extractor::extract(const int16_t *pcm, size_t sampleCount, size_t oldest,
                        float *features, size_t featureCount) {
  if (pcm == nullptr || features == nullptr || sampleCount != SAMPLE_COUNT ||
      oldest >= SAMPLE_COUNT || featureCount != FEATURE_COUNT) return false;
  for (size_t frame = 0; frame < FRAME_COUNT; ++frame) {
    if (!extractFrame(pcm, sampleCount, oldest, frame,
                      features + frame * MEL_BINS, MEL_BINS)) return false;
  }
  return true;
}
}  // namespace VoiceFeatures
