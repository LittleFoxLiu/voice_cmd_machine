#pragma once

#include <stdint.h>

#include "input/audio_capture.h"

namespace MicrophoneControlConfig {
constexpr uint32_t SAMPLE_RATE_HZ = AudioCaptureConfig::SAMPLE_RATE_HZ;  // 16 kHz.

constexpr unsigned long STARTUP_IGNORE_MS = 0x01F4;  // 500 ms.
// Keep the surroundings quiet during these first 2 seconds of captured audio.
constexpr unsigned long BACKGROUND_CALIBRATION_MS = 0x07D0;
// Loud means a peak greater than this multiple of the initial background peak.
constexpr float LOUD_PEAK_MULTIPLIER = 10.0f;
constexpr unsigned long DISPLAY_IDLE_MS = 0x1388;  // 5 s continuously quiet.
constexpr bool LOG_LEVELS = false;  // Enable one peak report per second for tuning.
}  // namespace MicrophoneControlConfig

bool initializeMicrophoneControl();
void handleMicrophoneControl();
// Main-loop timestamp of the last nonempty DMA read, initially the start time.
uint32_t microphoneLastSamplesAt();
// Latest peak amplitude, scaled to 16-bit PCM and measured relative to its mean.
float getMicrophonePeak();

// True once capture is initialized and the startup settling interval has passed.
bool microphoneControlReadyForRecording();

// Immediately pause recognition on recording start/error, without waiting for PCM.
void microphonePauseRecognitionForRecording();

// Foreground content starts a fresh quiet interval. Manual off and the
// animation itself disarm it until the next foreground display command.
void setQuietDisplayTimer(bool enabled);
