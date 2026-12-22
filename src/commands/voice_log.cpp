// Voice trace controls and record formatting. The shared queue only moves bytes.
#include <Arduino.h>
#include <stdio.h>
#include <string.h>

#include "control/command_handler.h"
#include "output/log.h"
#include "voice/recording.h"
#include "voice/generated/voice_model_data.h"
#include "voice/voice_features.h"
#include "voice/voice_model.h"
#include "voice/voice_model_config.h"

namespace {
constexpr size_t TRACE_MESSAGE_BYTES = 0xC0;
constexpr size_t START_RECORDS = 0x04;  // Begin marker and three metadata lines.
bool collecting = false;
bool closing = false;
uint32_t received = 0, dropped = 0, initialShortWrites = 0;

void logInformation(const char *information) {
  if (!collecting || !information) return;
  ++received;
  const size_t length = strnlen(information, TRACE_MESSAGE_BYTES);
  if (!length || length == TRACE_MESSAGE_BYTES || strchr(information, '\n') ||
      strchr(information, '\r')) {
    ++dropped;
    return;
  }
  char line[SERIAL_TEXT_BYTES + 1];
  const int size = snprintf(line, sizeof(line), "LOG,%lu,%s\n",
                            static_cast<unsigned long>(received), information);
  if (size <= 0 || size >= static_cast<int>(sizeof(line)) ||
      !queueSerialText(line, SerialTextKind::Trace)) ++dropped;
}

void startVoiceLog() {
  if (recording_binary_frame_active()) return;
  if (collecting || closing) { Serial.println("LOG_ERROR,already_active"); return; }
  if (recording_is_busy()) { Serial.println("LOG_ERROR,recording_busy"); return; }
  const auto queue = serialQueueStatus();
  // Starting a trace must never erase earlier startup/status messages.
  if (SERIAL_TEXT_SLOTS - queue.pending < START_RECORDS) {
    Serial.println("LOG_ERROR,queue_full");
    return;
  }
  received = dropped = 0;
  initialShortWrites = queue.traceShortWrites;
  collecting = true;
  setSerialTraceFocus(true);
  queueSerialText("\nLOG_BEGIN,1\n", SerialTextKind::Trace);
  namespace Config = VoiceModelConfig;
  namespace Data = VoiceModelData;
  char information[TRACE_MESSAGE_BYTES];
  snprintf(information, sizeof(information), "VLOG_MODEL,%s", Data::sha256);
  logInformation(information);
  snprintf(information, sizeof(information),
      "VLOG_CONFIG,rate=%lu,step=%lu,confidence=%.6f,margin=%.6f,required=%u,single_above=%.6f,frames=%u,enabled=%u,max_age_ms=%lu,block_ms=%lu,rearm=reject",
      static_cast<unsigned long>(VoiceFeatures::SAMPLE_RATE),
      static_cast<unsigned long>(Config::INFERENCE_STEP_SAMPLES),
      Config::MIN_CONFIDENCE, Config::MIN_MARGIN, static_cast<unsigned>(Config::CONFIRMATIONS),
      Config::SINGLE_RESULT_CONFIDENCE,
      static_cast<unsigned>(VoiceFeatures::FRAME_COUNT), voice_model_is_enabled() ? 1u : 0u,
      Config::RESULT_MAX_AGE_MS, static_cast<unsigned long>(Config::COMMAND_BLOCK_MS));
  logInformation(information);
  logInformation("VLOG_HEADER,seq,ms,label,confidence,margin,confirmations,reason,end_sample,age_ms,feature_us,inference_us,new_frames,cooldown_ms,duplicate,epoch");
}

void stopVoiceLog() {
  if (!collecting) return;
  collecting = false;
  closing = true;
}

// The last trace row must finish before we can report final short-write counts.
void finishVoiceLog() {
  if (!closing) return;
  const auto queue = serialQueueStatus();
  if (queue.tracePending || queue.pending == SERIAL_TEXT_SLOTS) return;
  if (queueSerialFormat(SerialTextKind::Diagnostic,
                        "LOG_END,received=%lu,emitted=%lu,dropped=%lu,short_writes=%lu\n",
                        static_cast<unsigned long>(received),
                        static_cast<unsigned long>(received - dropped),
                        static_cast<unsigned long>(dropped),
                        static_cast<unsigned long>(queue.traceShortWrites - initialShortWrites))) {
    // FIFO ordering keeps all newly admitted messages behind the end marker.
    closing = false;
    setSerialTraceFocus(false);
  }
}

void reportVoiceLogStatus() {
  const auto queue = serialQueueStatus();
  queueSerialFormat(SerialTextKind::Diagnostic,
                    "LOG_STATUS,collecting=%u,pending=%u,received=%lu,dropped=%lu,message_drops=%lu\n",
                    collecting ? 1u : 0u, static_cast<unsigned>(queue.pending),
                    static_cast<unsigned long>(received), static_cast<unsigned long>(dropped),
                    static_cast<unsigned long>(queue.messageDrops));
}

const CommandHandler informationHandler("log", CommandTarget::Log, logInformation, finishVoiceLog);
const CommandHandler startHandler("vlog", CommandTarget::Log, startVoiceLog, finishVoiceLog);
const CommandHandler stopHandler("vstop", CommandTarget::Log, stopVoiceLog, finishVoiceLog);
const CommandHandler statusHandler("vstat", CommandTarget::Log, reportVoiceLogStatus, finishVoiceLog);
}  // namespace
