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
  bool accepted;
  bool is_production;
};

bool voice_model_init();
// Receives exactly the same signed PCM16 samples used for dataset collection.
void voice_model_process_audio(const int16_t *samples, size_t count);
void voice_model_poll();
// Main-loop lifecycle call: invalidate old audio/results once per recording pause.
// Recording must already be busy; fresh audio resumes recognition after it ends.
void voice_model_pause_for_recording();
// Discard partial audio and pending predictions after an I2S discontinuity.
void voice_model_reset_audio();
// Returns the latest prediction once; poll also handles accepted commands.
bool voice_model_predict(VoicePrediction *prediction);
// True when a production voice model has initialized successfully.
bool voice_model_is_enabled();

// Report runtime allocation, scheduling, and model status for board diagnostics.
void voice_model_report_status();
