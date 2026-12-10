#include "output/monitor.h"

#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_SSD1306.h>

namespace {
constexpr uint8_t DISPLAY_SDA_PIN = 3;
constexpr uint8_t DISPLAY_SCL_PIN = 4;
constexpr uint8_t DISPLAY_WIDTH = 128;
constexpr uint8_t DISPLAY_HEIGHT = 64;
constexpr uint32_t DISPLAY_I2C_FREQUENCY = 100000;

// Assumes an SSD1306 controller and a four-pin I2C display (no reset pin).
// Set both clocks: the library otherwise raises the bus to 400 kHz per transfer.
Adafruit_SSD1306 display(DISPLAY_WIDTH, DISPLAY_HEIGHT, &Wire, -1,
                         DISPLAY_I2C_FREQUENCY, DISPLAY_I2C_FREQUENCY);
bool displayReady = false;
uint8_t displayAddress = 0;

bool sendDisplayCommands(const uint8_t *commands, size_t count) {
  constexpr uint8_t MAX_ATTEMPTS = 3;
  for (uint8_t attempt = 1; attempt <= MAX_ATTEMPTS; ++attempt) {
    Wire.beginTransmission(displayAddress);
    const bool controlWritten = Wire.write(static_cast<uint8_t>(0x00)) == 1;
    const size_t commandsWritten = Wire.write(commands, count);
    const uint8_t error = Wire.endTransmission();
    if (controlWritten && commandsWritten == count && error == 0) {
      return true;
    }

    Serial.printf("Display: I2C command failed (code %u, attempt %u/%u).\n",
                  error, attempt, MAX_ATTEMPTS);
    if (attempt < MAX_ATTEMPTS) {
      delay(2);
    }
  }
  return false;
}
}  // namespace

bool initializeDisplay() {
  displayReady = false;
  displayAddress = 0;
  delay(100);  // Let the OLED supply settle before sending initialization commands.
  if (!Wire.begin(DISPLAY_SDA_PIN, DISPLAY_SCL_PIN, DISPLAY_I2C_FREQUENCY)) {
    Serial.println("Display: I2C initialization failed.");
    return false;
  }
  Wire.setTimeOut(50);

  // Check both common OLED addresses instead of assuming one is wired.
  constexpr uint8_t addresses[] = {0x3C, 0x3D};
  for (uint8_t address : addresses) {
    Wire.beginTransmission(address);
    if (Wire.endTransmission() == 0) {
      displayAddress = address;
      break;
    }
  }
  if (displayAddress == 0) {
    Serial.println("Display not found at 0x3C or 0x3D. Check SDA3/SCL4 wiring.");
    return false;
  }

  // Keep the SDA/SCL pins configured above.
  if (!display.begin(SSD1306_SWITCHCAPVCC, displayAddress, false, false)) {
    Serial.println("Display initialization failed.");
    return false;
  }

  displayReady = true;
  if (!showFullBrightScreen()) {
    displayReady = false;
    return false;
  }
  Serial.printf("OLED at 0x%02X: all-pixels-on command acknowledged.\n", displayAddress);
  return true;
}

bool showFullBrightScreen() {
  if (!displayReady) {
    return false;
  }

  // Hardware all-on mode ignores display RAM, avoiding incomplete frame uploads
  // or RAM-addressing artifacts in this uniform-screen test.
  const uint8_t commands[] = {
      SSD1306_DEACTIVATE_SCROLL,
      SSD1306_NORMALDISPLAY,
      SSD1306_SETCONTRAST, 0xFF,
      SSD1306_DISPLAYALLON,
      SSD1306_DISPLAYON,
  };
  if (!sendDisplayCommands(commands, sizeof(commands))) {
    return false;
  }

  // Keep the local buffer consistent; no 1024-byte image transfer is needed.
  display.fillScreen(SSD1306_WHITE);
  return true;
}

void printHelloWorld() {
  if (!displayReady) {
    return;
  }

  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(31, 28);
  display.print("Hello World");
  display.display();

  // Drawing requires returning from hardware all-on mode to RAM display mode.
  const uint8_t commands[] = {
      SSD1306_NORMALDISPLAY,
      SSD1306_DISPLAYALLON_RESUME,
      SSD1306_DISPLAYON,
  };
  if (!sendDisplayCommands(commands, sizeof(commands))) {
    Serial.println("Display: could not enable text output.");
  }
}
