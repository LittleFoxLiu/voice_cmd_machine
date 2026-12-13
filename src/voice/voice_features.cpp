#include "voice/voice_features.h"

#include <math.h>
#include <string.h>
#if VOICE_FIXED_FFT_CHECKS
#include <assert.h>
#endif

namespace VoiceFeatures {
namespace {
constexpr double PI = 3.14159265358979323846;
#if VOICE_FIXED_FFT
// Supported GCC targets implement signed right shift arithmetically. Each FFT
// stage divides by two. Q30 input gives one guard bit; multiplying the final
// normalized spectrum by FFT_SIZE restores the original unnormalized DFT.
static_assert((-1 >> 1) == -1, "Fixed FFT requires arithmetic signed shifts.");
static_assert(FFT_SIZE == 0x0200, "Fixed FFT scale is specified for 512 points.");
constexpr int32_t PCM_TO_Q30 = 0x8000;
constexpr int64_t Q31_HALF = INT64_C(0x40000000);
constexpr int64_t Q31_MASK = INT64_C(0x7FFFFFFF);
constexpr float FFT_TO_FLOAT = static_cast<float>(FFT_SIZE) / 0x1p30f;
int32_t toQ31(float value) {
  const double scaled = static_cast<double>(value) * 0x1p31;
  if (scaled >= INT32_MAX) return INT32_MAX;
  if (scaled <= INT32_MIN) return INT32_MIN;
  return static_cast<int32_t>(llround(scaled));
}
int64_t roundQ31(int64_t value) {
  const int64_t quotient = value >> 0x1F;
  const int64_t remainder = value & Q31_MASK;
  return quotient + (remainder > Q31_HALF ||
                     (remainder == Q31_HALF && (quotient & 1)));
}
int32_t halfRounded(int64_t value) {
  // Nearest, ties to even, including negative numbers; intermediate is int64.
  const int64_t rounded = (value >> 1) + ((value & 0x03) == 0x03);
#if VOICE_FIXED_FFT_CHECKS
  assert(rounded >= INT32_MIN && rounded <= INT32_MAX);
#endif
  return static_cast<int32_t>(rounded);
}
#else
constexpr float PCM_SCALE = 32768.0f;
#endif
double toMel(double hz) { return 2595.0 * log10(1.0 + hz / 700.0); }
double fromMel(double mel) { return 700.0 * (pow(10.0, mel / 2595.0) - 1.0); }
}  // namespace

Extractor::Extractor() {
  for (size_t i = 0; i < FRAME_LENGTH; ++i) {
    const float value = static_cast<float>(0.5 - 0.5 * cos(2.0 * PI * i / FRAME_LENGTH));
#if VOICE_FIXED_FFT
    window_[i] = toQ31(value);
#else
    window_[i] = value;
#endif
  }
  for (size_t i = 0; i < FFT_SIZE / 2; ++i) {
    const float real = static_cast<float>(cos(2.0 * PI * i / FFT_SIZE));
    const float imag = static_cast<float>(-sin(2.0 * PI * i / FFT_SIZE));
#if VOICE_FIXED_FFT
    twiddleReal_[i] = toQ31(real);
    twiddleImag_[i] = toQ31(imag);
#else
    twiddleReal_[i] = real;
    twiddleImag_[i] = imag;
#endif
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
      const auto temp = real_[i]; real_[i] = real_[j]; real_[j] = temp;
    }
  }
  for (size_t width = 2; width <= FFT_SIZE; width <<= 1) {
    const size_t half = width / 2;
    const size_t stride = FFT_SIZE / width;
    for (size_t base = 0; base < FFT_SIZE; base += width) {
      for (size_t j = 0; j < half; ++j) {
        const size_t left = base + j, right = left + half;
#if VOICE_FIXED_FFT
        const int32_t wr = twiddleReal_[j * stride], wi = twiddleImag_[j * stride];
        // |wr|+|wi| <= sqrt(2)*2^31, so each two-product sum fits int64.
        // Q30 input keeps normalized complex magnitudes near <=2^30, one guard bit.
        const int64_t tr = roundQ31(static_cast<int64_t>(wr) * real_[right] -
                                    static_cast<int64_t>(wi) * imag_[right]);
        const int64_t ti = roundQ31(static_cast<int64_t>(wr) * imag_[right] +
                                    static_cast<int64_t>(wi) * real_[right]);
        const int32_t leftReal = real_[left], leftImag = imag_[left];
        real_[right] = halfRounded(static_cast<int64_t>(leftReal) - tr);
        imag_[right] = halfRounded(static_cast<int64_t>(leftImag) - ti);
        real_[left] = halfRounded(static_cast<int64_t>(leftReal) + tr);
        imag_[left] = halfRounded(static_cast<int64_t>(leftImag) + ti);
#else
        const float wr = twiddleReal_[j * stride], wi = twiddleImag_[j * stride];
        const float tr = wr * real_[right] - wi * imag_[right];
        const float ti = wr * imag_[right] + wi * real_[right];
        real_[right] = real_[left] - tr; imag_[right] = imag_[left] - ti;
        real_[left] += tr; imag_[left] += ti;
#endif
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
#if VOICE_FIXED_FFT
    const int32_t sample = static_cast<int32_t>(pcm[index]) * PCM_TO_Q30;
    real_[i] = static_cast<int32_t>(roundQ31(static_cast<int64_t>(sample) * window_[i]));
#else
    real_[i] = (pcm[index] / PCM_SCALE) * window_[i];
#endif
  }
  fft();
  float energies[MEL_BINS] = {};
  for (size_t bin = 0; bin <= FFT_SIZE / 2; ++bin) {
#if VOICE_FIXED_FFT
    const float real = static_cast<float>(real_[bin]) * FFT_TO_FLOAT;
    const float imag = static_cast<float>(imag_[bin]) * FFT_TO_FLOAT;
    const float power = real * real + imag * imag;
#else
    const float power = real_[bin] * real_[bin] + imag_[bin] * imag_[bin];
#endif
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
