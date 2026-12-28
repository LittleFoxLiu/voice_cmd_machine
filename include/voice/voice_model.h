#pragma once
#include <stddef.h>
#include <stdint.h>

struct VoicePrediction {
  const char *label;
  const char *command;
  float confidence;
  float margin;
  uint32_t feature_us;
  uint32_t inference_us;
};

// Main-loop snapshot. Worker-owned fields are copied together under the result lock.
struct VoiceModelStatus {
  bool initialized, paused, busy, started;
  uint32_t queuedAt, startedAt;
};
VoiceModelStatus voice_model_status();

bool voice_model_init();
// Receives exactly the same signed PCM16 samples used for dataset collection.
void voice_model_process_audio(const int16_t *samples, size_t count);
void voice_model_poll();
// Main-loop lifecycle call: invalidate old audio/results once per recording pause.
// Recording must already be busy; fresh audio resumes recognition after it ends.
void voice_model_pause_for_recording();
// Discard partial audio and pending predictions after an I2S discontinuity.
void voice_model_reset_audio();
// True when a production voice model has initialized successfully.
bool voice_model_is_enabled();

// One-shot diagnostic reuses the normal worker and existing PCM buffers.
// begin pauses live acceptance; feed exactly one second through process_audio.
// poll returns the raw best prediction; end restores a fresh live audio window.
enum class VoiceModelTestStatus { Pending, Ready, Failed };
bool voice_model_begin_test();
VoiceModelTestStatus voice_model_poll_test(VoicePrediction *prediction);
void voice_model_end_test();

// Report runtime allocation, scheduling, and model status for board diagnostics.
void voice_model_report_status();
