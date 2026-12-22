#include "animations/foxz.h"

#include <Arduino.h>
#include <Adafruit_GFX.h>

#include "output/display_control.h"
#include "output/monitor.h"

namespace FoxzAnimation {
namespace {
// Original slanted FOXZ wordmark. Each row is padded to five bytes.
constexpr int16_t LOGO_WIDTH = 0x26;
constexpr int16_t LOGO_HEIGHT = 0x0B;
const uint8_t LOGO[] PROGMEM = {
    0x1F, 0xE7, 0xE6, 0x1B, 0xFC,
    0x1F, 0xEF, 0xF6, 0x1B, 0xFC,
    0x30, 0x18, 0x66, 0x60, 0x38,
    0x30, 0x18, 0x63, 0xC0, 0x70,
    0x3F, 0x98, 0x61, 0x80, 0xE0,
    0x7F, 0x30, 0xC3, 0x03, 0x80,
    0x60, 0x30, 0xC7, 0x87, 0x00,
    0x60, 0x30, 0xCC, 0xCE, 0x00,
    0xC0, 0x61, 0xB0, 0xD8, 0x00,
    0xC0, 0x7F, 0xB0, 0xDF, 0xE0,
    0xC0, 0x3F, 0x30, 0xDF, 0xE0,
};
constexpr int16_t MAX_X = MONITOR_WIDTH - LOGO_WIDTH;
constexpr int16_t MAX_Y = MONITOR_HEIGHT - LOGO_HEIGHT;
constexpr unsigned long FRAME_INTERVAL_MS = 0x50;  // 80 ms between requests.
static_assert(MAX_X > 0 && MAX_Y > 0, "The logo needs room to bounce.");
static_assert(sizeof(LOGO) == ((LOGO_WIDTH + 7) / 8) * LOGO_HEIGHT, "Invalid FOXZ bitmap.");

int16_t x, y, dx, dy;
unsigned long lastFrameAt;

void advance(int16_t &position, int16_t &velocity, int16_t limit) {
  position += velocity;
  if (position <= 0 || position >= limit) {
    position = position <= 0 ? 0 : limit;
    velocity = -velocity;
  }
}

void draw(unsigned long now) {
  Adafruit_GFX *screen = getDisplayGraphics();
  if (!screen) return;
  screen->fillScreen(0);
  screen->drawBitmap(x, y, LOGO, LOGO_WIDTH, LOGO_HEIGHT, 1);
  if (requestDisplayFrame(DisplayFrame::Animation)) lastFrameAt = now;
}
}  // namespace

void start() {
  if (displayAnimationActive()) return;
  x = MAX_X / 2;
  y = MAX_Y / 2;
  dx = 2;
  dy = 1;
  draw(millis());
}

void update() {
  // Wait for the single framebuffer to be free. Never queue catch-up frames.
  if (!displayAnimationActive() || displayUpdatePending()) return;
  const unsigned long now = millis();
  if (now - lastFrameAt < FRAME_INTERVAL_MS) return;
  advance(x, dx, MAX_X);
  advance(y, dy, MAX_Y);
  draw(now);
}
}  // namespace FoxzAnimation
