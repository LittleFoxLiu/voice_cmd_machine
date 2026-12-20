#pragma once
#include <stddef.h>
#include <stdint.h>

namespace tflite { struct Model; }

namespace VoiceModelValidation {
// Call after FlatBuffer verification. The pinned int8 FC implementation uses
// one multiplier, so per-channel Dense weight quantization is unsupported.
bool supportsDenseQuantization(const tflite::Model *model);
}  // namespace VoiceModelValidation
