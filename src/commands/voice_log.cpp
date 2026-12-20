// Command adapters: the output backend owns all queued log transport.
#include <stdio.h>

#include "control/command_handler.h"
#include "output/log.h"
#include "voice/generated/voice_model_data.h"
#include "voice/voice_features.h"
#include "voice/voice_model.h"
#include "voice/voice_model_config.h"

namespace {
void startVoiceLog() {
  if (!startLog()) return;
  namespace Config = VoiceModelConfig;
  namespace Data = VoiceModelData;
  char information[0xC0];
  snprintf(information, sizeof(information), "VLOG_MODEL,%s", Data::sha256);
  writeLog(information);
  snprintf(information, sizeof(information),
      "VLOG_CONFIG,rate=%lu,step=%lu,confidence=%.6f,margin=%.6f,required=%u,single_above=%.6f,frames=%u,enabled=%u,max_age_ms=%lu,block_ms=%lu,rearm=reject",
      static_cast<unsigned long>(VoiceFeatures::SAMPLE_RATE),
      static_cast<unsigned long>(Config::INFERENCE_STEP_SAMPLES),
      Config::MIN_CONFIDENCE, Config::MIN_MARGIN, Config::CONFIRMATIONS,
      Config::SINGLE_RESULT_CONFIDENCE,
      static_cast<unsigned>(VoiceFeatures::FRAME_COUNT), voice_model_is_enabled() ? 1u : 0u,
      Config::RESULT_MAX_AGE_MS, static_cast<unsigned long>(Config::COMMAND_BLOCK_MS));
  writeLog(information);
  writeLog("VLOG_HEADER,seq,ms,label,confidence,margin,confirmations,reason,end_sample,age_ms,feature_us,inference_us,new_frames,cooldown_ms,duplicate,epoch");
}
void logInformation(const char *information) { writeLog(information); }
const CommandHandler informationHandler("log", CommandTarget::Log, logInformation, updateLog);
const CommandHandler startHandler("vlog", CommandTarget::Log, startVoiceLog, updateLog);
const CommandHandler stopHandler("vstop", CommandTarget::Log, stopLog, updateLog);
const CommandHandler statusHandler("vstat", CommandTarget::Log, reportLogStatus, updateLog);
}  // namespace
