#pragma once

#include <stddef.h>
#include <stdint.h>

#include "output/display_config.h"

class Adafruit_GFX;

constexpr int16_t MONITOR_WIDTH = 128;
constexpr int16_t MONITOR_HEIGHT = 64;
constexpr size_t MONITOR_PAGE_HEIGHT = 0x08;
constexpr size_t MONITOR_FRAME_BYTES = static_cast<size_t>(MONITOR_WIDTH) *
    ((MONITOR_HEIGHT + MONITOR_PAGE_HEIGHT - 0x01) / MONITOR_PAGE_HEIGHT);
constexpr size_t MONITOR_TRANSFER_BYTES = 0x10;

bool initializeDisplay();
// The initialized graphics buffer; nullptr means initialization failed.
Adafruit_GFX *getDisplayGraphics();
// Read-only physical page buffer for the display controller's region scan.
const uint8_t *getDisplayBuffer();

// Low-level transport: one attempt, no retry loops or whole-frame uploads.
// The display controller owns retries and the flow controller schedules steps.
bool sendDisplayCommands(const uint8_t *commands, size_t count);
// Writes at most MONITOR_TRANSFER_BYTES within one page. Re-addresses every
// chunk, so retries overwrite the same pixels even after a partial I2C write.
bool writeDisplayBufferChunk(size_t offset, size_t count);
