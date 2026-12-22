#include <Arduino.h>
#include <ESP_I2S.h>
#include <cassert>
#include <cmath>
#include <cstring>
#include <iostream>
#include "control/microphone_control.h"
#include "commands/voice_test.h"
#include "input/audio_capture.h"
#include "voice/recording.h"
#include "voice/voice_model.h"
RecordingMockSerial Serial;
unsigned long now=0;
unsigned long millis() { return now; }
bool busy=false;
unsigned captureErrors=0, audioResets=0, recordingPauses=0;
std::vector<int16_t> recordingSamples, inferenceSamples;
std::vector<std::string> commands;
void executeCommand(const char *value, const char *) { commands.emplace_back(value); }
bool recording_is_busy() { return busy; }
bool recording_binary_frame_active() { return false; }
void recording_process_audio(const int16_t *pcm,size_t count) { recordingSamples.insert(recordingSamples.end(),pcm,pcm+count); }
void recording_capture_error() { ++captureErrors; }
void voice_model_process_audio(const int16_t *pcm,size_t count) { inferenceSamples.insert(inferenceSamples.end(),pcm,pcm+count); }
void voice_model_reset_audio() { ++audioResets; }
void voice_model_pause_for_recording() { ++recordingPauses; }
bool voiceTestIsBusy() { return false; }
void processVoiceTestAudio(const int16_t *, size_t) { assert(false); }
void voiceTestCaptureError() {}
esp_err_t i2s_channel_read(i2s_chan_handle_t handle,void *data,size_t capacity,size_t *read,uint32_t timeout) {
  assert(handle!=nullptr && timeout==0);*read=0;
  if(FakeI2S::readError!=ESP_OK) return FakeI2S::readError;
  auto *bytes=static_cast<uint8_t*>(data);
  while(*read<capacity && !FakeI2S::audio.empty()) { bytes[(*read)++]=FakeI2S::audio.front();FakeI2S::audio.pop_front(); }
  return *read==capacity ? ESP_OK : ESP_ERR_TIMEOUT;
}
void feed(unsigned long time,int amplitude,size_t count=256,int bias=0) {
  now=time;
  for(size_t i=0;i<count;++i) {
    int32_t frame[2]={static_cast<int32_t>((bias+((i&1)?amplitude:-amplitude))*65536LL),INT32_MAX};
    uint8_t bytes[sizeof(frame)];std::memcpy(bytes,frame,sizeof(frame));
    for(uint8_t b:bytes) FakeI2S::audio.push_back(b);
  }
  handleMicrophoneControl();assert(FakeI2S::audio.empty());
}
int main() {
  // Lifecycle notification does not depend on another PCM read or mic readiness.
  busy=true; microphonePauseRecognitionForRecording(); assert(recordingPauses == 1); busy=false;
  assert(!initializeMicrophoneControl());FakeI2S::beginSuccess=true;assert(initializeMicrophoneControl());
  assert(!microphoneControlReadyForRecording());
  feed(100,12000);assert(recordingSamples.empty() && inferenceSamples.empty());
  unsigned long time=600;
  for(unsigned i=0;i<125;++i,time+=16) feed(time,i==0?200:100,256,9000);
  assert(microphoneControlReadyForRecording() && commands.empty());
  assert(Serial.logs.back().find("background peak 200.0; loud threshold 2000.0")!=std::string::npos);
  // Loud sound alone must never send a display command.
  feed(time,2000);assert(commands.empty());
  feed(time+1,2001);feed(time+2,20000);assert(commands.empty());
  feed(time+3,100);feed(time+5002,100);assert(commands.empty());
  feed(time+5003,100);assert(commands.size()==1 && commands.back()=="foxz");
  assert(recordingSamples.empty());
  const size_t previousLive = inferenceSamples.size();
  busy=true;feed(time+6000,20000);
  assert(commands.size()==1 && recordingSamples.size()==256);
  assert(inferenceSamples.size()==previousLive);
  assert(recordingSamples[0]==-20000 && recordingSamples[1]==20000);
  busy=false;
  feed(time+6001,100);
  assert(recordingSamples.size()==256 && inferenceSamples.size()==previousLive+256);
  assert(inferenceSamples[previousLive]==-100 && inferenceSamples[previousLive+1]==100);
  // A voice phrase can be recognized below the peak threshold. Waking the OLED
  // must re-arm its quiet timeout even after the idle animation has started.
  setQuietDisplayTimer(true);
  feed(time+11000,100);assert(commands.size()==1);
  feed(time+11001,100);assert(commands.size()==2 && commands.back()=="foxz");
  // Loud sound after a voice command must also leave the display alone.
  feed(time+11002,20000);assert(commands.size()==2);
  assert(recordingSamples.size()==256);
  setQuietDisplayTimer(true);  // New foreground content before the I2S error.
  const float previousPeak=getMicrophonePeak();
  feed(time+11003,6000,128);
  FakeI2S::readError=ESP_FAIL;handleMicrophoneControl();assert(captureErrors==1 && audioResets==1);
  FakeI2S::readError=ESP_OK;
  now=time+50000;handleMicrophoneControl();assert(commands.size()==2);
  feed(time+50001,100,128);assert(getMicrophonePeak()==previousPeak);
  feed(time+50002,100,128);assert(std::fabs(getMicrophonePeak()-100)<0.1f && commands.size()==2);
  feed(time+55000,100);assert(commands.size()==2);
  feed(time+55001,100);assert(commands.size()==3 && commands.back()=="foxz");
  // RX overflow must drop queued pre-gap samples and invalidate the voice window.
  int32_t stale[2]={65536*20000,0};
  const uint8_t *bytes=reinterpret_cast<const uint8_t*>(stale);
  for(size_t i=0;i<sizeof(stale);++i) FakeI2S::audio.push_back(bytes[i]);
  FakeI2S::triggerOverflow();handleMicrophoneControl();
  assert(FakeI2S::audio.empty() && audioResets==2 && captureErrors==2);
  feed(time+55002,100);assert(std::fabs(getMicrophonePeak()-100)<0.1f);
  // Neither continued silence nor a new loud/quiet cycle restarts the animation.
  feed(time+61000,100);feed(time+61001,20000);feed(time+61002,100);feed(time+67000,100);
  assert(commands.size()==3);
  setQuietDisplayTimer(true);
  setQuietDisplayTimer(false);  // Manual dark persists through noise and quiet.
  feed(time+67001,20000);feed(time+67002,100);feed(time+73000,100);
  assert(commands.size()==3);
  for (const auto &command : commands) assert(command == "foxz");
  std::cout<<"PASS: loudness never changes display content, 5s FOXZ idle and foreground timer reset, recording suppression, exclusive PCM routing, and capture-error recovery.\n";
}
