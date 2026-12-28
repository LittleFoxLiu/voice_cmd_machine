#include <Arduino.h>
#include "diagnostics/error_manager.h"
#include <algorithm>
#include <cassert>
#include <cstring>
#include <fstream>
#include <iostream>
#include "input/audio_capture.h"
#include "voice/recording.h"
#include "input/recording_protocol.h"
#include "input/serial_input.h"
#include "control/commands.h"
#include "commands/voice_test.h"
#include "control/microphone_control.h"
#include "control/command_handler.h"
RecordingMockSerial Serial;
unsigned long now = 1000;
unsigned long millis() { return now; }
bool microphoneReady = true;
bool voiceTestIsBusy() { return false; }
bool microphoneControlReadyForRecording() { return microphoneReady; }
std::vector<std::string> commands;
bool recordingLEDOn = false;
std::vector<std::string> argumentCalls;
namespace {
void on() { commands.emplace_back("on"); recordingLEDOn = true; }
void off() { commands.emplace_back("off"); recordingLEDOn = false; }
void hello() { commands.emplace_back("hello"); }
void receiveArguments(const char *arguments) { argumentCalls.emplace_back(arguments ? arguments : ""); }
const CommandHandler onHandler{"on",CommandTarget::LED,on};
const CommandHandler offHandler{"off",CommandTarget::LED,off};
const CommandHandler helloHandler{"hello",CommandTarget::Display,hello};
const CommandHandler argumentHandler{"argtest",CommandTarget::Display,receiveArguments};
}
unsigned recognitionPauses = 0;
void microphonePauseRecognitionForRecording() {
  assert(recording_is_busy());
  ++recognitionPauses;
}
void input(const char *value) { while (*value) Serial.input.push_back(static_cast<unsigned char>(*value++)); do { handleSerialInput(); } while (!Serial.input.empty() && !recording_binary_frame_active()); }
void pump() { unsigned loops=0; while(recording_is_busy()) { ++now; recording_poll(); assert(++loops < 100000); } }
uint32_t u32(const uint8_t *p) { return uint32_t(p[0]) | uint32_t(p[1])<<8 | uint32_t(p[2])<<16 | uint32_t(p[3])<<24; }
struct Packet { uint8_t type; uint32_t id,seq; std::vector<uint8_t> payload; };
std::vector<Packet> packets() {
  std::vector<Packet> result;
  for(size_t offset=0;offset<Serial.output.size();) {
    const uint8_t *p=Serial.output.data()+offset;
    assert(Serial.output.size()-offset>=24 && !std::memcmp(p,RecordingProtocol::MAGIC,8));
    size_t count=size_t(p[10]) | size_t(p[11])<<8;
    assert(count<=1024 && Serial.output.size()-offset>=24+count && p[8]==1);
    uint32_t state=RecordingProtocol::crc_update(RecordingProtocol::CRC_INITIAL,p+8,12);
    assert((RecordingProtocol::crc_update(state,p+24,count)^RecordingProtocol::CRC_INITIAL)==u32(p+20));
    result.push_back({p[9],u32(p+12),u32(p+16),{p+24,p+24+count}});offset+=24+count;
  }
  return result;
}
int main(int argc,char **argv) {
  initializeSerialInput(); assert(Serial.baud==115200);
  input("on\noff\r\nhello\r"); assert(commands.size()==3 && commands[0]=="on" && commands[1]=="off" && commands[2]=="hello");
  // A continuous serial backlog cannot monopolize one scheduling pass.
  const size_t beforeBacklog = commands.size();
  for (unsigned i = 0; i < 64; ++i) Serial.input.push_back(' ');
  Serial.input.push_back('o'); Serial.input.push_back('n'); Serial.input.push_back('\n');
  handleSerialInput(); assert(commands.size() == beforeBacklog && Serial.input.size() == 3);
  handleSerialInput(); assert(commands.size() == beforeBacklog + 1 && Serial.input.empty());
  // No-argument commands still work; recording arguments complete on Enter.
  input("record\n"); assert(!recording_is_busy());
  assert(Diagnostics::statistics().last.code == ErrorCode::RecordArguments);
  input("record light_on"); assert(!recording_is_busy());
  input(" 7\r\n"); assert(recording_is_busy());
  assert(recordingLEDOn && commands.back() == "on" && recognitionPauses == 1);
  const size_t beforeBusyInput = commands.size();
  input("hello\n"); assert(commands.size() == beforeBusyInput + 1 && recordingLEDOn);
  input("recordstatus\n"); assert(Serial.logs.back().find("busy") != std::string::npos);
  std::vector<int16_t> waveform(16000);
  for(size_t i=0;i<waveform.size();++i) waveform[i]=static_cast<int16_t>(static_cast<int>(i*17%60001)-30000);
  for(size_t offset=0;offset<waveform.size();) {
    const size_t n=std::min<size_t>(13,waveform.size()-offset);
    recording_process_audio(waveform.data()+offset,n);offset+=n;
    assert(recordingLEDOn == (offset < waveform.size()));
    ++now;recording_poll();
  }
  // New audio arriving during transmission must not corrupt the captured clip.
  const int16_t extra[] = {123, -456};
  recording_process_audio(extra, 2);
  // While a short-written frame is active, normal parser output must wait.
  while(!recording_binary_frame_active()) { ++now; recording_poll(); }
  const size_t commandsBefore=commands.size(); input("on\n"); assert(commands.size()==commandsBefore);
  pump(); assert(!recording_binary_frame_active());
  const auto good=packets(); assert(good.size()==34 && good.front().type==1 && good.back().type==3);
  std::string metadata(good.front().payload.begin(),good.front().payload.end());
  assert(metadata.find("\"label\":\"light_on\"")!=std::string::npos && metadata.find("\"sample_number\":7")!=std::string::npos);
  std::vector<uint8_t> pcm;
  for(size_t i=0;i<good.size();++i) {
    assert(good[i].seq==i && good[i].id==good.front().id);
    if(good[i].type==2) pcm.insert(pcm.end(),good[i].payload.begin(),good[i].payload.end());
  }
  assert(pcm.size()==32000);
  for(size_t i=0;i<waveform.size();++i) assert(static_cast<uint16_t>(waveform[i])==(uint16_t(pcm[i*2])|uint16_t(pcm[i*2+1])<<8));
  const uint32_t crc=RecordingProtocol::crc32(pcm.data(),pcm.size());
  std::string ending(good.back().payload.begin(),good.back().payload.end());
  assert(ending.find(std::to_string(crc))!=std::string::npos);
  if(argc>1) { std::ofstream out(argv[1],std::ios::binary); out.write(reinterpret_cast<const char*>(Serial.output.data()),Serial.output.size()); }
  handleSerialInput(); assert(commands.size()==commandsBefore+1);
  // Reject unsafe labels and unavailable microphones with explicit error frames.
  Serial.output.clear(); assert(!recording_start("../escape",1)); pump(); assert(packets().front().type==4);
  Serial.output.clear(); microphoneReady=false; assert(!recording_start("hello",1)); pump(); assert(packets().front().type==4); microphoneReady=true;
  // Capture failure and cancellation never emit an apparently complete sample.
  Serial.output.clear(); assert(recording_start("hello",1)); assert(recordingLEDOn); recording_capture_error(); assert(!recordingLEDOn); pump(); assert(packets().front().type==4);
  Serial.output.clear(); input("record hello 9\n"); assert(recording_is_busy()); input("stoprecord\n"); assert(!recordingLEDOn); pump(); assert(packets().front().type==4);
  // Refuse trailing junk or invalid numeric indices without starting a sample.
  input("record hello 0\nrecord hello -1\nrecord hello 4294967296\nrecord hello 1 junk\n");
  assert(!recording_is_busy());
  // Missing audio and a disconnected receiver release the recording allocation.
  Serial.output.clear(); assert(recording_start("hello",1)); now+=3000; recording_poll(); assert(!recordingLEDOn);pump(); assert(packets().front().type==4);
  assert(Diagnostics::statistics().last.code == ErrorCode::RecordingTimeout);
  Serial.output.clear(); assert(recording_start("hello",1)); recording_process_audio(waveform.data(),waveform.size()); assert(!recordingLEDOn); Serial.writable=0; recording_poll();now+=5000;recording_poll();assert(!recording_is_busy());Serial.writable=9;
  assert(Diagnostics::statistics().last.code == ErrorCode::RecordingTransfer);
  // Recording controls also work through the dispatcher without serial input.
  // Start/cancel before any PCM arrives still notifies recognition immediately.
  const unsigned beforeImmediatePause = recognitionPauses;
  Serial.output.clear(); executeCommand("record", "hello 11"); assert(recording_is_busy());
  assert(recognitionPauses == beforeImmediatePause + 1);
  executeCommand("stoprecord"); assert(recognitionPauses == beforeImmediatePause + 2);
  pump(); assert(packets().front().type==4);
  executeCommand("recordstatus"); assert(Serial.logs.back().find("ready")!=std::string::npos);
  executeCommand("record"); assert(!recording_is_busy());
  executeCommand("record", "hello 1 extra"); assert(!recording_is_busy());
  // Argument-taking commands share the same parser, with no command-name checks.
  input("argtest first second"); assert(argumentCalls.empty());
  input("\r\n"); assert(argumentCalls.size() == 1 && argumentCalls.back() == "first second");
  input(" \targtest \t third  fourth \t\r\n");
  assert(argumentCalls.size() == 2 && argumentCalls.back() == "third  fourth");
  const size_t beforeArgumentCommands = commands.size();
  input("argtest on off\n");
  assert(argumentCalls.size() == 3 && argumentCalls.back() == "on off");
  assert(commands.size() == beforeArgumentCommands);
  executeCommand("argtest", "internal arguments");
  assert(argumentCalls.size() == 4 && argumentCalls.back() == "internal arguments");
  // Partial lines wait for Enter; blank lines do not dispatch anything.
  const size_t beforePartial = commands.size();
  input("hel"); input("lo "); assert(commands.size() == beforePartial);
  input("\n"); assert(commands.size() == beforePartial + 1 && commands.back() == "hello");
  input(" \t\r\n"); assert(commands.size() == beforePartial + 1);
  // Reject the whole oversized line and recover on the following line.
  input(std::string(0x80, 'x').c_str()); input(" on\n");
  assert(Diagnostics::statistics().last.code == ErrorCode::SerialLine);
  assert(commands.size() == beforePartial + 1);
  input("hello\n"); assert(commands.size() == beforePartial + 2 && commands.back() == "hello");
  // Repeated cancellation and completion must support immediate new recordings.
  for (unsigned i = 0; i < 8; ++i) {
    Serial.output.clear();
    assert(recording_start("light_on", i + 1));
    if (i % 2 == 0) recording_stop();
    else recording_process_audio(waveform.data(), waveform.size());
    pump();
    assert(!recordingLEDOn);
    const auto frames = packets();
    assert(frames.back().type == (i % 2 == 0 ? 4 : 3));
  }
  // CRC implementation agrees with the standard IEEE test vector.
  assert(RecordingProtocol::crc32(reinterpret_cast<const uint8_t*>("123456789"),9)==0xcbf43926u);
  std::cout<<"PASS: recorder metadata, exact signed PCM, CRC/sequence, 7-byte writes, parser gating, safe labels, cancellation, failures/timeouts, real command-handler start/stop/status dispatch and existing serial commands.\n";
}
