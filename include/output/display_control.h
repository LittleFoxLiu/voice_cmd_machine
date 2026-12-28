#pragma once

#include <stddef.h>
#include <stdint.h>

// Reset scheduling state without accessing hardware.
void initializeDisplayControl();
enum class DisplayFrame { Still, Animation };
// Hide while replacing still content or entering animation. Only successive
// animation frames stay visible during the bounded old/new region transfer.
// True means accepted, not already transmitted. A new request replaces the old
// one. Draw and request on the main loop, never from the inference worker.
bool requestDisplayFrame(DisplayFrame kind = DisplayFrame::Still);
// Refresh consecutive physical eight-pixel pages without hiding an
// acknowledged still frame. The caller updates the shared graphics buffer first.
bool requestDisplayPages(size_t firstPage, size_t pageCount);
bool requestDisplayPageUpdate(size_t page);
// True while the current transfer deliberately leaves the panel visible.
bool displayTransferKeepsPanelOn();
// A still frame, mode request or exhausted retry budget ends the animation.
bool displayAnimationActive();
// Copy a short mode command sequence and cancel any unfinished frame. This is
// how dark/full take precedence without an old frame turning the screen on.
bool requestDisplayMode(const uint8_t *commands, size_t count);
// Called only by flow_control: one mode command or one pixel chunk per pass.
// Retries are deferred to later passes so microphone polling can continue.
void updateDisplayControl();
bool displayUpdatePending();
// Main-loop only. Valid while a frame, page update or mode request is pending.
uint32_t displayRequestedAt();
