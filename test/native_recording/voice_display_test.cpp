#include <Arduino.h>
#include <Adafruit_GFX.h>
#include <cassert>
#include <iostream>
#include "commands.h"
#include "commands/display_voice.h"
#include "input/serial_input.h"
#include "voice/recording.h"
#include "output/led.h"
#include "output/monitor.h"
RecordingMockSerial Serial;
Adafruit_GFX screen;
unsigned long now=0;
unsigned long millis() { return now; }
unsigned pinWrites=0,uploads=0;
bool ledOn=false,displayOn=false;
const LEDHardware hardware={8,LOW,HIGH};
const LEDHardware &getLEDHardware() { return hardware; }
void digitalWrite(uint8_t pin,uint8_t level) { assert(pin==8);++pinWrites;ledOn=level==LOW; }
Adafruit_GFX *getDisplayGraphics() { return &screen; }
bool sendDisplayCommands(const uint8_t *data,size_t count) {
  for(size_t i=0;i<count;++i) { if(data[i]==0xAE) displayOn=false;if(data[i]==0xAF) displayOn=true; }
  return true;
}
bool uploadDisplayBuffer() { assert(!displayOn);++uploads;return true; }
bool recording_is_busy() { return false; }
bool recording_binary_frame_active() { return false; }
bool recording_start(const char *,uint32_t) { return false; }
void recording_stop() {}
void recording_report_status() {}
void input(const char *value) { while(*value) Serial.input.push_back(static_cast<unsigned char>(*value++));handleSerialInput(); }
int main() {
  initializeSerialInput();input("on\n");assert(ledOn && pinWrites==1);
  const unsigned before=pinWrites;
  showVoiceCommand("light_on");assert(screen.text=="light on" && displayOn && uploads==1 && pinWrites==before && ledOn);
  showVoiceCommand("light_off");assert(screen.text=="light off" && uploads==2 && pinWrites==before && ledOn);
  showVoiceCommand("brightness_mid");assert(screen.text=="brightness mid" && uploads==3 && pinWrites==before && ledOn);
  showVoiceCommand(nullptr);showVoiceCommand("");assert(uploads==3 && pinWrites==before);
  // Recording status has its own target and must not replace the LED updater.
  input("recordstatus\n");
  // Voice display remains a separate command target; normal LED updates survive.
  now=201;updateCommands();assert(!ledOn && pinWrites==before+1);
  input("off\n");assert(!ledOn && pinWrites==before+2);
  showVoiceCommand("light_on");assert(screen.text=="light on" && !ledOn && pinWrites==before+2);
  const unsigned beforeRemovedCommand = uploads;
  input("ahh\n");
  assert(Serial.logs.back() == "Unknown command." && uploads == beforeRemovedCommand);
  assert(screen.text == "light on" && !ledOn && pinWrites == before + 2);
  std::cout<<"PASS: voice labels print readable OLED phrases through the real dispatcher; null/empty ignored; no LED writes; removed command rejected; manual serial on/off and blinking remain functional.\n";
}
