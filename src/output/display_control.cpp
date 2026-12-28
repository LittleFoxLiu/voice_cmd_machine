#include "output/display_control.h"

#include <Arduino.h>
#include "diagnostics/error_manager.h"
#include <string.h>

#include "output/display_config.h"
#include "output/log.h"
#include "output/monitor.h"

namespace {
enum class UpdatePhase { Idle, PrepareFrame, Pixels, ShowFrame, Mode };
constexpr uint8_t HIDE_FRAME[] = {DisplayMode::POWER_OFF};
constexpr uint8_t SHOW_FRAME[] = {DisplayMode::NORMAL, DisplayMode::USE_RAM, DisplayMode::POWER_ON};
constexpr size_t MAX_MODE_COMMANDS = 0x08;
constexpr uint8_t MAX_TRANSFER_ATTEMPTS = 0x03;
constexpr unsigned long RETRY_INTERVAL_MS = 0x02;
constexpr size_t PAGE_COUNT = MONITOR_FRAME_BYTES / MONITOR_WIDTH;
struct Region {
  size_t left, right, top, bottom;  // Exclusive column/page ends, physical RAM.
  bool empty() const { return left >= right || top >= bottom; }
};
constexpr Region FULL_REGION = {0, MONITOR_WIDTH, 0, PAGE_COUNT};
constexpr Region EMPTY_REGION = {MONITOR_WIDTH, 0, PAGE_COUNT, 0};
// A conservative bound of possibly nonzero hardware RAM. Includes interrupted
// transfers until a complete frame is acknowledged. No second pixel buffer.
Region possibleContent = FULL_REGION, targetContent = FULL_REGION;
Region transferRegion = FULL_REGION;
UpdatePhase phase = UpdatePhase::Idle;
size_t frameOffset = 0;
uint8_t modeCommands[MAX_MODE_COMMANDS] = {};
size_t modeCount = 0;
uint8_t failedAttempts = 0;
unsigned long lastFailureAt = 0;
uint32_t requestedAt = 0;
bool retryPending = false;
bool animationActive = false;
bool keepVisible = false;
bool frameVisible = false;

Region combine(Region a, Region b) {
  if (a.empty()) return b;
  if (b.empty()) return a;
  return {a.left < b.left ? a.left : b.left, a.right > b.right ? a.right : b.right,
          a.top < b.top ? a.top : b.top, a.bottom > b.bottom ? a.bottom : b.bottom};
}

Region contentRegion() {
  const uint8_t *buffer = getDisplayBuffer();
  if (buffer == nullptr) return FULL_REGION;
  Region result = EMPTY_REGION;
  // Scan physical framebuffer bytes, so the global graphics rotation is already
  // reflected in the bounds. Old and new extents are both uploaded to erase text.
  for (size_t page = 0; page < PAGE_COUNT; ++page) {
    for (size_t column = 0; column < static_cast<size_t>(MONITOR_WIDTH); ++column) {
      if (buffer[page * MONITOR_WIDTH + column])
        result = combine(result, {column, column + 1, page, page + 1});
    }
  }
  return result;
}

void finishUpdate() {
  phase = UpdatePhase::Idle;
  frameOffset = modeCount = 0;
  failedAttempts = 0;
  retryPending = false;
}
}  // namespace

void initializeDisplayControl() {
  finishUpdate();
  animationActive = keepVisible = frameVisible = false;
  possibleContent = targetContent = transferRegion = FULL_REGION;
}

bool requestDisplayFrame(DisplayFrame kind) {
  if (getDisplayGraphics() == nullptr) return false;
  const bool animate = kind == DisplayFrame::Animation;
  keepVisible = animate && animationActive && phase == UpdatePhase::Idle;
  animationActive = animate;
  if (!keepVisible) frameVisible = false;
  // Commands only queue work. Scan the latest framebuffer on the scheduled
  // display pass, after microphone service; replaced requests need no scan.
  finishUpdate();
  requestedAt = millis();
  phase = UpdatePhase::PrepareFrame;
  return true;
}

bool requestDisplayPages(size_t firstPage, size_t pageCount) {
  if (getDisplayGraphics() == nullptr || firstPage >= PAGE_COUNT || pageCount == 0 ||
      pageCount > PAGE_COUNT - firstPage || phase != UpdatePhase::Idle ||
      !frameVisible || animationActive) return false;
  // Only the changed pages are sent; future full frames still clear them.
  transferRegion = {0, MONITOR_WIDTH, firstPage, firstPage + pageCount};
  targetContent = combine(targetContent, transferRegion);
  possibleContent = combine(possibleContent, transferRegion);
  frameOffset = firstPage * MONITOR_WIDTH;
  keepVisible = true;
  requestedAt = millis();
  phase = UpdatePhase::Pixels;
  return true;
}
bool requestDisplayPageUpdate(size_t page) { return requestDisplayPages(page, 1); }

bool requestDisplayMode(const uint8_t *commands, size_t count) {
  if (getDisplayGraphics() == nullptr || commands == nullptr || count == 0 ||
      count > sizeof(modeCommands)) return false;
  finishUpdate();
  animationActive = false;
  frameVisible = false;
  // Mode changes/cancellation can leave RAM unrelated to the drawn framebuffer.
  possibleContent = FULL_REGION;
  memcpy(modeCommands, commands, count);
  modeCount = count;
  requestedAt = millis();
  phase = UpdatePhase::Mode;
  return true;
}

void updateDisplayControl() {
  if (phase == UpdatePhase::Idle) return;
  if (retryPending && millis() - lastFailureAt < RETRY_INTERVAL_MS) return;
  bool succeeded = false;
  switch (phase) {
    case UpdatePhase::PrepareFrame: {
      targetContent = contentRegion();
      transferRegion = combine(possibleContent, targetContent);
      possibleContent = transferRegion;
      frameOffset = transferRegion.top * MONITOR_WIDTH + transferRegion.left;
      succeeded = keepVisible || sendDisplayCommands(HIDE_FRAME, sizeof(HIDE_FRAME));
      if (succeeded) {
        phase = transferRegion.empty() ? UpdatePhase::ShowFrame : UpdatePhase::Pixels;
      }
      break;
    }
    case UpdatePhase::Pixels: {
      const size_t remaining = transferRegion.right - frameOffset % MONITOR_WIDTH;
      const size_t count = remaining < MONITOR_TRANSFER_BYTES ? remaining : MONITOR_TRANSFER_BYTES;
      succeeded = writeDisplayBufferChunk(frameOffset, count);
      if (succeeded) {
        frameOffset += count;
        if (frameOffset % MONITOR_WIDTH == transferRegion.right % MONITOR_WIDTH) {
          const size_t nextPage = (frameOffset - 1) / MONITOR_WIDTH + 1;
          if (nextPage >= transferRegion.bottom) phase = UpdatePhase::ShowFrame;
          else frameOffset = nextPage * MONITOR_WIDTH + transferRegion.left;
        }
      }
      break;
    }
    case UpdatePhase::ShowFrame:
      succeeded = keepVisible || sendDisplayCommands(SHOW_FRAME, sizeof(SHOW_FRAME));
      if (succeeded) {
        possibleContent = targetContent;
        frameVisible = true;
        finishUpdate();
        if (!keepVisible) queueSerialText("Display: frame acknowledged.\r\n");
      }
      break;
    case UpdatePhase::Mode:
      succeeded = sendDisplayCommands(modeCommands, modeCount);
      if (succeeded) finishUpdate();
      break;
    case UpdatePhase::Idle: return;
  }
  if (succeeded) {
    failedAttempts = 0; retryPending = false;
  } else {
    lastFailureAt = millis(); retryPending = true;
    if (++failedAttempts >= MAX_TRANSFER_ATTEMPTS) {
      animationActive = false;
      finishUpdate();
      REPORT_ERROR(ErrorCode::DisplayRetries, 0, MAX_TRANSFER_ATTEMPTS, MAX_TRANSFER_ATTEMPTS);
    }
  }
}

bool displayAnimationActive() { return animationActive; }
bool displayTransferKeepsPanelOn() { return keepVisible && phase != UpdatePhase::Idle; }
uint32_t displayRequestedAt() { return requestedAt; }
bool displayUpdatePending() { return phase != UpdatePhase::Idle; }
