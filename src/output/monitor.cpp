#include "output/monitor.h"

#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_SSD1306.h>

#ifndef DISPLAY_USE_SH1106
#define DISPLAY_USE_SH1106 0
#endif
#if DISPLAY_USE_SH1106
#include <Adafruit_SH110X.h>
#endif

namespace {
constexpr uint8_t DISPLAY_SDA_PIN = 3;
constexpr uint8_t DISPLAY_SCL_PIN = 4;
constexpr uint8_t DISPLAY_WIDTH = MONITOR_WIDTH;
constexpr uint8_t DISPLAY_HEIGHT = MONITOR_HEIGHT;
constexpr uint32_t DISPLAY_I2C_FREQUENCY = 100000;
constexpr uint8_t DISPLAY_I2C_ADDRESS = 0x3C;

// Both supported controllers use a four-pin I2C module without a reset pin.
// Driver selection is explicit; an I2C acknowledgement does not identify the IC.
#if DISPLAY_USE_SH1106
Adafruit_SH1106G display(DISPLAY_WIDTH, DISPLAY_HEIGHT, &Wire, -1,
                         DISPLAY_I2C_FREQUENCY, DISPLAY_I2C_FREQUENCY);
constexpr const char *DISPLAY_CONTROLLER = "SH1106";
#else
Adafruit_SSD1306 display(DISPLAY_WIDTH, DISPLAY_HEIGHT, &Wire, -1,
                         DISPLAY_I2C_FREQUENCY, DISPLAY_I2C_FREQUENCY);
constexpr const char *DISPLAY_CONTROLLER = "SSD1306";
#endif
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
#if DISPLAY_USE_SH1106
  const bool initialized = display.begin(DISPLAY_I2C_ADDRESS, false);
#else
  const bool initialized = display.begin(SSD1306_SWITCHCAPVCC, DISPLAY_I2C_ADDRESS, false, false);
#endif
  if (!initialized) {
    Serial.println("Display initialization failed.");
    return false;
  }

  displayReady = true;
  display.clearDisplay();
  Serial.printf("OLED configured as %s at 0x%02X: initialized.\n",
                DISPLAY_CONTROLLER, DISPLAY_I2C_ADDRESS);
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
    if (sendDisplayPacket(0x00, commands, count)) {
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
#if DISPLAY_USE_SH1106
    // SH1106 has 132 RAM columns. The visible 128 columns start at column 2.
    // Each page must be addressed separately; SSD1306 horizontal windows do not work.
    for (uint8_t page = 0; page < DISPLAY_HEIGHT / 8 && complete; ++page) {
      const uint8_t pageAddress[] = {
          static_cast<uint8_t>(SH110X_SETPAGEADDR + page),
          0x10, 0x02,
      };
      if (!sendDisplayPacket(0x00, pageAddress, sizeof(pageAddress))) {
        complete = false;
        break;
      }
      for (size_t column = 0; column < DISPLAY_WIDTH; column += CHUNK_BYTES) {
        if (!sendDisplayPacket(0x40, buffer + page * DISPLAY_WIDTH + column, CHUNK_BYTES)) {
          complete = false;
          break;
        }
      }
    }
#else
    const uint8_t addressWindow[] = {
        SSD1306_DEACTIVATE_SCROLL,
        SSD1306_MEMORYMODE, 0x00,
        SSD1306_COLUMNADDR, 0, DISPLAY_WIDTH - 1,
        SSD1306_PAGEADDR, 0, DISPLAY_HEIGHT / 8 - 1,
    };
    if (!sendDisplayPacket(0x00, addressWindow, sizeof(addressWindow))) {
      continue;
    }
    constexpr size_t FRAME_BYTES = DISPLAY_WIDTH * DISPLAY_HEIGHT / 8;
    for (size_t offset = 0; offset < FRAME_BYTES; offset += CHUNK_BYTES) {
      if (!sendDisplayPacket(0x40, buffer + offset, CHUNK_BYTES)) {
        complete = false;
        break;
      }
    }
#endif
    if (!complete) {
      continue;
    }

    Serial.println("Display: frame acknowledged.");
    return true;
  }

  Serial.println("Display: image transfer failed. Check wiring and controller model.");
  return false;
}
