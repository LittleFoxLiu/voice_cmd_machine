#pragma once
#include <Arduino.h>

struct MockI2CTransaction {
  uint8_t address = 0;
  std::vector<uint8_t> bytes;
};
struct RecordingMockWire {
  bool beginSuccess = true;
  int sda = -1, scl = -1;
  uint32_t frequency = 0;
  uint16_t timeout = 0;
  size_t writeLimit = 0xFFFFFFFF;
  MockI2CTransaction current;
  std::vector<MockI2CTransaction> transactions;
  std::deque<uint8_t> errors;
  bool begin(int dataPin, int clockPin, uint32_t hz) {
    sda = dataPin; scl = clockPin; frequency = hz; return beginSuccess;
  }
  void setTimeOut(uint16_t value) { timeout = value; }
  void beginTransmission(uint8_t address) { current = {}; current.address = address; }
  size_t write(uint8_t byte) { return write(&byte, 1); }
  size_t write(const uint8_t *data, size_t count) {
    const size_t written = count < writeLimit ? count : writeLimit;
    current.bytes.insert(current.bytes.end(), data, data + written);
    return written;
  }
  uint8_t endTransmission() {
    transactions.push_back(current);
    if (errors.empty()) return 0;
    const uint8_t error = errors.front(); errors.pop_front(); return error;
  }
};
extern RecordingMockWire Wire;
