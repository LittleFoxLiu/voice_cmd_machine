#include <Arduino.h>
#include "diagnostics/error_manager.h"
#include <ESP_I2S.h>
#include <cassert>
#include <cstring>
#include <iostream>
#include "input/audio_capture.h"
RecordingMockSerial Serial;
unsigned long millis() { return 0; }
bool recording_binary_frame_active() { return false; }
esp_err_t i2s_channel_read(i2s_chan_handle_t handle, void *out, size_t capacity,
                         size_t *count, uint32_t timeout) {
  assert(handle!=nullptr && timeout==0);
  ++FakeI2S::readCalls; *count=0;
  if(FakeI2S::readError!=ESP_OK) return FakeI2S::readError;
  auto *bytes=static_cast<uint8_t*>(out);
  while(*count<capacity && !FakeI2S::audio.empty()) { bytes[(*count)++]=FakeI2S::audio.front();FakeI2S::audio.pop_front(); }
  return *count==capacity ? ESP_OK : ESP_ERR_TIMEOUT;
}
void frame(int32_t left,int32_t right) {
  int32_t values[]={left,right}; uint8_t bytes[sizeof(values)];std::memcpy(bytes,values,sizeof(values));
  for(uint8_t b:bytes) FakeI2S::audio.push_back(b);
}
int main() {
  assert(!audio_capture_init() && !audio_capture_is_running());
  assert(FakeI2S::endCalls==1);
  FakeI2S::beginSuccess=true;
  FakeI2S::registerError=ESP_FAIL;assert(!audio_capture_init() && audio_capture_last_error()==ESP_FAIL);
  FakeI2S::registerError=ESP_OK;assert(audio_capture_init());
  assert(FakeI2S::disableCalls==2 && FakeI2S::registerCalls==2 && FakeI2S::enableCalls==2 && FakeI2S::endWhileStopped==0);
  assert(FakeI2S::bclk==6 && FakeI2S::ws==7 && FakeI2S::dout==-1 && FakeI2S::din==5);
  assert(FakeI2S::rate==16000 && FakeI2S::bits==32 && FakeI2S::slots==2);
  assert(audio_capture_start() && FakeI2S::beginCalls==3);
  int16_t pcm[256]={}; assert(audio_capture_read(pcm,256)==0 && audio_capture_last_error()==0);
  frame(INT32_MIN,123456);frame(INT32_MAX,123456);frame(65536*1000,-2147483647);
  assert(audio_capture_read(pcm,256)==3 && pcm[0]==-32768 && pcm[1]==32767 && pcm[2]==1000);
  frame(-65536*42,999);frame(65536*43,999);
  assert(audio_capture_read(pcm,1)==1 && pcm[0]==-42);
  assert(audio_capture_read(pcm,1)==1 && pcm[0]==43);
  frame(65536*2000,0);frame(65536*3000,0);FakeI2S::triggerOverflow();
  assert(audio_capture_read(pcm,256)==0 && audio_capture_last_error()==ESP_FAIL && FakeI2S::audio.empty());
  assert(Diagnostics::statistics().last.code == ErrorCode::MicrophoneOverflow);
  frame(65536*4000,0);assert(audio_capture_read(pcm,256)==1 && pcm[0]==4000 && audio_capture_last_error()==0);
  const unsigned reads=FakeI2S::readCalls;
  assert(audio_capture_read(nullptr,256)==0 && audio_capture_read(pcm,0)==0 && FakeI2S::readCalls==reads);
  FakeI2S::readError=ESP_FAIL;assert(audio_capture_read(pcm,256)==0 && audio_capture_last_error()==ESP_FAIL);
  assert(Diagnostics::statistics().last.code == ErrorCode::MicrophoneRead);
  FakeI2S::readError=ESP_OK;FakeI2S::audio.push_back(1);assert(audio_capture_read(pcm,256)==0 && audio_capture_last_error()==ESP_FAIL);
  const auto partial = Diagnostics::statistics().last;
  assert(partial.code == ErrorCode::MicrophoneAlignment && partial.driver == ESP_FAIL);
  assert(partial.value == 1 && partial.reference == 8);
  audio_capture_stop();assert(!audio_capture_is_running() && FakeI2S::endCalls==3);
  assert(audio_capture_read(pcm,256)==0);assert(audio_capture_start());
  audio_capture_stop();
  // If the first enable fails transiently, cleanup restores RX before end().
  FakeI2S::failEnableCalls=1;
  assert(!audio_capture_init() && audio_capture_last_error()==ESP_FAIL && FakeI2S::endWhileStopped==0);
  assert(audio_capture_start());audio_capture_stop();
  // If restoration itself fails, do not leak additional channels by retrying.
  FakeI2S::failEnableCalls=2;
  assert(!audio_capture_init() && !audio_capture_is_running());
  const unsigned attempts=FakeI2S::beginCalls;
  assert(!audio_capture_start() && FakeI2S::beginCalls==attempts);
  assert(Serial.logs.back().find("reset the board")!=std::string::npos && FakeI2S::endWhileStopped==0);
  std::cout<<"PASS: INMP441 init failure/retry, pin/rate/slot config, nonblocking PCM read, signed endpoints, left channel, short reads, errors, stop/restart.\n";
}
