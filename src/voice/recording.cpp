#include "voice/recording.h"

#include <Arduino.h>
#include "diagnostics/error_manager.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "control/commands.h"
#include "control/microphone_control.h"
#include "input/audio_capture.h"
#include "input/recording_protocol.h"
#include "output/log.h"

namespace {
namespace Protocol = RecordingProtocol;
enum class RecordingState { Idle, Capturing, Begin, Pcm, End, Error };
constexpr size_t MAX_LABEL_BYTES = 0x30;
constexpr size_t MAX_TX_BYTES_PER_LOOP = 0x0200;
constexpr unsigned long TX_STALL_MS = 0x1388;  // Abort after 5 s without USB progress.
constexpr unsigned long CAPTURE_TIMEOUT_MS = 0x0BB8; // 3 s to receive a 1 s clip.
RecordingState state = RecordingState::Idle;
int16_t *clip = nullptr;
size_t captured = 0;
size_t sentSamples = 0;
char label[MAX_LABEL_BYTES + 1] = {};
char errorMessage[0x80] = {};
uint32_t nextId = 0;
uint32_t recordingId = 0;
uint32_t sequence = 0;
uint32_t sampleNumber = 0;
uint32_t nextSampleNumber = 0;
uint32_t wholePcmCrc = 0;
uint8_t packet[Protocol::MAX_PACKET_BYTES];
size_t packetBytes = 0;
size_t packetSent = 0;
unsigned long lastProgress = 0;
unsigned long captureStarted = 0;
bool captureIndicatorActive = false;

void setCaptureIndicator(bool active) {
  if (captureIndicatorActive == active) return;
  executeCommand(active ? "on" : "off");
  captureIndicatorActive = active;
}

void releaseClip() {
  free(clip);
  clip = nullptr;
}

void finish() {
  setCaptureIndicator(false);
  releaseClip();
  state = RecordingState::Idle;
  packetBytes = packetSent = 0;
}
void fail(const char *message) {
  setCaptureIndicator(false);
  releaseClip();
  snprintf(errorMessage, sizeof(errorMessage), "%s", message);
  state = RecordingState::Error;
  microphonePauseRecognitionForRecording();
  packetBytes = packetSent = 0;
  lastProgress = millis();
}
bool validLabel(const char *value) {
  if (value == nullptr || value[0] < 'a' || value[0] > 'z') return false;
  size_t count = 0;
  for (; value[count] != '\0'; ++count) {
    const char c = value[count];
    if (count >= MAX_LABEL_BYTES || !((c >= 'a' && c <= 'z') ||
        (c >= '0' && c <= '9') || c == '_')) return false;
  }
  return true;
}
void queuePacket() {
  uint8_t payload[Protocol::MAX_PAYLOAD_BYTES];
  size_t bytes = 0;
  Protocol::PacketType type = Protocol::Error;
  switch (state) {
    case RecordingState::Begin: {
      type = Protocol::Begin;
      const int length = snprintf(reinterpret_cast<char *>(payload), sizeof(payload),
          "{\"label\":\"%s\",\"sample_number\":%lu,\"sample_rate\":%lu,"
          "\"sample_count\":%u,\"channels\":1,\"bits_per_sample\":16,"
          "\"byte_order\":\"little\",\"format\":\"pcm_s16le\",\"window_ms\":1000}",
          label, static_cast<unsigned long>(sampleNumber),
          static_cast<unsigned long>(AudioCaptureConfig::SAMPLE_RATE_HZ),
          static_cast<unsigned>(AudioCaptureConfig::WINDOW_SAMPLES));
      if (length < 0 || static_cast<size_t>(length) >= sizeof(payload)) {
        REPORT_ERROR(ErrorCode::RecordingMetadata);
        fail("Recording metadata is too large."); return;
      }
      bytes = static_cast<size_t>(length);
      break;
    }
    case RecordingState::Pcm: {
      type = Protocol::Pcm;
      const size_t remaining = captured - sentSamples;
      const size_t count = remaining < sizeof(payload) / 0x02 ? remaining : sizeof(payload) / 0x02;
      for (size_t i = 0; i < count; ++i) {
        Protocol::put_u16(payload + i * 0x02, static_cast<uint16_t>(clip[sentSamples + i]));
      }
      bytes = count * 0x02;
      break;
    }
    case RecordingState::End: {
      type = Protocol::End;
      const int length = snprintf(reinterpret_cast<char *>(payload), sizeof(payload),
          "{\"sample_count\":%u,\"pcm_crc32\":%lu}",
          static_cast<unsigned>(captured), static_cast<unsigned long>(wholePcmCrc));
      bytes = static_cast<size_t>(length);
      break;
    }
    case RecordingState::Error: {
      type = Protocol::Error;
      const int length = snprintf(reinterpret_cast<char *>(payload), sizeof(payload),
                                 "{\"message\":\"%s\"}", errorMessage);
      bytes = static_cast<size_t>(length);
      break;
    }
    default: return;
  }
  packetBytes = Protocol::encode_packet(type, recordingId, sequence, payload, bytes,
                                        packet, sizeof(packet));
  packetSent = 0;
  lastProgress = millis();
}
void advancePacket() {
  switch (state) {
    case RecordingState::Begin: state = RecordingState::Pcm; break;
    case RecordingState::Pcm:
      sentSamples += (packetBytes - Protocol::HEADER_BYTES) / 0x02;
      if (sentSamples == captured) {
        // END needs only the sample count and the previously calculated CRC.
        releaseClip();
        state = RecordingState::End;
      }
      break;
    case RecordingState::End:
    case RecordingState::Error: finish(); return;
    default: break;
  }
  ++sequence;
  packetBytes = packetSent = 0;
}
}

bool recording_start(const char *requestedLabel, uint32_t requestedNumber) {
  if (recording_is_busy()) {
    REPORT_ERROR(ErrorCode::RecordingBusy);
    return false;
  }
  if (++nextId == 0) ++nextId;
  recordingId = nextId;
  sequence = 0;
  if (!validLabel(requestedLabel)) {
    REPORT_ERROR(ErrorCode::RecordingLabel);
    fail("Invalid label; use lowercase letters, digits and underscores (max 48)."); return false;
  }
  if (!microphoneControlReadyForRecording()) {
    REPORT_ERROR(ErrorCode::CaptureUnavailable);
    fail("Microphone is unavailable or warming up; retry after initialization."); return false;
  }
  snprintf(label, sizeof(label), "%s", requestedLabel);
  if (requestedNumber == 0) {
    if (++nextSampleNumber == 0) ++nextSampleNumber;
    sampleNumber = nextSampleNumber;
  } else {
    sampleNumber = requestedNumber;
  }
  captured = sentSamples = 0;
  // Release the live recognition window before requesting a separate clip.
  state = RecordingState::Capturing;
  microphonePauseRecognitionForRecording();
  clip = static_cast<int16_t *>(malloc(AudioCaptureConfig::WINDOW_SAMPLES * sizeof(int16_t)));
  if (!clip) {
    REPORT_ERROR(ErrorCode::ClipAllocation, 0, AudioCaptureConfig::WINDOW_SAMPLES, sizeof(int16_t));
    fail("Insufficient heap for the recording buffer.");
    return false;
  }
  captureStarted = millis();
  setCaptureIndicator(true);
  return true;
}

void recording_stop() {
  if (recording_is_busy()) fail("Recording cancelled by stoprecord.");
}

void recording_process_audio(const int16_t *samples, size_t count) {
  if (state != RecordingState::Capturing || samples == nullptr) return;
  const size_t remaining = AudioCaptureConfig::WINDOW_SAMPLES - captured;
  const size_t copy = count < remaining ? count : remaining;
  memcpy(clip + captured, samples, copy * sizeof(int16_t));
  captured += copy;
  if (captured == AudioCaptureConfig::WINDOW_SAMPLES) {
    // Capture is complete; LED must be off before checksumming/USB transmission.
    setCaptureIndicator(false);
    // ESP32 is little-endian; per-packet serialization below is explicit too.
    wholePcmCrc = Protocol::crc32(reinterpret_cast<const uint8_t *>(clip), captured * sizeof(int16_t));
    sequence = 0;
    state = RecordingState::Begin;
    lastProgress = millis();
  }
}

void recording_poll() {
  if (state == RecordingState::Idle) return;
  if (state == RecordingState::Capturing) {
    if (millis() - captureStarted >= CAPTURE_TIMEOUT_MS) {
      REPORT_ERROR(ErrorCode::RecordingTimeout, 0, captured, AudioCaptureConfig::WINDOW_SAMPLES);
      fail("Audio capture timed out before a complete recording.");
    }
    return;
  }
  if (packetBytes == 0) queuePacket();
  if (packetBytes == 0) return;
  const int available = Serial.availableForWrite();
  if (available > 0) {
    size_t count = packetBytes - packetSent;
    if (count > static_cast<size_t>(available)) count = static_cast<size_t>(available);
    if (count > MAX_TX_BYTES_PER_LOOP) count = MAX_TX_BYTES_PER_LOOP;
    const size_t written = Serial.write(packet + packetSent, count);
    if (written > 0) {
      packetSent += written;
      lastProgress = millis();
      if (packetSent == packetBytes) advancePacket();
    }
  }
  if (recording_is_busy() && millis() - lastProgress >= TX_STALL_MS) {
    REPORT_ERROR(ErrorCode::RecordingTransfer, 0, packetSent, packetBytes);
    // Free any remaining clip even if the receiver disconnects mid-packet.
    finish();
  }
}

bool recording_is_busy() { return state != RecordingState::Idle; }
bool recording_binary_frame_active() { return packetBytes > 0 && packetSent > 0 && packetSent < packetBytes; }

void recording_report_status() {
  queueSerialFormat("Recording: %s; sample_rate=%lu; sample_count=%u; format=pcm_s16le.\n",
                recording_is_busy() ? "busy" : microphoneControlReadyForRecording() ? "ready" : "warming_up_or_unavailable",
                static_cast<unsigned long>(AudioCaptureConfig::SAMPLE_RATE_HZ),
                static_cast<unsigned>(AudioCaptureConfig::WINDOW_SAMPLES));
}
void recording_capture_error() {
  if (state == RecordingState::Capturing) {
    REPORT_ERROR(ErrorCode::RecordingAudio);
    fail("I2S read failed during recording; sample discarded.");
  }
}
