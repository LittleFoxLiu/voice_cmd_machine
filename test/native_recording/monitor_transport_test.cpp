#include <Arduino.h>
#include "diagnostics/error_manager.h"
#include <Adafruit_SH110X.h>
#include <Wire.h>
#include <cassert>
#include <iostream>
#include "output/monitor.h"

RecordingMockSerial Serial;
RecordingMockWire Wire;
unsigned long now = 0;
unsigned long millis() { return now; }
void delay(unsigned long duration) { now += duration; }
bool recording_binary_frame_active() { return false; }

int main() {
  const uint8_t off[] = {0xAE};
  assert(getDisplayBuffer() == nullptr);
  assert(getDisplayGraphics() == nullptr);
  assert(!sendDisplayCommands(off, sizeof(off)) && !writeDisplayBufferChunk(0, 16));
  Wire.beginSuccess = false; assert(!initializeDisplay());
  Wire.beginSuccess = true; FakeOLED::beginSuccess = false; assert(!initializeDisplay());
  FakeOLED::beginSuccess = true; assert(initializeDisplay());
  assert(getDisplayGraphics() != nullptr && FakeOLED::rotation == 0x00);
  assert(Wire.sda == 3 && Wire.scl == 4 && Wire.frequency == DisplayConfig::I2C_FREQUENCY && FakeOLED::address == 0x3C);

  assert(getDisplayBuffer() == FakeOLED::buffer.data());

  for (size_t i = 0; i < FakeOLED::buffer.size(); ++i) FakeOLED::buffer[i] = static_cast<uint8_t>(i * 17);
  for (size_t offset = 0; offset < MONITOR_FRAME_BYTES; offset += MONITOR_TRANSFER_BYTES) {
    const size_t before = Wire.transactions.size();
    assert(writeDisplayBufferChunk(offset, MONITOR_TRANSFER_BYTES));
    assert(Wire.transactions.size() == before + 2);  // Address plus one bounded payload.
    const auto &address = Wire.transactions[before];
    const auto &data = Wire.transactions[before + 1];
    const uint8_t column = static_cast<uint8_t>(offset % MONITOR_WIDTH + 2);
    const std::vector<uint8_t> expected = {0x00, static_cast<uint8_t>(0xB0 + offset / MONITOR_WIDTH),
                                         static_cast<uint8_t>(0x10 | (column >> 4)),
                                         static_cast<uint8_t>(column & 0x0F)};
    assert(address.address == 0x3C && address.bytes == expected);
    assert(data.address == 0x3C && data.bytes.size() == 17 && data.bytes[0] == 0x40);
    for (size_t i = 0; i < MONITOR_TRANSFER_BYTES; ++i) assert(data.bytes[i + 1] == FakeOLED::buffer[offset + i]);
  }

  const size_t beforeInvalid = Wire.transactions.size();
  assert(!writeDisplayBufferChunk(0, 0) && !writeDisplayBufferChunk(0, 17));
  assert(!writeDisplayBufferChunk(MONITOR_FRAME_BYTES, 1) && !writeDisplayBufferChunk(127, 2));
  assert(!writeDisplayBufferChunk(MONITOR_FRAME_BYTES - 1, 2));
  const uint8_t oversized[17] = {};
  assert(!sendDisplayCommands(nullptr, 1) && !sendDisplayCommands(off, 0));
  assert(!sendDisplayCommands(oversized, sizeof(oversized)) && Wire.transactions.size() == beforeInvalid);

  Wire.errors.push_back(5);
  size_t before = Wire.transactions.size();
  assert(!writeDisplayBufferChunk(144, 16) && Wire.transactions.size() == before + 1);
  const auto nack = Diagnostics::statistics().last;
  assert(nack.code == ErrorCode::DisplayTransfer && nack.driver == 5 && nack.value == nack.reference);
  assert(writeDisplayBufferChunk(144, 16));
  assert(Wire.transactions[before].bytes == Wire.transactions[before + 1].bytes);

  Wire.errors.push_back(0); Wire.errors.push_back(5);
  before = Wire.transactions.size(); assert(!writeDisplayBufferChunk(144, 16));
  assert(Wire.transactions.size() == before + 2 && writeDisplayBufferChunk(144, 16));
  assert(Wire.transactions[before].bytes == Wire.transactions[before + 2].bytes);

  // A short queued data write fails; retry re-addresses the same chunk.
  Wire.writeLimit = 7; before = Wire.transactions.size();
  assert(!writeDisplayBufferChunk(144, 16));
  const auto shortWrite = Diagnostics::statistics().last;
  assert(shortWrite.code == ErrorCode::DisplayShortWrite);
  assert(shortWrite.driver == 0 && shortWrite.value < shortWrite.reference);
  Wire.writeLimit = 0xFFFFFFFF; assert(writeDisplayBufferChunk(144, 16));
  assert(Wire.transactions[before].bytes == Wire.transactions[before + 2].bytes);
  assert(sendDisplayCommands(off, sizeof(off)));
  assert(Wire.transactions.back().bytes == std::vector<uint8_t>({0x00, 0xAE}));
  std::cout << "PASS: SH1106 bounded transport, native orientation setup, every page/column address, framebuffer bytes, input bounds, and explicit re-addressing after failed/partial transfers.\n";
}
