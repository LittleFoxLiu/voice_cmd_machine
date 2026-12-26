#pragma once
#include <stdint.h>

class Adafruit_GFX;

// UTF-8 Chinese glyphs are rendered into the existing Adafruit framebuffer.
// The adapter never owns the OLED or transfers pixels over I2C.
namespace ChineseText {
enum class Style : uint8_t { Title, Artist };
bool containsNonAscii(const char *text);
void attach(Adafruit_GFX &screen);
uint16_t width(const char *text, Style style);
uint8_t height(Style style);
void draw(const char *text, int16_t x, uint8_t top, Style style);
}
