#pragma once

#include <stddef.h>
#include <stdint.h>

namespace AudioCaptureConfig {
constexpr uint8_t SD_PIN = 0x05;
constexpr uint8_t SCK_PIN = 0x06;
constexpr uint8_t WS_PIN = 0x07;
constexpr uint32_t SAMPLE_RATE_HZ = 0x3E80;  // 16 kHz.
constexpr size_t WINDOW_SAMPLES = 0x3E80;    // 1 second, mono.
constexpr uint8_t BITS_PER_SAMPLE = 0x10;
constexpr uint8_t CHANNELS = 0x01;
}

// One owner of the INMP441 I2S peripheral. read() never waits for more samples.
bool audio_capture_init();
// Initializes the peripheral if needed before accepting reads.
bool audio_capture_start();
size_t audio_capture_read(int16_t *samples, size_t capacity);
void audio_capture_stop();
bool audio_capture_is_running();
int audio_capture_last_error();
