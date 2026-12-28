#include <Arduino.h>
#include "diagnostics/error_manager.h"
#include <Adafruit_GFX.h>
#include <U8g2_for_Adafruit_GFX.h>
#include <cassert>
#include <iostream>
#include "control/commands.h"
#include "commands/voice_test.h"
#include "output/display_control.h"
#include "control/microphone_control.h"
#include "input/serial_input.h"
#include "voice/recording.h"
#include "output/led.h"
#include "output/monitor.h"

RecordingMockSerial Serial;
Adafruit_GFX screen;
unsigned long now = 0;
unsigned long millis() { return now; }
unsigned pinWrites = 0, hardwareCalls = 0, completedFrames = 0;
unsigned displayActivities = 0;
bool idleTimerArmed = false;
void setQuietDisplayTimer(bool enabled) {
  idleTimerArmed = enabled;
  if (enabled) ++displayActivities;
}
unsigned failedChunksRemaining = 0, failedModesRemaining = 0;
bool ledOn = false, displayOn = false, screenReady = true;
struct Chunk { size_t offset, count; std::string text; };
std::vector<Chunk> chunks;
const LEDHardware hardware = {8, LOW, HIGH};
const LEDHardware &getLEDHardware() { return hardware; }
void digitalWrite(uint8_t pin, uint8_t level) {
  assert(pin == 8); ++pinWrites; ledOn = level == LOW;
}
Adafruit_GFX *getDisplayGraphics() { return screenReady ? &screen : nullptr; }
const uint8_t *getDisplayBuffer() { return nullptr; }  // This legacy test mocks text, not RAM.
bool sendDisplayCommands(const uint8_t *data, size_t count) {
  ++hardwareCalls;
  if (failedModesRemaining > 0) { --failedModesRemaining; return false; }
  for (size_t i = 0; i < count; ++i) {
    if (data[i] == 0xAE) displayOn = false;
    if (data[i] == 0xAF) displayOn = true;
  }
  if (count == 3 && data[0] == 0xA6 && data[1] == 0xA4 && data[2] == 0xAF) ++completedFrames;
  return true;
}
bool writeDisplayBufferChunk(size_t offset, size_t count) {
  ++hardwareCalls;
  assert((!displayOn || displayTransferKeepsPanelOn()) && count > 0 && count <= MONITOR_TRANSFER_BYTES);
  assert(offset + count <= MONITOR_FRAME_BYTES);
  chunks.push_back({offset, count, screen.text});
  if (failedChunksRemaining > 0) { --failedChunksRemaining; return false; }
  return true;
}
bool recording_is_busy() { return false; }
bool voiceTestIsBusy() { return false; }
bool recording_binary_frame_active() { return false; }
bool recording_start(const char *, uint32_t) { return false; }
void recording_stop() {}
void recording_report_status() {}
void input(const char *value) {
  while (*value) Serial.input.push_back(static_cast<unsigned char>(*value++));
  handleSerialInput();
}
void stepDisplay() {
  const unsigned before = hardwareCalls;
  updateDisplayControl();
  assert(hardwareCalls - before <= 1);  // One bounded transport operation per pass.
  ++now;
}
void finishDisplay() {
  unsigned limit = 0;
  while (displayUpdatePending()) { stepDisplay(); assert(++limit < 512); }
}
std::string titlePixels() {
  std::string result;
  for (int y = 8; y < 24; ++y)
    for (int x = 0; x < MONITOR_WIDTH; ++x)
      result.push_back(screen.pixels[y][x] ? '1' : '0');
  return result;
}
bool litInRows(int first, int last) {
  for (int y = first; y < last; ++y)
    for (int x = 0; x < MONITOR_WIDTH; ++x)
      if (screen.pixels[y][x]) return true;
  return false;
}

int main() {
  initializeDisplayControl();
  screenReady = false;
  const uint8_t off[] = {0xAE};
  assert(!requestDisplayFrame() && !requestDisplayMode(off, sizeof(off)));
  assert(!displayUpdatePending() && hardwareCalls == 0);
  screenReady = true;
  assert(!requestDisplayMode(nullptr, 1) && !requestDisplayMode(off, 0));
  const uint8_t oversized[9] = {};
  assert(!requestDisplayMode(oversized, sizeof(oversized)));

  initializeSerialInput(); input("on\n"); assert(ledOn && pinWrites == 1);
  const unsigned beforeLED = pinWrites;
  executeCommand("voice", "light_on");
  assert(screen.text == "light on" && hardwareCalls == 0 && displayUpdatePending());
  assert(displayActivities == 1);
  finishDisplay();
  assert(displayOn && completedFrames == 1 && pinWrites == beforeLED && ledOn);
  assert(chunks.size() == MONITOR_FRAME_BYTES / MONITOR_TRANSFER_BYTES);
  for (size_t i = 0; i < chunks.size(); ++i) {
    assert(chunks[i].offset == i * MONITOR_TRANSFER_BYTES && chunks[i].text == "light on");
  }
  executeCommand("voice", "light_off"); finishDisplay();
  assert(screen.text == "light off" && displayOn && completedFrames == 2 && pinWrites == beforeLED);
  executeCommand("voice", "brightness_mid"); finishDisplay();
  assert(screen.text == "brightness mid" && completedFrames == 3 && pinWrites == beforeLED);
  assert(displayActivities == 3);
  executeCommand("voice", nullptr); executeCommand("voice", ""); executeCommand("voice");
  assert(!displayUpdatePending() && completedFrames == 3 && displayActivities == 3);

  input("recordstatus\n"); now += 256; updateCommands();
  assert(ledOn && pinWrites == beforeLED);  // Other command targets preserve the steady LED.
  input("off\n"); assert(!ledOn && pinWrites == beforeLED + 1);
  input("song Demo|Artist\n"); assert(screen.text == "[..................]" && displayUpdatePending()); finishDisplay();
  assert(screen.prints.size() == 2 && screen.prints[0].value == "NOW PLAYING");
  assert(screen.prints[0].x == MONITOR_WIDTH - 11 * 6 && screen.prints[0].y == 0);
  assert(!litInRows(8, 11) && litInRows(11, 24) && !litInRows(24, 32));  // Song title moved down 3 px.
  assert(!litInRows(32, 35) && litInRows(35, 45) && !litInRows(45, 56)); // Artist moved down 3 px.
  assert(screen.prints[1].value == "[..................]" && screen.prints[1].y == 56);
  input("song Demo|Artist\n"); assert(displayUpdatePending() && screen.text == "[..................]"); finishDisplay();
  const size_t beforeProgress = chunks.size();
  input("songprogress 50\n"); updateCommands();
  assert(displayUpdatePending() && displayTransferKeepsPanelOn());
  assert(screen.text == "[#########---------]");
  finishDisplay();
  assert(displayOn && chunks.size() == beforeProgress + MONITOR_WIDTH / MONITOR_TRANSFER_BYTES);
  for (size_t i = beforeProgress; i < chunks.size(); ++i)
    assert(chunks[i].offset >= 7 * MONITOR_WIDTH && chunks[i].offset < MONITOR_FRAME_BYTES);
  input("song This title is long|Artist\n"); finishDisplay();
  const size_t beforeMarquee = chunks.size();
  const std::string beforeTitleMotion = titlePixels();
  now += 0x0190; updateCommands();
  assert(displayUpdatePending() && displayTransferKeepsPanelOn());
  assert(titlePixels() != beforeTitleMotion);
  finishDisplay();
  assert(displayOn && chunks.size() == beforeMarquee + 2 * MONITOR_WIDTH / MONITOR_TRANSFER_BYTES);
  input("song Demo|Artist name that runs long\n"); finishDisplay();
  const size_t beforeArtistMarquee = chunks.size();
  now += 0x0190; updateCommands();
  assert(displayUpdatePending() && displayTransferKeepsPanelOn());
  finishDisplay();
  assert(chunks.size() == beforeArtistMarquee + 2 * MONITOR_WIDTH / MONITOR_TRANSFER_BYTES);
  for (size_t i = beforeArtistMarquee; i < chunks.size(); ++i)
    assert(chunks[i].offset >= 4 * MONITOR_WIDTH && chunks[i].offset < 6 * MONITOR_WIDTH);
  const unsigned beforeChinese = chineseGlyphDraws;
  input(u8"song 中文歌名|周杰倫\n"); finishDisplay();
  assert(chineseGlyphDraws >= beforeChinese + 2 && litInRows(24, 26) &&
         litInRows(35, 46) && !litInRows(46, 56));
  input(u8"song 很長很長很長很長的中文歌曲|周杰倫\n"); finishDisplay();
  const unsigned beforeChineseMotion = chineseGlyphDraws;
  const size_t beforeChineseChunks = chunks.size();
  now += 0x0190; updateCommands();
  assert(displayUpdatePending() && chineseGlyphDraws > beforeChineseMotion);
  finishDisplay();
  assert(chunks.size() == beforeChineseChunks + 3 * MONITOR_WIDTH / MONITOR_TRANSFER_BYTES);
  for (size_t i = beforeChineseChunks; i < chunks.size(); ++i)
    assert(chunks[i].offset >= MONITOR_WIDTH && chunks[i].offset < 4 * MONITOR_WIDTH);
  input("image\n"); assert(displayUpdatePending() && screen.bitmap.size() == 32); finishDisplay();

  // Cancel exactly before the old frame would turn the screen back on.
  executeCommand("voice", "light_on"); stepDisplay();  // Hide.
  for (size_t i = 0; i < MONITOR_FRAME_BYTES / MONITOR_TRANSFER_BYTES; ++i) stepDisplay();
  assert(displayUpdatePending() && !displayOn);
  const unsigned beforeCancel = completedFrames;
  input("dark\n"); stepDisplay();
  assert(!displayUpdatePending() && !displayOn && completedFrames == beforeCancel);
  for (unsigned i = 0; i < 100; ++i) stepDisplay();
  assert(!displayOn && completedFrames == beforeCancel);
  input("songprogress 80\n"); updateCommands();
  assert(!displayUpdatePending() && !displayOn);  // Progress cannot undo dark.

  // Full brightness also supersedes a partial frame without sending its tail.
  input("song Demo|Artist\n"); stepDisplay(); stepDisplay();
  const size_t beforeFull = chunks.size();
  input("full\n"); finishDisplay();
  assert(displayOn && chunks.size() == beforeFull && completedFrames == beforeCancel);

  // Replacing content restarts at offset zero rather than mixing frame tails.
  input("song Demo|Artist\n"); stepDisplay(); stepDisplay();
  const size_t replacement = chunks.size();
  executeCommand("voice", "green_light"); finishDisplay();
  assert(chunks[replacement].offset == 0 && chunks[replacement].text == "green light");
  for (size_t i = replacement; i < chunks.size(); ++i) assert(chunks[i].text == "green light");

  // The mode array is copied: callers may use temporary stack storage.
  { uint8_t temporary[] = {0xAE}; assert(requestDisplayMode(temporary, 1)); temporary[0] = 0xAF; }
  finishDisplay(); assert(!displayOn);

  // A failed chunk retries its exact offset only after a later scheduling pass.
  input("song Demo|Artist\n"); stepDisplay(); failedChunksRemaining = 1;
  stepDisplay(); const size_t afterFailure = chunks.size();
  stepDisplay(); assert(chunks.size() == afterFailure);
  stepDisplay(); assert(chunks.size() == afterFailure + 1);
  assert(chunks.back().offset == chunks[afterFailure - 1].offset);
  finishDisplay(); assert(displayOn);

  // Persistent failures terminate the job, leave the incomplete frame hidden,
  // and permit a future explicit command to recover.
  const unsigned beforeError = completedFrames;
  input("song Demo|Artist\n"); stepDisplay(); failedChunksRemaining = 3; finishDisplay();
  assert(!displayOn && completedFrames == beforeError && failedChunksRemaining == 0);
  assert(Diagnostics::statistics().last.code == ErrorCode::DisplayRetries);
  input("song Demo|Artist\n"); finishDisplay(); assert(displayOn && completedFrames == beforeError + 1);

  // Failed final power-on commands also use deferred, bounded retries.
  input("song Demo|Artist\n"); stepDisplay();
  for (size_t i = 0; i < MONITOR_FRAME_BYTES / MONITOR_TRANSFER_BYTES; ++i) stepDisplay();
  failedModesRemaining = 3; finishDisplay(); assert(!displayOn && failedModesRemaining == 0);
  input("dark\n"); finishDisplay(); assert(!displayOn);

  input("ahh\n"); assert(Diagnostics::statistics().last.code == ErrorCode::UnknownCommand);
  assert(!displayUpdatePending() && !ledOn && pinWrites == beforeLED + 1);
  // FOXZ starts through the dispatcher, then waits for each completed transfer.
  input("foxz\n");
  assert(!idleTimerArmed && displayAnimationActive() && displayUpdatePending());
  const int16_t startX = screen.bitmapX, startY = screen.bitmapY;
  assert(screen.bitmapW == 38 && screen.bitmapH == 11 && screen.bitmap.size() == 55);
  now += 100; updateCommands();
  assert(screen.bitmapX == startX && screen.bitmapY == startY);
  finishDisplay();
  assert(displayOn);
  const size_t beforeMotion = Serial.logs.size();
  const unsigned beforeMotionFrames = completedFrames;
  bool left = false, right = false, top = false, bottom = false;
  for (unsigned n = 0; n < 128; ++n) {
    const int16_t oldX = screen.bitmapX, oldY = screen.bitmapY;
    now += 100; updateCommands();
    assert(displayUpdatePending() && screen.bitmapX != oldX && screen.bitmapY != oldY);
    assert(screen.bitmapX >= 0 && screen.bitmapX + screen.bitmapW <= MONITOR_WIDTH);
    assert(screen.bitmapY >= 0 && screen.bitmapY + screen.bitmapH <= MONITOR_HEIGHT);
    left |= screen.bitmapX == 0;
    right |= screen.bitmapX + screen.bitmapW == MONITOR_WIDTH;
    top |= screen.bitmapY == 0;
    bottom |= screen.bitmapY + screen.bitmapH == MONITOR_HEIGHT;
    stepDisplay(); assert(displayOn);
    finishDisplay(); assert(displayOn);
  }
  assert(left && right && top && bottom);
  assert(Serial.logs.size() == beforeMotion && completedFrames == beforeMotionFrames);
  // A voice frame can interrupt an upload and immediately rearm the quiet timer.
  now += 100; updateCommands(); stepDisplay(); stepDisplay();
  executeCommand("voice", "red_light"); finishDisplay();
  now += 500; updateCommands();
  assert(screen.text == "red light" && idleTimerArmed && displayOn);
  assert(!displayAnimationActive() && !displayUpdatePending());
  input("foxz\n"); finishDisplay();
  now += 100; updateCommands(); stepDisplay();
  input("dark\n"); finishDisplay();
  now += 6000; updateCommands();
  assert(!displayOn && !displayAnimationActive() && !displayUpdatePending() && !idleTimerArmed);
  input("voice demo\n"); finishDisplay(); assert(displayOn && idleTimerArmed);
  // Plain on stays lit across update passes; off turns it off.
  const unsigned beforeSteady = pinWrites;
  executeCommand("on"); assert(ledOn && pinWrites == beforeSteady + 1);
  for (unsigned i = 0; i < 8; ++i) { now += 256; updateCommands(); }
  assert(ledOn && pinWrites == beforeSteady + 1);
  executeCommand("off"); assert(!ledOn && pinWrites == beforeSteady + 2);
  std::cout << "PASS: handler-dispatched OLED-only voice output and activity reset, all display commands, bounded chunks, latest-request cancellation, deferred retries/recovery, and independent manual LED behavior.\n";
}
