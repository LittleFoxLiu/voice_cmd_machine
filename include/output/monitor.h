#pragma once

#include <stddef.h>
#include <stdint.h>

class Adafruit_GFX;

constexpr int16_t MONITOR_WIDTH = 128;
constexpr int16_t MONITOR_HEIGHT = 64;

bool initializeDisplay();
// The initialized graphics buffer; nullptr means initialization failed.
Adafruit_GFX *getDisplayGraphics();

// Checked hardware transport only. Commands own drawing and display-mode choices.
bool sendDisplayCommands(const uint8_t *commands, size_t count);
bool uploadDisplayBuffer();
