// Radio/GATT work is confined to this worker. Callbacks only copy bounded data.
#include "bluetooth/ble_transport.h"
#include "bluetooth/ble_config.h"
#include <Arduino.h>
#include <NimBLEDevice.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>
#include <aes/esp_aes.h>
#include <string.h>
#include <strings.h>
#include <esp_log.h>
#include <esp_heap_caps.h>
namespace Bluetooth {
namespace {
// Established reference-protocol key; use the SDK AES implementation unchanged.
constexpr uint8_t PROTOCOL_KEY[0x10] = {0x32,0x67,0x2F,0x79,0x74,0xAD,0x43,0x45,0x1D,0x9C,0x6C,0x89,0x4A,0x0E,0x87,0x64};
constexpr TickType_t YIELD_TICKS = pdMS_TO_TICKS(5) ? pdMS_TO_TICKS(5) : 1;
enum Error : uint8_t { Ok, Heap, Init, Worker, Scan, Connect, Discovery, Write, Acknowledgement, Crypto, Cancelled };
struct RawReply { uint8_t bytes[0x10]; };
portMUX_TYPE stateLock = portMUX_INITIALIZER_UNLOCKED;
TransportStatus status;
CommandJob queued;
bool hasJob = false, found = false, musicValid = false;
uint32_t generation = 0, musicAt = 0;
MusicSample latestMusic;
NimBLEAddress foundAddress;
NimBLEClient *light = nullptr;
NimBLEScan *scanner = nullptr;
NimBLECharacteristic *statusCharacteristic = nullptr;
NimBLERemoteCharacteristic *control = nullptr, *palette = nullptr, *rhythm = nullptr, *feedback = nullptr;
QueueHandle_t replies = nullptr;
TaskHandle_t workerHandle = nullptr;
esp_aes_context encryptContext, decryptContext;
bool feedbackReady = false;

void error(uint8_t code) { portENTER_CRITICAL(&stateLock); status.lastError = code; ++status.failures; portEXIT_CRITICAL(&stateLock); }
void connected(bool value) { portENTER_CRITICAL(&stateLock); status.lightConnected = value; portEXIT_CRITICAL(&stateLock); }
bool current(const CommandJob &job) {
  portENTER_CRITICAL(&stateLock); const bool same = generation == job.generation; portEXIT_CRITICAL(&stateLock);
  return same && millis() - job.confirmedAt <= Config::COMMAND_MAX_AGE_MS && light && light->isConnected();
}
void received(NimBLERemoteCharacteristic *, uint8_t *data, size_t count, bool) {
  if (!replies || count != sizeof(RawReply)) return;
  RawReply reply; memcpy(reply.bytes, data, count); xQueueSend(replies, &reply, 0);
}
class ScanCallbacks : public NimBLEScanCallbacks {
  void onResult(const NimBLEAdvertisedDevice *device) override {
    if (strcasecmp(device->getAddress().toString().c_str(), Config::LIGHT_ADDRESS) != 0) return;
    portENTER_CRITICAL(&stateLock); foundAddress = device->getAddress(); found = true; portEXIT_CRITICAL(&stateLock);
  }
} scanCallbacks;
class ClientCallbacks : public NimBLEClientCallbacks {
  void onDisconnect(NimBLEClient *, int) override { connected(false); }
} clientCallbacks;
class ServerCallbacks : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer *, NimBLEConnInfo &) override {
    portENTER_CRITICAL(&stateLock); status.laptopConnected = true; portEXIT_CRITICAL(&stateLock);
  }
  void onDisconnect(NimBLEServer *, NimBLEConnInfo &, int) override {
    portENTER_CRITICAL(&stateLock); status.laptopConnected = false; musicValid = false; portEXIT_CRITICAL(&stateLock);
  }
} serverCallbacks;
class MusicCallbacks : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic *characteristic, NimBLEConnInfo &) override {
    const auto value = characteristic->getValue(); MusicSample sample;
    const bool valid = parseMusicSample(value.data(), value.size(), sample);
    portENTER_CRITICAL(&stateLock);
    if (valid) { latestMusic = sample; musicAt = millis(); musicValid = true; }
    else ++status.invalidMusic;
    portEXIT_CRITICAL(&stateLock);
  }
} musicCallbacks;

bool writePacket(const Packet &packet, const CommandJob *job = nullptr) {
  if (!light || !light->isConnected() || (job && !current(*job))) return false;
  NimBLERemoteCharacteristic *characteristic = packet.channel == Channel::Control ? control : packet.channel == Channel::Palette ? palette : rhythm;
  if (!characteristic || (!characteristic->canWrite() && !characteristic->canWriteNoResponse())) return false;
  if (packet.reply != Reply::None && !feedbackReady) return false;
  uint8_t wire[Config::MAX_FRAME_BYTES]; memcpy(wire, packet.bytes, packet.size);
  if (packet.encrypted && esp_aes_crypt_ecb(&encryptContext, ESP_AES_ENCRYPT, packet.bytes, wire) != 0) { error(Crypto); return false; }
  if (packet.reply != Reply::None) xQueueReset(replies);
  const uint32_t sentAt = millis();
  // Re-check after local encoding and before entering a possibly blocking GATT write.
  if (job && !current(*job)) return false;
  const bool acknowledged = packet.channel == Channel::Rhythm ? !characteristic->canWriteNoResponse() : characteristic->canWrite();
  if (!characteristic->writeValue(wire, packet.size, acknowledged)) return false;
  portENTER_CRITICAL(&stateLock); ++status.written; portEXIT_CRITICAL(&stateLock);
  const char *tag = replyTag(packet.reply);
  if (!tag) return true; // GATT delivery, not proof of optical application.
  while (millis() - sentAt < Config::ACK_TIMEOUT_MS) {
    if (job && !current(*job)) return false;
    RawReply reply;
    if (xQueueReceive(replies, &reply, 0) == pdTRUE) {
      uint8_t plain[0x10];
      if (esp_aes_crypt_ecb(&decryptContext, ESP_AES_DECRYPT, reply.bytes, plain) != 0) return false;
      for (size_t i = 0; i + 5 <= sizeof(plain); ++i) if (memcmp(plain + i, "ERROR", 5) == 0) return false;
      const size_t length = strlen(tag);
      for (size_t i = 0; i + length <= sizeof(plain); ++i) if (memcmp(plain + i, tag, length) == 0) return true;
    }
    vTaskDelay(YIELD_TICKS);
  }
  error(Acknowledgement); return false;
}
bool discover() {
  control = palette = rhythm = feedback = nullptr; feedbackReady = false;
  for (auto *service : light->getServices(true)) {
    if (!control) control = service->getCharacteristic(Config::CONTROL_UUID);
    if (!palette) palette = service->getCharacteristic(Config::PALETTE_UUID);
    if (!rhythm) rhythm = service->getCharacteristic(Config::RHYTHM_UUID);
    if (!feedback) feedback = service->getCharacteristic(Config::FEEDBACK_UUID);
    if (control && palette && rhythm && feedback) break;
  }
  if (!control || (!control->canWrite() && !control->canWriteNoResponse())) return false;
  if (feedback && feedback->canNotify()) feedbackReady = feedback->subscribe(true, received);
  // Preserve the existing application's two version probes, without blocking audio.
  if (!writePacket(versionPacket(false))) return false;
  vTaskDelay(pdMS_TO_TICKS(0xC8) ? pdMS_TO_TICKS(0xC8) : 1);
  if (!writePacket(versionPacket(true))) return false;
  return true;
}
void publishStatus(const Profile &desired, LightCommand command) {
  const auto s = transportStatus();
  uint8_t data[8] = {Config::MUSIC_VERSION, static_cast<uint8_t>((s.initialized ? 1 : 0) | (s.lightConnected ? 2 : 0) |
      (s.laptopConnected ? 4 : 0) | (desired.mode == LightMode::Music ? 8 : 0) | (desired.power ? 0x10 : 0)),
      s.lastError, s.musicLevel, static_cast<uint8_t>(command), static_cast<uint8_t>(s.written), static_cast<uint8_t>(s.written >> 8), 0};
  portENTER_CRITICAL(&stateLock); data[7] = hasJob ? 1 : 0; portEXIT_CRITICAL(&stateLock);
  statusCharacteristic->setValue(data, sizeof(data));
  if (s.laptopConnected) statusCharacteristic->notify();
}
void radioWorker(void *) {
  Profile desired; LightCommand lastCommand = LightCommand::None;
  uint32_t lastAttempt = 0, lastMusic = 0, lastStatus = 0;
  bool attempted = false, sentSilence = true;
  for (;;) {
    if (!light->isConnected()) {
      connected(false);
      NimBLEAddress address; bool target;
      portENTER_CRITICAL(&stateLock); target = found; address = foundAddress; found = false; portEXIT_CRITICAL(&stateLock);
      if (target) {
        scanner->stop();
        if (light->connect(address) && discover()) {
          connected(true); portENTER_CRITICAL(&stateLock); status.lastError = Ok; portEXIT_CRITICAL(&stateLock);
        } else { error(light->isConnected() ? Discovery : Connect); light->disconnect(); }
        lastAttempt = millis(); attempted = true;
      } else if (!scanner->isScanning() && (!attempted || millis() - lastAttempt >= Config::CONNECT_RETRY_MS)) {
        if (!scanner->start(Config::SCAN_TIME_MS)) error(Scan);
        lastAttempt = millis(); attempted = true;
      }
    } else {
      CommandJob job; bool execute = false;
      portENTER_CRITICAL(&stateLock);
      if (hasJob) { job = queued; hasJob = false; execute = true; }
      portEXIT_CRITICAL(&stateLock);
      if (execute && current(job)) {
        Plan plan;
        bool valid = makePlan(job.command, desired, plan);
        for (size_t i = 0; valid && i < plan.count; ++i) {
          const auto &packet = plan.packets[i];
          if ((packet.channel == Channel::Palette && !palette) || (packet.channel == Channel::Rhythm && !rhythm) ||
              (packet.reply != Reply::None && !feedbackReady)) valid = false;
        }
        if (valid) {
          desired = plan.desired; // Last intended state; no remote-state readback is claimed.
          for (size_t i = 0; i < plan.count; ++i) {
            if (!current(job) || !writePacket(plan.packets[i], &job)) { valid = false; break; }
          }
        }
        if (valid) { lastCommand = job.command; sentSilence = true; }
        else error(current(job) ? Write : Cancelled);
      }
      MusicSample sample; uint32_t at; bool fresh, pending;
      portENTER_CRITICAL(&stateLock); sample = latestMusic; at = musicAt;
      fresh = musicValid && status.laptopConnected; pending = hasJob; portEXIT_CRITICAL(&stateLock);
      fresh = fresh && millis() - at <= Config::MUSIC_MAX_AGE_MS;
      // A generation change invalidates old jobs; latest music is never queued.
      if (desired.power && desired.mode == LightMode::Music && !pending && millis() - lastMusic >= Config::MUSIC_INTERVAL_MS) {
        if (fresh || !sentSilence) {
          const uint8_t level = fresh ? sample.level : 0;
          if (writePacket(rhythmPacket(fresh ? sample.mode : desired.musicMode, level))) {
            portENTER_CRITICAL(&stateLock); status.musicLevel = level; portEXIT_CRITICAL(&stateLock);
          } else error(Write);
          sentSilence = !fresh; lastMusic = millis();
        }
      }
    }
    if (millis() - lastStatus >= 0xFA) { publishStatus(desired, lastCommand); lastStatus = millis(); }
    vTaskDelay(YIELD_TICKS);
  }
}
} // namespace
TransportStatus transportStatus() { portENTER_CRITICAL(&stateLock); auto copy = status; portEXIT_CRITICAL(&stateLock); return copy; }
void invalidateTransport(uint32_t next) {
  portENTER_CRITICAL(&stateLock); generation = next; hasJob = false; portEXIT_CRITICAL(&stateLock);
}
bool publishCommand(const CommandJob &job) {
  portENTER_CRITICAL(&stateLock);
  const bool accept = status.initialized && status.lightConnected && !hasJob && generation == job.generation;
  if (accept) { queued = job; hasJob = true; }
  portEXIT_CRITICAL(&stateLock); return accept;
}
bool startTransport() {
  if (transportStatus().initialized) return true;
  // The C3 controller can assert inside init on allocation failure. Check
  // internal RAM and room for its contiguous 0x7C00-byte allocation first.
  constexpr size_t MIN_INTERNAL_FREE = 0x18000;  // 96 KiB including host and I2S headroom.
  constexpr size_t MIN_INTERNAL_BLOCK = 0x8000;
  constexpr uint32_t RAM_CAPS = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
  if (heap_caps_get_free_size(RAM_CAPS) < MIN_INTERNAL_FREE ||
      heap_caps_get_largest_free_block(RAM_CAPS) < MIN_INTERNAL_BLOCK) {
    error(Heap);
    return false;
  }
  bool stackStarted = false;
  auto fail = [&](uint8_t code) {
    error(code);
    if (stackStarted) NimBLEDevice::deinit(true);
    if (replies) { vQueueDelete(replies); replies = nullptr; }
    esp_aes_free(&encryptContext); esp_aes_free(&decryptContext);
    light = nullptr; scanner = nullptr; statusCharacteristic = nullptr;
    portENTER_CRITICAL(&stateLock); status.initialized = status.lightConnected = status.laptopConnected = false; portEXIT_CRITICAL(&stateLock);
    return false;
  };
  replies = xQueueCreate(0x08, sizeof(RawReply));
  if (!replies) { error(Heap); return false; }
  esp_aes_init(&encryptContext); esp_aes_init(&decryptContext);
  if (esp_aes_setkey(&encryptContext, PROTOCOL_KEY, 0x80) != 0 ||
      esp_aes_setkey(&decryptContext, PROTOCOL_KEY, 0x80) != 0) return fail(Crypto);
  if (!NimBLEDevice::init(Config::DEVICE_NAME)) return fail(Init);
  stackStarted = true;
  esp_log_level_set("NimBLE", ESP_LOG_NONE);
  NimBLEDevice::setMTU(0x17);
  auto *server = NimBLEDevice::createServer();
  if (!server) return fail(Init);
  server->setCallbacks(&serverCallbacks, false); server->advertiseOnDisconnect(true);
  auto *service = server->createService(Config::MUSIC_SERVICE_UUID);
  if (!service) return fail(Heap);
  auto *input = service->createCharacteristic(Config::MUSIC_INPUT_UUID, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR, 3);
  if (!input) return fail(Heap);
  input->setCallbacks(&musicCallbacks);
  statusCharacteristic = service->createCharacteristic(Config::STATUS_UUID, NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY, 8);
  if (!statusCharacteristic) return fail(Heap);
  const uint8_t initial[8] = {Config::MUSIC_VERSION, 1, 0, 0, 0xFF, 0, 0, 0}; statusCharacteristic->setValue(initial, sizeof(initial));
  service->start();
  NimBLEAdvertisementData advertising, response;
  advertising.setFlags(0x06); advertising.addServiceUUID(NimBLEUUID(Config::MUSIC_SERVICE_UUID)); response.setName(Config::DEVICE_NAME);
  auto *advertiser = NimBLEDevice::getAdvertising();
  advertiser->enableScanResponse(true);
  if (!advertiser->setAdvertisementData(advertising) || !advertiser->setScanResponseData(response) ||
      !advertiser->start()) return fail(Init);
  light = NimBLEDevice::createClient();
  if (!light) return fail(Heap);
  light->setClientCallbacks(&clientCallbacks, false); light->setConnectTimeout(Config::CONNECT_TIMEOUT_MS); light->setConnectRetries(0);
  light->setConnectionParams(0x0C, 0x10, 0, 0x0190);
  scanner = NimBLEDevice::getScan(); scanner->setScanCallbacks(&scanCallbacks); scanner->setActiveScan(false);
  scanner->setInterval(0xA0); scanner->setWindow(0x30); scanner->setMaxResults(0);
  if (xTaskCreate(radioWorker, "ble-light", Config::WORKER_STACK_BYTES, nullptr, 1, &workerHandle) != pdPASS) return fail(Worker);
  portENTER_CRITICAL(&stateLock); status.initialized = true; portEXIT_CRITICAL(&stateLock);
  return true;
}
} // namespace Bluetooth
