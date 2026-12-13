#include "output/monitor.h"

#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_SH110X.h>

namespace {
constexpr uint8_t DISPLAY_SDA_PIN = 3;
constexpr uint8_t DISPLAY_SCL_PIN = 4;
constexpr uint8_t DISPLAY_WIDTH = MONITOR_WIDTH;
constexpr uint8_t DISPLAY_HEIGHT = MONITOR_HEIGHT;
constexpr uint8_t DISPLAY_ROTATION = 0x02;  // Rotate all drawing by 180 degrees.
constexpr uint32_t DISPLAY_I2C_FREQUENCY = 100000;
constexpr uint8_t DISPLAY_I2C_ADDRESS = 0x3C;
constexpr uint8_t DISPLAY_COMMAND_CONTROL = 0x00;  // Following bytes are OLED commands.
constexpr uint8_t DISPLAY_DATA_CONTROL = 0x40;     // Following bytes are pixel data.

// Four-pin SH1106 I2C display without a separate reset pin.
Adafruit_SH1106G display(DISPLAY_WIDTH, DISPLAY_HEIGHT, &Wire, -1,
                         DISPLAY_I2C_FREQUENCY, DISPLAY_I2C_FREQUENCY);
bool displayReady = false;

// One checked I2C transaction. Frame retries restart the address window,
// because retrying only a partially accepted chunk can shift later pixels.
bool sendDisplayPacket(uint8_t control, const uint8_t *data, size_t count) {
  Wire.beginTransmission(DISPLAY_I2C_ADDRESS);
  const bool controlWritten = Wire.write(control) == 1;
  const size_t written = Wire.write(data, count);
  const uint8_t error = Wire.endTransmission();
  if (controlWritten && written == count && error == 0) {
    return true;
  }
  Serial.printf("Display: I2C transfer failed (code %u, %u/%u bytes queued).\n",
                error, static_cast<unsigned>(written), static_cast<unsigned>(count));
  return false;
}

}  // namespace

bool initializeDisplay() {
  displayReady = false;
  delay(100);  // Let the OLED supply settle before sending initialization commands.
  if (!Wire.begin(DISPLAY_SDA_PIN, DISPLAY_SCL_PIN, DISPLAY_I2C_FREQUENCY)) {
    Serial.println("Display: I2C initialization failed.");
    return false;
  }
  Wire.setTimeOut(50);

  // Wire is already configured on GPIO3/GPIO4 before library initialization.
  const bool initialized = display.begin(DISPLAY_I2C_ADDRESS, false);
  if (!initialized) {
    Serial.println("Display initialization failed.");
    return false;
  }

  display.setRotation(DISPLAY_ROTATION);
  displayReady = true;
  display.clearDisplay();
  Serial.printf("SH1106 OLED at 0x%02X: initialized.\n", DISPLAY_I2C_ADDRESS);
  return true;
}

Adafruit_GFX *getDisplayGraphics() {
  return displayReady ? &display : nullptr;
}

bool sendDisplayCommands(const uint8_t *commands, size_t count) {
  if (!displayReady || commands == nullptr || count == 0) {
    return false;
  }
  for (uint8_t attempt = 0; attempt < 3; ++attempt) {
    if (sendDisplayPacket(DISPLAY_COMMAND_CONTROL, commands, count)) {
      return true;
    }
    if (attempt < 2) {
      delay(2);
    }
  }
  return false;
}

bool uploadDisplayBuffer() {
  if (!displayReady) {
    Serial.println("Display: not initialized.");
    return false;
  }

  const uint8_t *buffer = display.getBuffer();
  constexpr size_t CHUNK_BYTES = 16;
  for (uint8_t attempt = 0; attempt < 3; ++attempt) {
    bool complete = true;
    // SH1106 has 132 RAM columns. The visible 128 columns start at column 2.
    // Address and upload each SH1106 page separately.
    //0x1 set the upper nibble and 0x0 set the lower nibble. 
    //combined it set the starting column to 0000 0010.
    for (uint8_t page = 0; page < DISPLAY_HEIGHT / 8 && complete; ++page) {
      const uint8_t pageAddress[] = {
          static_cast<uint8_t>(SH110X_SETPAGEADDR + page),
          0x10, 0x02,
      };
      if (!sendDisplayPacket(DISPLAY_COMMAND_CONTROL, pageAddress, sizeof(pageAddress))) {
        complete = false;
        break;
      }
      for (size_t column = 0; column < DISPLAY_WIDTH; column += CHUNK_BYTES) {
        if (!sendDisplayPacket(DISPLAY_DATA_CONTROL, buffer + page * DISPLAY_WIDTH + column, CHUNK_BYTES)) {
          complete = false;
          break;
        }
      }
    }
    if (!complete) {
      continue;
    }

    Serial.println("Display: frame acknowledged.");
    return true;
  }

  Serial.println("Display: image transfer failed. Check wiring and controller model.");
  return false;
}
