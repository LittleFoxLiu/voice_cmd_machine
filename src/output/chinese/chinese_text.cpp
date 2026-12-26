#include "output/chinese/chinese_text.h"

#include <Adafruit_GFX.h>
#include <U8g2_for_Adafruit_GFX.h>

namespace ChineseText {
namespace {
U8G2_FOR_ADAFRUIT_GFX titleFont;
U8G2_FOR_ADAFRUIT_GFX artistFont;
Adafruit_GFX *attached = nullptr;
U8G2_FOR_ADAFRUIT_GFX &fontFor(Style style) {
  return style == Style::Title ? titleFont : artistFont;
}
}

bool containsNonAscii(const char *text) {
  if (!text) return false;
  for (const unsigned char *p = reinterpret_cast<const unsigned char *>(text); *p; ++p)
    if (*p >= 0x80) return true;
  return false;
}
void attach(Adafruit_GFX &screen) {
  if (attached == &screen) return;
  titleFont.begin(screen);
  artistFont.begin(screen);
  titleFont.setFontMode(0x01);  // Transparent over the shared OLED framebuffer.
  artistFont.setFontMode(0x01);
  titleFont.setForegroundColor(0x01);
  artistFont.setForegroundColor(0x01);
  titleFont.setFont(u8g2_font_wqy16_t_gb2312);
  artistFont.setFont(u8g2_font_wqy12_t_gb2312);
  attached = &screen;
}
// Decode one BMP UTF-8 character without splitting a multi-byte glyph.
uint8_t glyphBytes(const unsigned char *text) {
  if (*text < 0x80) return 1;
  if (*text >= 0xC2 && *text <= 0xDF && text[1] && (text[1] & 0xC0) == 0x80)
    return 2;
  if (*text >= 0xE0 && *text <= 0xEF && text[1] && text[2] &&
      (text[1] & 0xC0) == 0x80 && (text[2] & 0xC0) == 0x80)
    return 3;
  return 1;  // Malformed serial input is displayed as a fallback glyph.
}
uint8_t glyphWidth(U8G2_FOR_ADAFRUIT_GFX &font, const char *glyph) {
  const int16_t measured = font.getUTF8Width(glyph);
  return measured > 0 ? static_cast<uint8_t>(measured) :
                        static_cast<uint8_t>(font.getUTF8Width("?"));
}
uint16_t width(const char *text, Style style) {
  if (!attached || !text) return 0;
  U8G2_FOR_ADAFRUIT_GFX &font = fontFor(style);
  uint16_t result = 0;
  for (const unsigned char *p = reinterpret_cast<const unsigned char *>(text); *p; ) {
    const uint8_t count = glyphBytes(p);
    char glyph[4] = {};
    for (uint8_t i = 0; i < count && p[i]; ++i) glyph[i] = static_cast<char>(p[i]);
    result += glyphWidth(font, glyph);
    p += count;
  }
  return result;
}
uint8_t height(Style style) {
  U8G2_FOR_ADAFRUIT_GFX &font = fontFor(style);
  return static_cast<uint8_t>(font.getFontAscent() - font.getFontDescent());
}
void draw(const char *text, int16_t x, uint8_t top, Style style) {
  if (!attached || !text) return;
  U8G2_FOR_ADAFRUIT_GFX &font = fontFor(style);
  const int16_t baseline = top + font.getFontAscent();
  for (const unsigned char *p = reinterpret_cast<const unsigned char *>(text); *p; ) {
    const uint8_t count = glyphBytes(p);
    char glyph[4] = {};
    for (uint8_t i = 0; i < count && p[i]; ++i) glyph[i] = static_cast<char>(p[i]);
    const int16_t measured = font.getUTF8Width(glyph);
    const char *visible = measured > 0 ? glyph : "?";
    const int16_t advance = glyphWidth(font, glyph);
    if (x + advance > 0 && x < attached->width())
      font.drawUTF8(x, baseline, visible);
    x += advance;
    p += count;
  }
}
}
