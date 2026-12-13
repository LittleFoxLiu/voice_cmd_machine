#pragma once
#include <stdint.h>

// Generated model bytes and their exact training/preprocessing contract.
namespace VoiceModelData {
extern const unsigned char model[];
extern const unsigned int model_size;
extern const char *const labels[];
extern const char *const commands[];
extern const unsigned int label_count;
extern const bool is_production;
extern const char sha256[];
extern const char feature_sha256[];
extern const uint32_t sample_rate, sample_count, frame_length, fft_size;
extern const uint32_t frame_step, mel_bins, tensor_arena_bytes;
extern const float lower_hz, upper_hz, log_floor, confidence_threshold;
}
