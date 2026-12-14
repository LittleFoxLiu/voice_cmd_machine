#pragma once
#include <Arduino.h>
#include <stddef.h>
using esp_err_t = int;
using i2s_chan_handle_t = void *;
constexpr esp_err_t ESP_OK = 0;
constexpr esp_err_t ESP_FAIL = -1;
constexpr esp_err_t ESP_ERR_TIMEOUT = 0x107;
struct i2s_event_data_t {};
using i2s_isr_callback_t = bool (*)(i2s_chan_handle_t, i2s_event_data_t *, void *);
struct i2s_event_callbacks_t { i2s_isr_callback_t on_recv_q_ovf = nullptr; };
constexpr int I2S_MODE_STD = 0;
constexpr int I2S_DATA_BIT_WIDTH_32BIT = 32;
constexpr int I2S_SLOT_MODE_STEREO = 2;
namespace FakeI2S {
inline bool beginSuccess = false;
inline unsigned beginCalls = 0, endCalls = 0, readCalls = 0;
inline int bclk = -1, ws = -1, dout = -1, din = -1, bits = 0, slots = 0, mode = -1;
inline uint32_t rate = 0;
inline esp_err_t readError = ESP_OK;
inline esp_err_t registerError = ESP_OK;
inline bool enabled = false;
inline unsigned disableCalls = 0, enableCalls = 0, registerCalls = 0;
inline unsigned failEnableCalls = 0, endWhileStopped = 0;
inline i2s_event_callbacks_t callbacks;
inline void *callbackContext = nullptr;
inline void triggerOverflow() {
  if (callbacks.on_recv_q_ovf) callbacks.on_recv_q_ovf(reinterpret_cast<void *>(1), nullptr, callbackContext);
}
inline std::deque<uint8_t> audio;
}
class I2SClass {
  bool active = false;
public:
  void setPins(int8_t bclk, int8_t ws, int8_t dout, int8_t din, int8_t = -1) {
    FakeI2S::bclk = bclk; FakeI2S::ws = ws; FakeI2S::dout = dout; FakeI2S::din = din;
  }
  bool begin(int mode, uint32_t rate, int bits, int slots) {
    ++FakeI2S::beginCalls; FakeI2S::mode = mode; FakeI2S::rate = rate;
    FakeI2S::bits = bits; FakeI2S::slots = slots;
    active = FakeI2S::beginSuccess; FakeI2S::enabled = active; return active;
  }
  bool end() {
    ++FakeI2S::endCalls;
    if (active && !FakeI2S::enabled) { ++FakeI2S::endWhileStopped; return false; }
    active = false; FakeI2S::enabled = false; return true;
  }
  int lastError() { return ESP_FAIL; }
  i2s_chan_handle_t rxChan() { return active ? this : nullptr; }
};
esp_err_t i2s_channel_read(i2s_chan_handle_t handle, void *data, size_t count,
                         size_t *read, uint32_t timeout);

inline esp_err_t i2s_channel_disable(i2s_chan_handle_t handle) {
  assert(handle != nullptr && FakeI2S::enabled); FakeI2S::enabled=false; ++FakeI2S::disableCalls; return ESP_OK;
}
inline esp_err_t i2s_channel_enable(i2s_chan_handle_t handle) {
  assert(handle != nullptr && !FakeI2S::enabled); ++FakeI2S::enableCalls;
  if(FakeI2S::failEnableCalls>0) { --FakeI2S::failEnableCalls; return ESP_FAIL; }
  FakeI2S::enabled=true; return ESP_OK;
}
inline esp_err_t i2s_channel_register_event_callback(i2s_chan_handle_t handle,const i2s_event_callbacks_t *callbacks,void *context) {
  assert(handle!=nullptr && !FakeI2S::enabled && callbacks!=nullptr);++FakeI2S::registerCalls;
  if(FakeI2S::registerError!=ESP_OK) return FakeI2S::registerError;
  FakeI2S::callbacks=*callbacks;FakeI2S::callbackContext=context;return ESP_OK;
}
