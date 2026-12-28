#include "output/monitor.h"

#include <Arduino.h>
#include "diagnostics/error_manager.h"
#include "output/log.h"
#include <Wire.h>
#include <Adafruit_SH110X.h>

namespace {
constexpr uint8_t DISPLAY_SDA_PIN = 3;
constexpr uint8_t DISPLAY_SCL_PIN = 4;
constexpr uint8_t DISPLAY_WIDTH = MONITOR_WIDTH;
constexpr uint8_t DISPLAY_HEIGHT = MONITOR_HEIGHT;
constexpr uint8_t DISPLAY_ROTATION = 0x00;  // Native orientation for the current OLED mounting.
constexpr uint32_t DISPLAY_I2C_FREQUENCY = DisplayConfig::I2C_FREQUENCY;
constexpr uint8_t DISPLAY_I2C_ADDRESS = 0x3C;
constexpr uint8_t DISPLAY_COMMAND_CONTROL = 0x00;  // Following bytes are OLED commands.
constexpr uint8_t DISPLAY_DATA_CONTROL = 0x40;     // Following bytes are pixel data.
constexpr uint8_t DISPLAY_VISIBLE_COLUMN_OFFSET = 0x02;
constexpr uint8_t DISPLAY_COLUMN_HIGH_COMMAND = 0x10;
constexpr uint8_t DISPLAY_COLUMN_LOW_COMMAND = 0x00;
constexpr uint8_t DISPLAY_COLUMN_NIBBLE_BITS = 0x04;
constexpr uint8_t DISPLAY_COLUMN_NIBBLE_MASK = 0x0F;

// Four-pin SH1106 I2C display without a separate reset pin.
Adafruit_SH1106G display(DISPLAY_WIDTH, DISPLAY_HEIGHT, &Wire, -1,
                         DISPLAY_I2C_FREQUENCY, DISPLAY_I2C_FREQUENCY);
bool displayReady = false;

// One checked I2C transaction. Scheduling and deferred retries belong to the
// display controller; this output driver never runs a whole-frame retry loop.
bool sendDisplayPacket(uint8_t control, const uint8_t *data, size_t count) {
  Wire.beginTransmission(DISPLAY_I2C_ADDRESS);
  const bool controlWritten = Wire.write(control) == 1;
  const size_t written = Wire.write(data, count);
  const uint8_t error = Wire.endTransmission();
  if (controlWritten && written == count && error == 0) {
    return true;
  }
  const ErrorCode cause = !controlWritten ? ErrorCode::DisplayControlByte :
                          written != count ? ErrorCode::DisplayShortWrite : ErrorCode::DisplayTransfer;
  REPORT_ERROR(cause, error, written, count);
  return false;
}

}  // namespace

bool initializeDisplay() {
  displayReady = false;
  delay(100);  // Let the OLED supply settle before sending initialization commands.
  if (!Wire.begin(DISPLAY_SDA_PIN, DISPLAY_SCL_PIN, DISPLAY_I2C_FREQUENCY)) {
    REPORT_ERROR(ErrorCode::DisplayBusInit);
    Serial.println("Display: I2C initialization failed.");
    return false;
  }
  Wire.setTimeOut(50);

  // Wire is already configured on GPIO3/GPIO4 before library initialization.
  const bool initialized = display.begin(DISPLAY_I2C_ADDRESS, false);
  if (!initialized) {
    REPORT_ERROR(ErrorCode::DisplayInit);
    Serial.println("Display initialization failed.");
    return false;
  }

  display.setRotation(DISPLAY_ROTATION);
  displayReady = true;
  display.clearDisplay();
  queueSerialFormat("SH1106 OLED at 0x%02X: initialized.\n", DISPLAY_I2C_ADDRESS);
  return true;
}

Adafruit_GFX *getDisplayGraphics() {
  return displayReady ? &display : nullptr;
}

const uint8_t *getDisplayBuffer() {
  return displayReady ? display.getBuffer() : nullptr;
}


bool sendDisplayCommands(const uint8_t *commands, size_t count) {
  if (!displayReady || commands == nullptr || count == 0 ||
      count > MONITOR_TRANSFER_BYTES) return false;
  return sendDisplayPacket(DISPLAY_COMMAND_CONTROL, commands, count);
}

bool writeDisplayBufferChunk(size_t offset, size_t count) {
  if (!displayReady || count == 0 || count > MONITOR_TRANSFER_BYTES ||
      offset >= MONITOR_FRAME_BYTES || count > MONITOR_FRAME_BYTES - offset) {
    return false;
  }
  const size_t pageColumn = offset % MONITOR_WIDTH;
  if (pageColumn + count > static_cast<size_t>(MONITOR_WIDTH)) return false;

  const uint8_t page = static_cast<uint8_t>(offset / MONITOR_WIDTH);
  // SH1106 has 132 RAM columns; the visible 128 columns begin at column 2.
  const uint8_t column = static_cast<uint8_t>(pageColumn + DISPLAY_VISIBLE_COLUMN_OFFSET);
  const uint8_t pageAddress[] = {
      static_cast<uint8_t>(SH110X_SETPAGEADDR + page),
      static_cast<uint8_t>(DISPLAY_COLUMN_HIGH_COMMAND | (column >> DISPLAY_COLUMN_NIBBLE_BITS)),
      static_cast<uint8_t>(DISPLAY_COLUMN_LOW_COMMAND | (column & DISPLAY_COLUMN_NIBBLE_MASK)),
  };
  return sendDisplayPacket(DISPLAY_COMMAND_CONTROL, pageAddress, sizeof(pageAddress)) &&
         sendDisplayPacket(DISPLAY_DATA_CONTROL, display.getBuffer() + offset, count);
}
