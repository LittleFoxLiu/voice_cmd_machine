#pragma once
#include <Adafruit_GFX.h>
#include <Wire.h>
#include <array>
#include "output/monitor.h"

constexpr uint8_t SH110X_SETPAGEADDR = 0xB0;
namespace FakeOLED {
inline bool beginSuccess = true;
inline uint8_t address = 0, rotation = 0xFF;  // Unset until setRotation() runs.
inline std::array<uint8_t, MONITOR_FRAME_BYTES> buffer = {};
}
class Adafruit_SH1106G : public Adafruit_GFX {
 public:
  Adafruit_SH1106G(uint8_t, uint8_t, RecordingMockWire *, int, uint32_t, uint32_t) {}
  bool begin(uint8_t address, bool) { FakeOLED::address = address; return FakeOLED::beginSuccess; }
  void setRotation(uint8_t value) { FakeOLED::rotation = value; }
  void clearDisplay() { FakeOLED::buffer.fill(0); }
  uint8_t *getBuffer() { return FakeOLED::buffer.data(); }
};
