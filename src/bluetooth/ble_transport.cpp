// One NimBLE lifecycle and one shared mailbox/status for the two BLE links.
#include "bluetooth/ble_transport.h"
#include "bluetooth/ble_config.h"
#include "ble_internal.h"
#include <Arduino.h>
#include "diagnostics/error_manager.h"
#include <NimBLEDevice.h>
#include <esp_heap_caps.h>
#include <esp_log.h>

namespace Bluetooth {
namespace {
portMUX_TYPE stateLock = portMUX_INITIALIZER_UNLOCKED;
TransportStatus status;
CommandJob queued;
bool hasJob = false;
uint32_t generation = 0;
}

void transportError(TransportError code, int driver, uint32_t elapsed) {
  portENTER_CRITICAL(&stateLock);
  status.lastError = code;
  ++status.failures;
  portEXIT_CRITICAL(&stateLock);
  // Setup and radio-worker calls only. Keep the existing BLE status numbers.
  switch (code) {
    case Ok: return;
    case Heap: REPORT_ERROR(ErrorCode::BleHeap); break;
    case Init: REPORT_ERROR(ErrorCode::BleInit); break;
    case Worker: REPORT_ERROR(ErrorCode::BleWorker, driver); break;
    case Scan: REPORT_ERROR(ErrorCode::BleScan); break;
    case Connect:
      REPORT_ERROR(driver == BLE_HS_ETIMEOUT ? ErrorCode::BleConnectTimeout : ErrorCode::BleConnect, driver);
      break;
    case Discovery: REPORT_ERROR(ErrorCode::BleDiscovery); break;
    case Write: REPORT_ERROR(ErrorCode::BleWrite); break;
    case Acknowledgement:
      REPORT_ERROR(ErrorCode::BleAck, driver, elapsed, Config::ACK_TIMEOUT_MS);
      break;
    case Crypto: REPORT_ERROR(ErrorCode::BleCrypto, driver); break;
    case Cancelled: REPORT_ERROR(ErrorCode::BleCancelled); break;
  }
}
void transportLastError(TransportError code) {
  portENTER_CRITICAL(&stateLock); status.lastError = code; portEXIT_CRITICAL(&stateLock);
}
void transportLightConnected(bool connected) {
  portENTER_CRITICAL(&stateLock); status.lightConnected = connected; portEXIT_CRITICAL(&stateLock);
}
void transportLaptopConnected(bool connected) {
  portENTER_CRITICAL(&stateLock); status.laptopConnected = connected; portEXIT_CRITICAL(&stateLock);
}
void transportPacketWritten() {
  portENTER_CRITICAL(&stateLock); ++status.written; portEXIT_CRITICAL(&stateLock);
}
void transportInvalidMusic() {
  portENTER_CRITICAL(&stateLock); ++status.invalidMusic; portEXIT_CRITICAL(&stateLock);
}
void transportMusicLevel(uint8_t level) {
  portENTER_CRITICAL(&stateLock); status.musicLevel = level; portEXIT_CRITICAL(&stateLock);
}
TransportStatus transportStatus() {
  portENTER_CRITICAL(&stateLock); const auto copy = status; portEXIT_CRITICAL(&stateLock);
  return copy;
}
void invalidateTransport(uint32_t next) {
  portENTER_CRITICAL(&stateLock); generation = next; hasJob = false; portEXIT_CRITICAL(&stateLock);
}
bool publishCommand(const CommandJob &job) {
  portENTER_CRITICAL(&stateLock);
  const bool accept = status.initialized && status.lightConnected && !hasJob && generation == job.generation;
  if (accept) { queued = job; hasJob = true; }
  portEXIT_CRITICAL(&stateLock);
  return accept;
}
bool takeTransportCommand(CommandJob &job) {
  portENTER_CRITICAL(&stateLock);
  const bool available = hasJob;
  if (available) { job = queued; hasJob = false; }
  portEXIT_CRITICAL(&stateLock);
  return available;
}
bool transportCommandPending() {
  portENTER_CRITICAL(&stateLock); const bool pending = hasJob; portEXIT_CRITICAL(&stateLock);
  return pending;
}
bool transportJobCurrent(const CommandJob &job) {
  portENTER_CRITICAL(&stateLock);
  const bool same = generation == job.generation;
  portEXIT_CRITICAL(&stateLock);
  return same && millis() - job.confirmedAt <= Config::COMMAND_MAX_AGE_MS;
}
bool transportMusicSample(MusicSample &sample, uint32_t &at) {
  return latestLaptopMusic(sample, at);
}
bool takeSongInfo(SongInfo &song) { return takeLaptopSong(song); }
bool takeSongProgress(uint8_t &percent) { return takeLaptopSongProgress(percent); }
void transportPublishStatus(const Profile &desired, LightCommand command) {
  const auto s = transportStatus();
  uint8_t data[8] = {Config::MUSIC_VERSION, static_cast<uint8_t>((s.initialized ? 1 : 0) | (s.lightConnected ? 2 : 0) |
      (s.laptopConnected ? 4 : 0) | (desired.mode == LightMode::Music ? 8 : 0) | (desired.power ? 0x10 : 0)),
      s.lastError, s.musicLevel, static_cast<uint8_t>(command), static_cast<uint8_t>(s.written), static_cast<uint8_t>(s.written >> 8),
      static_cast<uint8_t>(transportCommandPending() ? 1 : 0)};
  laptopPublishStatus(data, sizeof(data), s.laptopConnected);
}
bool startTransport() {
  if (transportStatus().initialized) return true;
  // The C3 controller can assert inside init on allocation failure.
  constexpr size_t MIN_INTERNAL_FREE = 0x18000;
  constexpr size_t MIN_INTERNAL_BLOCK = 0x8000;
  constexpr uint32_t RAM_CAPS = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
  if (heap_caps_get_free_size(RAM_CAPS) < MIN_INTERNAL_FREE ||
      heap_caps_get_largest_free_block(RAM_CAPS) < MIN_INTERNAL_BLOCK) {
    transportError(Heap);
    return false;
  }
  if (!NimBLEDevice::init(Config::DEVICE_NAME)) { transportError(Init); return false; }
  esp_log_level_set("NimBLE", ESP_LOG_NONE);
  NimBLEDevice::setMTU(0x17);
  TransportError startupError = startLaptopLink();
  int driver = 0;
  if (startupError == Ok) startupError = startLightBarLink(driver);
  if (startupError != Ok) {
    transportError(startupError, driver);
    resetLightBarLink();
    resetLaptopLink();
    NimBLEDevice::deinit(true);
    portENTER_CRITICAL(&stateLock);
    status.initialized = status.lightConnected = status.laptopConnected = false;
    portEXIT_CRITICAL(&stateLock);
    return false;
  }
  portENTER_CRITICAL(&stateLock); status.initialized = true; portEXIT_CRITICAL(&stateLock);
  return true;
}
} // namespace Bluetooth
