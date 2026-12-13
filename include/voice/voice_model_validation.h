#pragma once

#include <stddef.h>
#include <stdint.h>

namespace tflite {
struct Model;
class MicroInterpreter;
}

namespace VoiceFeatures {
class WindowFeatureCache;
}

namespace VoiceModelValidation {
struct GoldenResult {
  bool checked = false;
  bool passed = false;
  size_t cases = 0;
  uint32_t max_lsb = 0;
  const char *reason = nullptr;
};

// Call only after FlatBuffer verification. The pinned int8 FC implementation
// uses one multiplier, so per-channel dense weight quantization is unsupported.
bool supportsDenseQuantization(const tflite::Model *model);
// Optional startup diagnostic; does not access serial, hardware, or capture.
// Disabled builds need no generated golden header and return checked=false.
GoldenResult verifyGolden(tflite::MicroInterpreter &interpreter, const char *modelSha);
// Compare the actual frontend/quantizer against the first model golden vector.
// The cache is reset before and after so fixture rows cannot enter live capture.
GoldenResult verifyFrontend(VoiceFeatures::WindowFeatureCache &cache, float *features);
}  // namespace VoiceModelValidation
