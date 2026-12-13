#include "voice/generated/voice_model_data.h"

// Placeholder: use voice_recog export/import after collecting and training data.
// No synthetic or untrained model is silently activated on the board.
namespace VoiceModelData {
alignas(16) const unsigned char model[] = {0};
const unsigned int model_size = 0;
const char *const labels[] = {nullptr};
const char *const commands[] = {nullptr};
const unsigned int label_count = 0;
const bool is_production = false;
const char sha256[] = "";
const char feature_sha256[] = "";
const uint32_t sample_rate = 16000, sample_count = 16000, frame_length = 480;
const uint32_t fft_size = 512, frame_step = 320, mel_bins = 20, tensor_arena_bytes = 98304;
const float lower_hz = 80, upper_hz = 7600, log_floor = 0.000001f;
const float confidence_threshold = 0.80f;
}
