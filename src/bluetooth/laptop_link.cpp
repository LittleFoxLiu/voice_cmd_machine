// ESP32 BLE server: laptop music input and compact status notifications.
#include "ble_internal.h"
#include "bluetooth/ble_config.h"
#include <Arduino.h>
#include <NimBLEDevice.h>

namespace Bluetooth {
namespace {
portMUX_TYPE musicLock = portMUX_INITIALIZER_UNLOCKED;
NimBLECharacteristic *statusCharacteristic = nullptr;
MusicSample latestMusic;
uint32_t musicAt = 0;
bool musicValid = false, laptopConnected = false, songPending = false, progressPending = false;
uint8_t pendingProgress = Config::SONG_PROGRESS_UNKNOWN;
SongInfoAssembly songAssembly;
SongInfo pendingSong, completedSong;

class ServerCallbacks : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer *, NimBLEConnInfo &) override {
    portENTER_CRITICAL(&musicLock); laptopConnected = true; portEXIT_CRITICAL(&musicLock);
    transportLaptopConnected(true);
  }
  void onDisconnect(NimBLEServer *, NimBLEConnInfo &, int) override {
    portENTER_CRITICAL(&musicLock);
    laptopConnected = false; musicValid = false; songAssembly = {};
    pendingSong = {}; songPending = true; progressPending = false;
    portEXIT_CRITICAL(&musicLock);
    transportLaptopConnected(false);
  }
} serverCallbacks;
class MusicCallbacks : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic *characteristic, NimBLEConnInfo &) override {
    const auto value = characteristic->getValue(); MusicSample sample;
    if (!parseMusicSample(value.data(), value.size(), sample)) {
      transportInvalidMusic();
      return;
    }
    portENTER_CRITICAL(&musicLock);
    latestMusic = sample; musicAt = millis(); musicValid = true;
    portEXIT_CRITICAL(&musicLock);
  }
} musicCallbacks;
class SongCallbacks : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic *characteristic, NimBLEConnInfo &) override {
    const auto value = characteristic->getValue();
    portENTER_CRITICAL(&musicLock);
    const SongInfoResult result = acceptSongInfoPacket(songAssembly, value.data(), value.size(), completedSong);
    if (result == SongInfoResult::Complete) { pendingSong = completedSong; songPending = true; progressPending = false; }
    if (result == SongInfoResult::Progress) { pendingProgress = completedSong.progressPercent; progressPending = true; }
    portEXIT_CRITICAL(&musicLock);
    // The callback stores bounded text only. Main-loop bridge dispatches the OLED command.
    if (result == SongInfoResult::Invalid) transportInvalidMusic();
  }
} songCallbacks;
} // namespace

TransportError startLaptopLink() {
  auto *server = NimBLEDevice::createServer();
  if (!server) return Init;
  server->setCallbacks(&serverCallbacks, false); server->advertiseOnDisconnect(true);
  auto *service = server->createService(Config::MUSIC_SERVICE_UUID);
  if (!service) return Heap;
  auto *input = service->createCharacteristic(Config::MUSIC_INPUT_UUID, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR, 3);
  if (!input) return Heap;
  input->setCallbacks(&musicCallbacks);
  auto *songInput = service->createCharacteristic(Config::SONG_INFO_UUID, NIMBLE_PROPERTY::WRITE,
                                                  Config::SONG_INFO_FRAME_BYTES);
  if (!songInput) return Heap;
  songInput->setCallbacks(&songCallbacks);
  statusCharacteristic = service->createCharacteristic(Config::STATUS_UUID, NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY, 8);
  if (!statusCharacteristic) return Heap;
  const uint8_t initial[8] = {Config::MUSIC_VERSION, 1, 0, 0, 0xFF, 0, 0, 0};
  statusCharacteristic->setValue(initial, sizeof(initial));
  service->start();
  NimBLEAdvertisementData advertising, response;
  advertising.setFlags(0x06); advertising.addServiceUUID(NimBLEUUID(Config::MUSIC_SERVICE_UUID)); response.setName(Config::DEVICE_NAME);
  auto *advertiser = NimBLEDevice::getAdvertising();
  advertiser->enableScanResponse(true);
  if (!advertiser->setAdvertisementData(advertising) || !advertiser->setScanResponseData(response) ||
      !advertiser->start()) return Init;
  return Ok;
}
void resetLaptopLink() {
  statusCharacteristic = nullptr;
  portENTER_CRITICAL(&musicLock);
  laptopConnected = false; musicValid = false; songPending = progressPending = false; pendingSong = {};
  songAssembly = {};
  portEXIT_CRITICAL(&musicLock);
  transportLaptopConnected(false);
}
bool latestLaptopMusic(MusicSample &sample, uint32_t &at) {
  portENTER_CRITICAL(&musicLock);
  sample = latestMusic; at = musicAt;
  const bool freshSource = laptopConnected && musicValid;
  portEXIT_CRITICAL(&musicLock);
  return freshSource;
}
bool takeLaptopSong(SongInfo &song) {
  portENTER_CRITICAL(&musicLock);
  const bool ready = songPending;
  if (ready) { song = pendingSong; songPending = false; }
  portEXIT_CRITICAL(&musicLock);
  return ready;
}
bool takeLaptopSongProgress(uint8_t &percent) {
  portENTER_CRITICAL(&musicLock);
  const bool ready = progressPending;
  if (ready) { percent = pendingProgress; progressPending = false; }
  portEXIT_CRITICAL(&musicLock);
  return ready;
}
void laptopPublishStatus(uint8_t *bytes, size_t count, bool connected) {
  if (!statusCharacteristic) return;
  statusCharacteristic->setValue(bytes, count);
  if (connected) statusCharacteristic->notify();
}
} // namespace Bluetooth
