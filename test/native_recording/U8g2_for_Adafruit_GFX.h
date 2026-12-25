#pragma once
#include <Adafruit_GFX.h>
#include <stdint.h>
#include <string>
inline constexpr uint8_t u8g2_font_wqy12_t_gb2312[] = {0};
inline unsigned chineseGlyphDraws = 0;
class U8G2_FOR_ADAFRUIT_GFX {
 public:
  void begin(Adafruit_GFX &screen) { screen_ = &screen; }
  void setFontMode(uint8_t) {}
  void setForegroundColor(uint16_t) {}
  void setFont(const uint8_t *) {}
  int8_t getFontAscent() const { return 11; }
  int8_t getFontDescent() const { return -2; }
  int16_t getUTF8Width(const char *text) const {
    int16_t width = 0;
    for (const unsigned char *p = reinterpret_cast<const unsigned char *>(text); *p; ++p)
      if ((*p & 0xC0) != 0x80) width += *p < 0x80 ? 6 : 12;
    return width;
  }
  void drawUTF8(int16_t x, int16_t baseline, const char *text) {
    ++chineseGlyphDraws;
    if (!screen_) return;
    for (int row = 0; row < 11; ++row) screen_->drawPixel(x, baseline - 11 + row, 1);
    (void)text;
  }
 private:
  Adafruit_GFX *screen_ = nullptr;
};
