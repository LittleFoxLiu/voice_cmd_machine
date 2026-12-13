#pragma once

#include <stddef.h>
#include <stdint.h>

// Only an explicit serial record command starts laptop-bound audio collection.
bool recording_start(const char *label, uint32_t sampleNumber = 0);
void recording_stop();
void recording_process_audio(const int16_t *samples, size_t count);
void recording_poll();
bool recording_is_busy();
// While true, other code must not write serial text into the partial packet.
bool recording_binary_frame_active();
void recording_report_status();
void recording_capture_error();
