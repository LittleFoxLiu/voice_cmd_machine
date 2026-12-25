#pragma once
#include <stdint.h>
#include <string>
#include <vector>
class Adafruit_GFX {
public:
  bool pixels[64][128] = {};
  std::string text;
  struct TextCall { std::string value; int16_t x, y; uint8_t size; };
  std::vector<TextCall> prints;
  int16_t textX = 0, textY = 0;
  uint8_t textSize = 0;
  uint8_t rotation = 0;
  uint8_t getRotation() const { return rotation; }
  int16_t width() const { return 128; }
  std::vector<uint8_t> bitmap;
  int16_t bitmapX = 0, bitmapY = 0, bitmapW = 0, bitmapH = 0;
  void fillScreen(uint16_t on) { prints.clear(); for (auto &row : pixels) for (bool &pixel : row) pixel = on != 0; }
  void setFont(const void *) {}
  void setTextSize(uint8_t value) { textSize = value; }
  void setTextWrap(bool) {}
  void setTextColor(uint16_t) {}
  void setCursor(int16_t x, int16_t y) { textX = x; textY = y; }
  void print(const char *value) { text = value; prints.push_back({text, textX, textY, textSize}); }
  void drawPixel(int16_t x, int16_t y, uint16_t on) {
    if (x >= 0 && x < 128 && y >= 0 && y < 64) pixels[y][x] = on != 0;
  }
  void drawFastVLine(int16_t x, int16_t y, int16_t h, uint16_t on) {
    for (int16_t offset = 0; offset < h; ++offset) drawPixel(x, y + offset, on);
  }
  void drawFastHLine(int16_t x, int16_t y, int16_t w, uint16_t on) {
    for (int16_t offset = 0; offset < w; ++offset) drawPixel(x + offset, y, on);
  }
  void drawRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t on) {
    drawFastHLine(x, y, w, on); drawFastHLine(x, y + h - 1, w, on);
    drawFastVLine(x, y, h, on); drawFastVLine(x + w - 1, y, h, on);
  }
  void drawBitmap(int16_t x, int16_t y, const uint8_t *data, int16_t w, int16_t h, uint16_t) {
    bitmapX = x; bitmapY = y; bitmapW = w; bitmapH = h;
    bitmap.assign(data, data + ((w + 7) / 8) * h);
  }
};

// Tiny stack-backed glyph canvas used by the song renderer's native mock.
class GFXcanvas1 : public Adafruit_GFX {
public:
  GFXcanvas1(uint16_t, uint16_t, bool) {}
  void fillScreen(uint16_t on) {
    if (!buffer) return;
    for (uint8_t row = 0; row < 8; ++row) buffer[row] = on ? 0xFF : 0;
  }
  void drawChar(int16_t, int16_t, uint16_t character, uint16_t, uint16_t, uint8_t) {
    if (!buffer || character == ' ') return;
    for (uint8_t row = 0; row < 7; ++row)
      for (uint8_t column = 0; column < 5; ++column)
        if ((character + row + column * 3) % 4 != 0)
          buffer[row] |= static_cast<uint8_t>(0x80 >> column);
  }
  bool getPixel(int16_t x, int16_t y) const {
    return buffer && x >= 0 && x < 6 && y >= 0 && y < 8 &&
           (buffer[y] & (0x80 >> x)) != 0;
  }
protected:
  uint8_t *buffer = nullptr;
};
