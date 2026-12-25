#pragma once
#include <stdint.h>

namespace SongAnimation {
// Draw a new song into the shared framebuffer and queue its initial frame.
bool start(const char *title, const char *artist);
// Receive a 0..100 progress value or 0xFF when the timeline is unavailable.
void setProgress(uint8_t percent);
// Called only while the registered song Display command remains active.
void update();
}  // namespace SongAnimation
