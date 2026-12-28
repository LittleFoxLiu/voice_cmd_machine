// ESP32 BLE client: light-bar discovery, encrypted GATT writes and one radio worker.
#include "ble_internal.h"
#include "diagnostics/error_manager.h"
#include "bluetooth/ble_config.h"
#include <Arduino.h>
#include <NimBLEDevice.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>
#include <aes/esp_aes.h>
#include <string.h>
#include <strings.h>

namespace Bluetooth {
namespace {
// Established reference-protocol key; use the SDK AES implementation unchanged.
constexpr uint8_t PROTOCOL_KEY[0x10] = {0x32,0x67,0x2F,0x79,0x74,0xAD,0x43,0x45,0x1D,0x9C,0x6C,0x89,0x4A,0x0E,0x87,0x64};
constexpr TickType_t YIELD_TICKS = pdMS_TO_TICKS(5) ? pdMS_TO_TICKS(5) : 1;
struct RawReply { uint8_t bytes[0x10]; };
portMUX_TYPE scanLock = portMUX_INITIALIZER_UNLOCKED;
bool found = false, feedbackReady = false, cryptoReady = false;
NimBLEAddress foundAddress;
NimBLEClient *light = nullptr;
NimBLEScan *scanner = nullptr;
NimBLERemoteCharacteristic *control = nullptr, *palette = nullptr, *rhythm = nullptr, *feedback = nullptr;
QueueHandle_t replies = nullptr;
TaskHandle_t workerHandle = nullptr;
esp_aes_context encryptContext, decryptContext;

bool current(const CommandJob &job) {
  return transportJobCurrent(job) && light && light->isConnected();
}
void received(NimBLERemoteCharacteristic *, uint8_t *data, size_t count, bool) {
  if (!replies || count != sizeof(RawReply)) return;
  RawReply reply; memcpy(reply.bytes, data, count); xQueueSend(replies, &reply, 0);
}
class ScanCallbacks : public NimBLEScanCallbacks {
  void onResult(const NimBLEAdvertisedDevice *device) override {
    if (strcasecmp(device->getAddress().toString().c_str(), Config::LIGHT_ADDRESS) != 0) return;
    portENTER_CRITICAL(&scanLock); foundAddress = device->getAddress(); found = true; portEXIT_CRITICAL(&scanLock);
  }
} scanCallbacks;
class ClientCallbacks : public NimBLEClientCallbacks {
  void onDisconnect(NimBLEClient *, int) override { transportLightConnected(false); }
} clientCallbacks;

bool writePacket(const Packet &packet, const CommandJob *job = nullptr) {
  if (!light || !light->isConnected() || (job && !current(*job))) return false;
  NimBLERemoteCharacteristic *characteristic = packet.channel == Channel::Control ? control : packet.channel == Channel::Palette ? palette : rhythm;
  if (!characteristic || (!characteristic->canWrite() && !characteristic->canWriteNoResponse())) return false;
  if (packet.reply != Reply::None && !feedbackReady) return false;
  uint8_t wire[Config::MAX_FRAME_BYTES]; memcpy(wire, packet.bytes, packet.size);
  if (packet.encrypted) {
    const int result = esp_aes_crypt_ecb(&encryptContext, ESP_AES_ENCRYPT, packet.bytes, wire);
    if (result != 0) { transportError(Crypto, result); return false; }
  }
  if (packet.reply != Reply::None) xQueueReset(replies);
  const uint32_t sentAt = millis();
  // Re-check after local encoding and before entering a possibly blocking GATT write.
  if (job && !current(*job)) return false;
  const bool acknowledged = packet.channel == Channel::Rhythm ? !characteristic->canWriteNoResponse() : characteristic->canWrite();
  if (!characteristic->writeValue(wire, packet.size, acknowledged)) return false;
  transportPacketWritten();
  const char *tag = replyTag(packet.reply);
  if (!tag) return true; // GATT delivery, not proof of optical application.
  while (millis() - sentAt < Config::ACK_TIMEOUT_MS) {
    if (job && !current(*job)) return false;
    RawReply reply;
    if (xQueueReceive(replies, &reply, 0) == pdTRUE) {
      uint8_t plain[0x10];
      const int result = esp_aes_crypt_ecb(&decryptContext, ESP_AES_DECRYPT, reply.bytes, plain);
      if (result != 0) { REPORT_ERROR(ErrorCode::BleCrypto, result); return false; }
      for (size_t i = 0; i + 5 <= sizeof(plain); ++i) {
        if (memcmp(plain + i, "ERROR", 5) == 0) { REPORT_ERROR(ErrorCode::BleRemoteError); return false; }
      }
      const size_t length = strlen(tag);
      for (size_t i = 0; i + length <= sizeof(plain); ++i) if (memcmp(plain + i, tag, length) == 0) return true;
    }
    vTaskDelay(YIELD_TICKS);
  }
  transportError(Acknowledgement, 0, millis() - sentAt);
  return false;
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
  // Preserve the reference application's two version probes without blocking audio.
  if (!writePacket(versionPacket(false))) return false;
  vTaskDelay(pdMS_TO_TICKS(0xC8) ? pdMS_TO_TICKS(0xC8) : 1);
  if (!writePacket(versionPacket(true))) return false;
  return true;
}
void radioWorker(void *) {
  Profile desired; LightCommand lastCommand = LightCommand::None;
  uint32_t lastAttempt = 0, lastMusic = 0, lastStatus = 0;
  bool attempted = false, sentSilence = true;
  for (;;) {
    if (!light->isConnected()) {
      transportLightConnected(false);
      NimBLEAddress address; bool target;
      portENTER_CRITICAL(&scanLock); target = found; address = foundAddress; found = false; portEXIT_CRITICAL(&scanLock);
      if (target) {
        scanner->stop();
        const bool connected = light->connect(address);
        if (connected && discover()) {
          transportLightConnected(true); transportLastError(Ok);
        } else {
          if (light->isConnected()) transportError(Discovery);
          else transportError(Connect, connected ? 0 : light->getLastError());
          light->disconnect();
        }
        lastAttempt = millis(); attempted = true;
      } else if (!scanner->isScanning() && (!attempted || millis() - lastAttempt >= Config::CONNECT_RETRY_MS)) {
        if (!scanner->start(Config::SCAN_TIME_MS)) transportError(Scan);
        lastAttempt = millis(); attempted = true;
      }
    } else {
      CommandJob job;
      if (takeTransportCommand(job) && current(job)) {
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
        else transportError(current(job) ? Write : Cancelled);
      }
      MusicSample sample; uint32_t at;
      const bool available = transportMusicSample(sample, at);
      const bool fresh = available && millis() - at <= Config::MUSIC_MAX_AGE_MS;
      // A generation change invalidates old jobs; latest music is never queued.
      if (desired.power && desired.mode == LightMode::Music && !transportCommandPending() &&
          millis() - lastMusic >= Config::MUSIC_INTERVAL_MS) {
        if (fresh || !sentSilence) {
          const uint8_t level = fresh ? sample.level : 0;
          if (writePacket(rhythmPacket(fresh ? sample.mode : desired.musicMode, level))) {
            transportMusicLevel(level);
          } else transportError(Write);
          sentSilence = !fresh; lastMusic = millis();
        }
      }
    }
    if (millis() - lastStatus >= 0xFA) { transportPublishStatus(desired, lastCommand); lastStatus = millis(); }
    vTaskDelay(YIELD_TICKS);
  }
}
} // namespace

TransportError startLightBarLink(int &driver) {
  replies = xQueueCreate(0x08, sizeof(RawReply));
  if (!replies) return Heap;
  esp_aes_init(&encryptContext); esp_aes_init(&decryptContext); cryptoReady = true;
  driver = esp_aes_setkey(&encryptContext, PROTOCOL_KEY, 0x80);
  if (driver == 0) driver = esp_aes_setkey(&decryptContext, PROTOCOL_KEY, 0x80);
  if (driver != 0) return Crypto;
  light = NimBLEDevice::createClient();
  if (!light) return Heap;
  light->setClientCallbacks(&clientCallbacks, false); light->setConnectTimeout(Config::CONNECT_TIMEOUT_MS); light->setConnectRetries(0);
  light->setConnectionParams(0x0C, 0x10, 0, 0x0190);
  scanner = NimBLEDevice::getScan(); scanner->setScanCallbacks(&scanCallbacks); scanner->setActiveScan(false);
  scanner->setInterval(0xA0); scanner->setWindow(0x30); scanner->setMaxResults(0);
  const auto created = xTaskCreate(radioWorker, "ble-light", Config::WORKER_STACK_BYTES, nullptr, 1, &workerHandle);
  if (created != pdPASS) {
    driver = created;
    return Worker;
  }
  return Ok;
}
void resetLightBarLink() {
  if (replies) { vQueueDelete(replies); replies = nullptr; }
  if (cryptoReady) { esp_aes_free(&encryptContext); esp_aes_free(&decryptContext); cryptoReady = false; }
  light = nullptr; scanner = nullptr; control = palette = rhythm = feedback = nullptr;
  feedbackReady = false; workerHandle = nullptr;
  portENTER_CRITICAL(&scanLock); found = false; portEXIT_CRITICAL(&scanLock);
  transportLightConnected(false);
}
} // namespace Bluetooth
