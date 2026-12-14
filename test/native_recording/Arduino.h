#pragma once
#include <stdint.h>
#include <stddef.h>
#include <cstdarg>
#include <cstdio>
#include <cassert>
#include <deque>
#include <string>
#include <vector>
unsigned long millis();
void delay(unsigned long duration);
bool recording_binary_frame_active();
struct RecordingMockSerial {
  std::deque<unsigned char> input;
  std::vector<uint8_t> output;
  std::vector<std::string> logs;
  int writable = 9;
  size_t writeLimit = 7;
  unsigned long baud = 0;
  void begin(unsigned long value) { baud = value; }
  int available() { return static_cast<int>(input.size()); }
  int availableForWrite() { return writable; }
  int read() { if (input.empty()) return -1; int b=input.front(); input.pop_front(); return b; }
  size_t write(const uint8_t *data, size_t count) {
    const size_t n = count < writeLimit ? count : writeLimit;
    output.insert(output.end(),data,data+n); return n;
  }
  void println(const char *text) { assert(!recording_binary_frame_active()); logs.emplace_back(text); }
  void printf(const char *format, ...) {
    assert(!recording_binary_frame_active());
    char text[512]; va_list args; va_start(args,format); vsnprintf(text,sizeof(text),format,args); va_end(args); logs.emplace_back(text);
  }
};
extern RecordingMockSerial Serial;

#ifndef LOW
#define LOW 0
#define HIGH 1
#endif
void digitalWrite(uint8_t pin, uint8_t level);

#ifndef IRAM_ATTR
#define IRAM_ATTR
#endif

#ifndef PROGMEM
#define PROGMEM
#endif
