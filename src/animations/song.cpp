#include "animations/song.h"

#include <Arduino.h>
#include <Adafruit_GFX.h>
#include <string.h>

#include "bluetooth/ble_config.h"
#include "output/chinese/chinese_text.h"
#include "output/display_control.h"
#include "output/monitor.h"

namespace SongAnimation {
namespace {
constexpr uint8_t TITLE_Y = 0x0B;
constexpr uint8_t ARTIST_Y = 0x23;
constexpr uint8_t PROGRESS_Y = 0x38;
// The previous text size 2 used 12x16 cells. These are approximately
// 80% and 60% of that size, including the glyph spacing.
constexpr uint8_t TITLE_GLYPH_WIDTH = 0x0A;
constexpr uint8_t TITLE_GLYPH_HEIGHT = 0x0D;
constexpr uint8_t ARTIST_GLYPH_WIDTH = 0x07;
constexpr uint8_t ARTIST_GLYPH_HEIGHT = 0x0A;
constexpr uint8_t SOURCE_GLYPH_WIDTH = 0x06;
constexpr uint8_t SOURCE_GLYPH_HEIGHT = 0x08;
constexpr char NOW_PLAYING[] = "NOW PLAYING";
constexpr uint8_t MARQUEE_GAP = 0x18;
constexpr uint8_t MARQUEE_STEP = 0x06;
constexpr unsigned long MARQUEE_INTERVAL_MS = 0x0190;  // 400 ms, no catch-up frames.
constexpr uint8_t BAR_CELLS = 0x12;  // [ + 18 cells + ] = 120 pixels.
constexpr uint8_t UNKNOWN_PROGRESS = Bluetooth::Config::SONG_PROGRESS_UNKNOWN;
char title[Bluetooth::Config::SONG_TITLE_BYTES + 1];
char artist[Bluetooth::Config::SONG_ARTIST_BYTES + 1];
uint16_t titleOffset = 0, artistOffset = 0;
uint16_t titleWidth = 0, artistWidth = 0;
uint8_t titleHeight = TITLE_GLYPH_HEIGHT, artistHeight = ARTIST_GLYPH_HEIGHT;
bool titleUsesChinese = false, artistUsesChinese = false;
uint8_t pendingProgress = UNKNOWN_PROGRESS, renderedStyle = UNKNOWN_PROGRESS;
unsigned long lastMotionAt = 0;
bool playing = false, progressPending = false;

void copyText(char *target, size_t capacity, const char *source) {
  size_t length = 0;
  if (source) while (source[length] && length + 1 < capacity) {
    target[length] = source[length];
    ++length;
  }
  target[length] = '\0';
}
// Reuse Adafruit's built-in glyphs through an eight-byte, stack-backed canvas.
// Drawing the scaled pixels into the existing OLED buffer needs no second frame.
class GlyphCanvas : public GFXcanvas1 {
 public:
  GlyphCanvas() : GFXcanvas1(SOURCE_GLYPH_WIDTH, SOURCE_GLYPH_HEIGHT, false) {
    buffer = pixels_;
  }
 private:
  uint8_t pixels_[SOURCE_GLYPH_HEIGHT] = {};
};

uint16_t textPixels(const char *text, uint8_t glyphWidth) {
  return static_cast<uint16_t>(strlen(text) * glyphWidth);
}
bool moves(uint16_t width) { return width > MONITOR_WIDTH; }
uint16_t nextOffset(uint16_t width, uint16_t offset) {
  const uint16_t cycle = width + MARQUEE_GAP;
  return static_cast<uint16_t>((offset + MARQUEE_STEP) % cycle);
}
void drawTextCopy(Adafruit_GFX *screen, const char *text, int16_t left, uint8_t y,
                  uint8_t glyphWidth, uint8_t glyphHeight) {
  GlyphCanvas glyph;
  for (size_t i = 0; text[i]; ++i) {
    const int16_t x = left + static_cast<int16_t>(i * glyphWidth);
    if (x >= MONITOR_WIDTH) break;
    if (x + glyphWidth <= 0) continue;
    glyph.fillScreen(0);
    glyph.drawChar(0, 0, static_cast<uint8_t>(text[i]), 1, 0, 1);
    for (uint8_t row = 0; row < glyphHeight; ++row) {
      const uint8_t sourceRow = static_cast<uint8_t>(row * SOURCE_GLYPH_HEIGHT / glyphHeight);
      for (uint8_t column = 0; column < glyphWidth; ++column) {
        const uint8_t sourceColumn = static_cast<uint8_t>(column * SOURCE_GLYPH_WIDTH / glyphWidth);
        if (glyph.getPixel(sourceColumn, sourceRow)) screen->drawPixel(x + column, y + row, 1);
      }
    }
  }
}
void drawLine(Adafruit_GFX *screen, const char *text, uint8_t y, uint8_t glyphWidth,
              uint8_t glyphHeight, uint16_t pixelWidth, bool chinese,
              ChineseText::Style style, uint16_t offset) {
  for (uint8_t row = y; row < y + glyphHeight; ++row)
    screen->drawFastHLine(0, row, MONITOR_WIDTH, 0x00);
  if (!moves(pixelWidth)) {
    if (chinese) ChineseText::draw(text, 0, y, style);
    else drawTextCopy(screen, text, 0, y, glyphWidth, glyphHeight);
    return;
  }
  const int16_t cycle = static_cast<int16_t>(pixelWidth + MARQUEE_GAP);
  // A second copy follows the first across one line for continuous scrolling.
  for (int16_t x = -static_cast<int16_t>(offset); x < MONITOR_WIDTH; x += cycle) {
    if (chinese) ChineseText::draw(text, x, y, style);
    else drawTextCopy(screen, text, x, y, glyphWidth, glyphHeight);
  }
}
uint8_t progressStyle(uint8_t percent) {
  return percent == UNKNOWN_PROGRESS ? UNKNOWN_PROGRESS :
      static_cast<uint8_t>(static_cast<uint16_t>(percent) * BAR_CELLS / 0x64);
}
void drawBar(Adafruit_GFX *screen, uint8_t style) {
  for (uint8_t row = PROGRESS_Y; row < MONITOR_HEIGHT; ++row)
    screen->drawFastHLine(0, row, MONITOR_WIDTH, 0x00);
  char bar[BAR_CELLS + 3];
  bar[0] = '[';
  for (uint8_t cell = 0; cell < BAR_CELLS; ++cell)
    bar[cell + 1] = style == UNKNOWN_PROGRESS ? '.' : cell < style ? '#' : '-';
  bar[BAR_CELLS + 1] = ']';
  bar[BAR_CELLS + 2] = '\0';
  screen->setTextSize(0x01);
  screen->setCursor(0x04, PROGRESS_Y);
  screen->print(bar);
}
bool requestRows(Adafruit_GFX *screen, uint8_t firstY, uint8_t lastY) {
  if (firstY >= lastY || lastY > MONITOR_HEIGHT) return false;
  const uint8_t rotation = screen->getRotation();
  // Pixel rows need outward rounding when the text starts between page edges.
  if (rotation == 0x00) {
    const size_t firstPage = firstY / MONITOR_PAGE_HEIGHT;
    const size_t lastPage = (lastY + MONITOR_PAGE_HEIGHT - 1) / MONITOR_PAGE_HEIGHT;
    return requestDisplayPages(firstPage, lastPage - firstPage);
  }
  if (rotation == 0x02) {
    const size_t firstPage = (MONITOR_HEIGHT - lastY) / MONITOR_PAGE_HEIGHT;
    const size_t lastPage = (MONITOR_HEIGHT - firstY + MONITOR_PAGE_HEIGHT - 1) / MONITOR_PAGE_HEIGHT;
    return requestDisplayPages(firstPage, lastPage - firstPage);
  }
  return false;  // Sideways rotations need a full-frame fallback.
}
}  // namespace

bool start(const char *newTitle, const char *newArtist) {
  copyText(title, sizeof(title), newTitle);
  copyText(artist, sizeof(artist), newArtist && newArtist[0] ? newArtist : "Unknown artist");
  playing = title[0] != '\0';
  titleOffset = artistOffset = 0;
  pendingProgress = renderedStyle = UNKNOWN_PROGRESS;
  progressPending = false;
  lastMotionAt = millis();
  Adafruit_GFX *screen = getDisplayGraphics();
  if (!screen) return false;
  screen->fillScreen(0x00);
  screen->setFont(nullptr);
  screen->setTextColor(0x01);
  screen->setTextWrap(false);
  screen->setTextSize(0x01);
  if (playing) {
    titleUsesChinese = ChineseText::containsNonAscii(title);
    artistUsesChinese = ChineseText::containsNonAscii(artist);
    if (titleUsesChinese || artistUsesChinese) ChineseText::attach(*screen);
    titleHeight = titleUsesChinese ? ChineseText::height(ChineseText::Style::Title) : TITLE_GLYPH_HEIGHT;
    artistHeight = artistUsesChinese ? ChineseText::height(ChineseText::Style::Artist) : ARTIST_GLYPH_HEIGHT;
    titleWidth = titleUsesChinese ? ChineseText::width(title, ChineseText::Style::Title)
                                  : textPixels(title, TITLE_GLYPH_WIDTH);
    artistWidth = artistUsesChinese ? ChineseText::width(artist, ChineseText::Style::Artist)
                                    : textPixels(artist, ARTIST_GLYPH_WIDTH);
    screen->setCursor(MONITOR_WIDTH - (sizeof(NOW_PLAYING) - 1) * SOURCE_GLYPH_WIDTH, 0);
    screen->print(NOW_PLAYING);
    drawLine(screen, title, TITLE_Y, TITLE_GLYPH_WIDTH, titleHeight,
             titleWidth, titleUsesChinese, ChineseText::Style::Title, titleOffset);
    drawLine(screen, artist, ARTIST_Y, ARTIST_GLYPH_WIDTH, artistHeight,
             artistWidth, artistUsesChinese, ChineseText::Style::Artist, artistOffset);
    drawBar(screen, UNKNOWN_PROGRESS);
  } else {
    screen->setCursor(0, 0x18); screen->print("No song");
  }
  return requestDisplayFrame();
}
void setProgress(uint8_t percent) {
  if (percent > 0x64 && percent != UNKNOWN_PROGRESS) return;
  pendingProgress = percent;
  progressPending = true;
}
void update() {
  // Wait for the single framebuffer to be free; never queue catch-up work.
  if (!playing || displayUpdatePending()) return;
  Adafruit_GFX *screen = getDisplayGraphics();
  if (!screen) return;
  const uint8_t nextStyle = progressStyle(pendingProgress);
  if (progressPending && nextStyle != renderedStyle) {
    drawBar(screen, nextStyle);
    if (requestRows(screen, PROGRESS_Y, MONITOR_HEIGHT) || requestDisplayFrame())
      renderedStyle = nextStyle;
    return;
  }
  const unsigned long now = millis();
  const bool titleMoves = moves(titleWidth);
  const bool artistMoves = moves(artistWidth);
  if ((!titleMoves && !artistMoves) || now - lastMotionAt < MARQUEE_INTERVAL_MS) return;
  if (titleMoves) {
    titleOffset = nextOffset(titleWidth, titleOffset);
    drawLine(screen, title, TITLE_Y, TITLE_GLYPH_WIDTH, titleHeight,
             titleWidth, titleUsesChinese, ChineseText::Style::Title, titleOffset);
  }
  if (artistMoves) {
    artistOffset = nextOffset(artistWidth, artistOffset);
    drawLine(screen, artist, ARTIST_Y, ARTIST_GLYPH_WIDTH, artistHeight,
             artistWidth, artistUsesChinese, ChineseText::Style::Artist, artistOffset);
  }
  const uint8_t firstY = artistMoves && !titleMoves ? ARTIST_Y : TITLE_Y;
  const uint8_t lastY = artistMoves ? ARTIST_Y + artistHeight : TITLE_Y + titleHeight;
  if (requestRows(screen, firstY, lastY) || requestDisplayFrame()) lastMotionAt = now;
}
}  // namespace SongAnimation
