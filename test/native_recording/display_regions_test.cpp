#include <Arduino.h>
#include <Adafruit_GFX.h>
#include <array>
#include <cassert>
#include <cstring>
#include <iostream>
#include "output/display_control.h"
#include "output/monitor.h"

RecordingMockSerial Serial;
Adafruit_GFX screen;
std::array<uint8_t, MONITOR_FRAME_BYTES> frame{}, ram{};
unsigned long now = 0;
bool displayOn = false;
size_t sentBytes = 0, operations = 0;
unsigned failedChunks = 0, failedModes = 0;
unsigned long millis() { return now; }
void delay(unsigned long n) { now += n; }
bool recording_binary_frame_active() { return false; }
Adafruit_GFX *getDisplayGraphics() { return &screen; }
const uint8_t *getDisplayBuffer() { return frame.data(); }
bool sendDisplayCommands(const uint8_t *commands, size_t count) {
  ++operations;
  if (failedModes) { --failedModes; return false; }
  for (size_t i = 0; i < count; ++i) {
    if (commands[i] == 0xAE) displayOn = false;
    if (commands[i] == 0xAF) displayOn = true;
  }
  return true;
}
bool writeDisplayBufferChunk(size_t offset, size_t count) {
  ++operations;
  assert(count > 0 && count <= MONITOR_TRANSFER_BYTES);
  assert(offset + count <= ram.size() && offset % MONITOR_WIDTH + count <= MONITOR_WIDTH);
  if (failedChunks) { --failedChunks; return false; }
  memcpy(ram.data() + offset, frame.data() + offset, count); sentBytes += count;
  return true;
}
void step() {
  const size_t before = operations;
  updateDisplayControl(); ++now;
  assert(operations - before <= 1);
}
void finish() {
  unsigned limit = 0;
  while (displayUpdatePending()) { step(); assert(++limit < 0x0200); }
}
void paint(size_t left, size_t right, size_t top, size_t bottom, uint8_t value = 0x55) {
  frame.fill(0);
  for (size_t page = top; page < bottom; ++page)
    for (size_t column = left; column < right; ++column) frame[page * MONITOR_WIDTH + column] = value;
}
void complete() { assert(requestDisplayFrame()); finish(); assert(frame == ram && displayOn); }

int main() {
  initializeDisplayControl();
  ram.fill(0xE7); displayOn = true;
  paint(31, 96, 3, 5);
  size_t before = sentBytes; complete();
  assert(sentBytes - before == MONITOR_FRAME_BYTES); // Unknown RAM requires a full frame.
  paint(7, 109, 2, 4);
  before = sentBytes; assert(requestDisplayFrame()); step();
  assert(!displayOn);
  finish(); assert(frame == ram);
  assert(sentBytes - before == 102 * 3);
  // Shorter text clears the old wide text, not just the new glyphs.
  paint(50, 60, 3, 4); before = sentBytes; complete();
  assert(sentBytes - before == 102 * 2);
  frame.fill(0); before = sentBytes; complete();
  assert(sentBytes - before == 10);
  // Animation enters normally, then moves without power cycling or trailing pixels.
  paint(4, 42, 0, 2);
  assert(requestDisplayFrame(DisplayFrame::Animation)); finish();
  assert(displayOn && frame == ram);
  before = sentBytes;
  paint(6, 44, 1, 3);
  assert(requestDisplayFrame(DisplayFrame::Animation));
  while (displayUpdatePending()) { step(); assert(displayOn); }
  assert(frame == ram && sentBytes - before == 40 * 3);
  failedChunks = 3;
  assert(requestDisplayFrame(DisplayFrame::Animation)); finish();
  assert(!displayAnimationActive());
  // First/last columns, both physical end pages, and an interrupted update.
  paint(0, 128, 0, 8); assert(requestDisplayFrame());
  for (unsigned i = 0; i < 7; ++i) step();
  paint(120, 128, 7, 8); complete();
  assert(frame == ram);
  // dark cancels partial work and cannot be undone by an older frame.
  paint(0, 128, 0, 8); assert(requestDisplayFrame()); step(); step();
  const uint8_t off[] = {0xAE}; assert(requestDisplayMode(off, sizeof(off))); finish();
  assert(!displayOn); for (unsigned i = 0; i < 80; ++i) step(); assert(!displayOn);
  paint(31, 34, 1, 2); before = sentBytes; complete();
  assert(sentBytes - before == MONITOR_FRAME_BYTES); // Mode/cancel recovery.
  failedChunks = 1; failedModes = 1;
  paint(50, 61, 2, 4); complete(); // Deferred retries preserve region/address.
  failedChunks = 3; paint(60, 80, 3, 6); assert(requestDisplayFrame()); finish();
  paint(5, 12, 2, 5); complete(); // Recovery erases any possible old content.
  for (unsigned i = 0; i < 32; ++i) {
    paint((i * 13) % 80, 90 + i % 30, i % 3, 4 + i % 4, static_cast<uint8_t>(i + 1));
    assert(requestDisplayFrame());
    for (unsigned j = 0; j < i % 5; ++j) step();
    paint((i * 7) % 50, 64 + i % 50, 1 + i % 2, 5 + i % 3, 0xA5);
    complete();
  }
  // Playback progress changes one page while the acknowledged frame stays lit.
  before = sentBytes;
  for (size_t column = 0; column < MONITOR_WIDTH; ++column)
    frame[7 * MONITOR_WIDTH + column] = 0xA5;
  assert(requestDisplayPageUpdate(7));
  while (displayUpdatePending()) { step(); assert(displayOn); }
  assert(frame == ram && sentBytes - before == MONITOR_WIDTH);
  const uint8_t dark[] = {0xAE};
  assert(requestDisplayMode(dark, sizeof(dark))); finish();
  assert(!displayOn && !requestDisplayPageUpdate(7));
  std::cout << "PASS: production partial/hidden updates, one-page visible updates, exact virtual RAM, old-text erasure, bounds, replacement, dark cancellation and deferred error recovery.\n";
}
