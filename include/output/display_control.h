#pragma once

#include <stddef.h>
#include <stdint.h>

// Reset scheduling state without accessing hardware.
void initializeDisplayControl();
// Queue the current graphics buffer. Hide the display, upload the bounded
// old/new content region in short steps, then show the completed frame.
// True means accepted, not already transmitted. A new request replaces the old
// one. Draw and request on the main loop, never from the inference worker.
bool requestDisplayFrame();
// Copy a short mode command sequence and cancel any unfinished frame. This is
// how dark/full take precedence without an old frame turning the screen on.
bool requestDisplayMode(const uint8_t *commands, size_t count);
// Called only by flow_control: one mode command or one pixel chunk per pass.
// Retries are deferred to later passes so microphone polling can continue.
void updateDisplayControl();
bool displayUpdatePending();
