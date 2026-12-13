#include "voice/voice_model_validation.h"

#include <math.h>
#include <string.h>
#include <tensorflow/lite/micro/micro_interpreter.h>
#include <tensorflow/lite/schema/schema_generated.h>

#include "voice/voice_features.h"
#include "voice/voice_model_config.h"

#ifndef VOICE_MODEL_VERIFY_GOLDEN
#define VOICE_MODEL_VERIFY_GOLDEN 0
#endif
#if VOICE_MODEL_VERIFY_GOLDEN
#include "voice/generated/voice_model_golden.h"
#include "voice/generated/voice_frontend_golden.h"
#include "voice/voice_feature_cache.h"
#endif

namespace VoiceModelValidation {
namespace {
bool singleScale(const tflite::Tensor *tensor, tflite::TensorType type,
                 bool symmetric) {
  if (tensor == nullptr || tensor->type() != type) return false;
  const auto *quant = tensor->quantization();
  if (quant == nullptr || quant->scale() == nullptr || quant->zero_point() == nullptr ||
      quant->scale()->size() != 0x01 || quant->zero_point()->size() != 0x01) return false;
  const float scale = quant->scale()->Get(0);
  const int64_t zero = quant->zero_point()->Get(0);
  if (!isfinite(scale) || scale <= 0) return false;
  return symmetric ? zero == 0 : zero >= -0x80 && zero <= 0x7F;
}
}  // namespace

bool supportsDenseQuantization(const tflite::Model *model) {
  if (model == nullptr || model->subgraphs() == nullptr || model->operator_codes() == nullptr ||
      model->buffers() == nullptr || model->subgraphs()->size() == 0) return false;
  for (const auto *graph : *model->subgraphs()) {
    if (graph == nullptr || graph->tensors() == nullptr || graph->operators() == nullptr) return false;
    const auto *tensors = graph->tensors();
    for (const auto *op : *graph->operators()) {
      if (op == nullptr || op->opcode_index() >= model->operator_codes()->size()) return false;
      const auto *code = model->operator_codes()->Get(op->opcode_index());
      if (code == nullptr) return false;
      // Match TFLite's compatibility rule: old FlatBuffers may populate only
      // deprecated_builtin_code, while newer operators use builtin_code.
      const auto legacyCode = static_cast<tflite::BuiltinOperator>(code->deprecated_builtin_code());
      const auto builtinCode = code->builtin_code() > legacyCode ? code->builtin_code() : legacyCode;
      if (builtinCode != tflite::BuiltinOperator_FULLY_CONNECTED) continue;
      if (op->inputs() == nullptr || op->inputs()->size() < 0x02 ||
          op->outputs() == nullptr || op->outputs()->size() != 0x01) return false;
      const int32_t inputIndex = op->inputs()->Get(0);
      const int32_t weightIndex = op->inputs()->Get(1);
      const int32_t outputIndex = op->outputs()->Get(0);
      if (inputIndex < 0 || weightIndex < 0 || outputIndex < 0 ||
          static_cast<size_t>(inputIndex) >= tensors->size() ||
          static_cast<size_t>(weightIndex) >= tensors->size() ||
          static_cast<size_t>(outputIndex) >= tensors->size()) return false;
      const auto *input = tensors->Get(inputIndex);
      const auto *weights = tensors->Get(weightIndex);
      const auto *output = tensors->Get(outputIndex);
      if (!singleScale(input, tflite::TensorType_INT8, false) ||
          !singleScale(weights, tflite::TensorType_INT8, true) ||
          !singleScale(output, tflite::TensorType_INT8, false)) return false;
      if (weights->shape() == nullptr || weights->shape()->size() != 0x02 ||
          weights->shape()->Get(0) <= 0 || weights->shape()->Get(1) <= 0 ||
          weights->buffer() >= model->buffers()->size()) return false;
      const auto *weightBuffer = model->buffers()->Get(weights->buffer());
      if (weightBuffer == nullptr || weightBuffer->data() == nullptr || weightBuffer->data()->size() == 0) return false;
      if (op->inputs()->size() > 0x03) return false;
      if (op->inputs()->size() == 0x03 && op->inputs()->Get(2) != -0x01) {
        const int32_t biasIndex = op->inputs()->Get(2);
        if (biasIndex < 0 || static_cast<size_t>(biasIndex) >= tensors->size()) return false;
        const auto *bias = tensors->Get(biasIndex);
        if (!singleScale(bias, tflite::TensorType_INT32, true)) return false;
        const float expected = input->quantization()->scale()->Get(0) * weights->quantization()->scale()->Get(0);
        const float actual = bias->quantization()->scale()->Get(0);
        if (!isfinite(expected) || expected <= 0 || fabsf(actual - expected) > expected * 0.00001f) return false;
      }
    }
  }
  return true;
}

GoldenResult verifyGolden(tflite::MicroInterpreter &interpreter, const char *modelSha) {
  GoldenResult result;
#if VOICE_MODEL_VERIFY_GOLDEN
  namespace Golden = VoiceModelGolden;
  result.checked = true;
  if (modelSha == nullptr || strcmp(modelSha, Golden::model_sha256) != 0) {
    result.reason = "golden model SHA256 mismatch"; return result;
  }
  if (Golden::case_count != 0x08 || Golden::input_size != VoiceFeatures::FEATURE_COUNT ||
      Golden::output_size == 0 || interpreter.inputs_size() != 0x01 || interpreter.outputs_size() != 0x01) {
    result.reason = "golden fixture or tensor count mismatch"; return result;
  }
  TfLiteTensor *input = interpreter.input(0);
  TfLiteTensor *output = interpreter.output(0);
  if (input == nullptr || output == nullptr || input->type != kTfLiteInt8 || output->type != kTfLiteInt8 ||
      input->data.int8 == nullptr || output->data.int8 == nullptr || input->dims == nullptr || output->dims == nullptr ||
      input->dims->size != 0x04 || input->dims->data[0] != 0x01 ||
      input->dims->data[1] != static_cast<int>(VoiceFeatures::FRAME_COUNT) ||
      input->dims->data[2] != static_cast<int>(VoiceFeatures::MEL_BINS) || input->dims->data[3] != 0x01 ||
      input->bytes != Golden::input_size || output->dims->size != 0x02 || output->dims->data[0] != 0x01 ||
      output->dims->data[1] != static_cast<int>(Golden::output_size) || output->bytes != Golden::output_size) {
    result.reason = "golden tensor type or shape mismatch"; return result;
  }
  if (!isfinite(input->params.scale) || !isfinite(output->params.scale) ||
      input->params.scale <= 0 || output->params.scale <= 0 ||
      input->params.scale != Golden::input_scale || input->params.zero_point != Golden::input_zero_point ||
      output->params.scale != Golden::output_scale || output->params.zero_point != Golden::output_zero_point) {
    result.reason = "golden quantization mismatch"; return result;
  }
  for (size_t index = 0; index < Golden::case_count; ++index) {
    memcpy(input->data.int8, Golden::inputs[index], Golden::input_size);
    if (interpreter.Invoke() != kTfLiteOk) {
      result.reason = "golden Invoke failed"; return result;
    }
    ++result.cases;
    for (size_t label = 0; label < Golden::output_size; ++label) {
      int difference = static_cast<int>(output->data.int8[label]) - static_cast<int>(Golden::expected_outputs[index][label]);
      if (difference < 0) difference = -difference;
      if (static_cast<uint32_t>(difference) > result.max_lsb) result.max_lsb = static_cast<uint32_t>(difference);
    }
  }
  result.passed = result.max_lsb <= 0x01;
  if (!result.passed) result.reason = "golden output mismatch exceeds one LSB";
#else
  (void)interpreter;
  (void)modelSha;
  result.reason = "golden verification disabled";
#endif
  return result;
}
GoldenResult verifyFrontend(VoiceFeatures::WindowFeatureCache &cache, float *features) {
  GoldenResult result;
#if VOICE_MODEL_VERIFY_GOLDEN
  namespace Golden = VoiceModelGolden;
  namespace Frontend = VoiceModelFrontendGolden;
  result.checked = true;
  cache.reset();
  struct ResetOnExit {
    VoiceFeatures::WindowFeatureCache &cache;
    ~ResetOnExit() { cache.reset(); }
  } resetOnExit{cache};
  if (features == nullptr || Frontend::sample_count != VoiceFeatures::SAMPLE_COUNT ||
      sizeof(Frontend::pcm) / sizeof(Frontend::pcm[0]) != Frontend::sample_count ||
      Golden::case_count == 0 || Golden::input_size != VoiceFeatures::FEATURE_COUNT ||
      !isfinite(Golden::input_scale) || Golden::input_scale <= 0 ||
      Golden::input_zero_point < -0x80 || Golden::input_zero_point > 0x7F) {
    result.reason = "frontend golden fixture mismatch"; return result;
  }
  if (!cache.extract(Frontend::pcm, Frontend::sample_count, 0, features, VoiceFeatures::FEATURE_COUNT)) {
    result.reason = "frontend golden extraction failed"; return result;
  }
  result.cases = 0x01;
  for (size_t index = 0; index < Golden::input_size; ++index) {
    if (!isfinite(features[index])) {
      result.reason = "frontend produced nonfinite features"; return result;
    }
    long value = lroundf(features[index] / Golden::input_scale) + Golden::input_zero_point;
    if (value < -0x80) value = -0x80;
    if (value > 0x7F) value = 0x7F;
    int difference = static_cast<int>(value) - static_cast<int>(Golden::inputs[0][index]);
    if (difference < 0) difference = -difference;
    if (static_cast<uint32_t>(difference) > result.max_lsb) result.max_lsb = static_cast<uint32_t>(difference);
  }
  result.passed = result.max_lsb <= 0x01;
  if (!result.passed) result.reason = "frontend golden input mismatch exceeds one LSB";
#else
  (void)cache;
  (void)features;
  result.reason = "frontend golden verification disabled";
#endif
  return result;
}
}  // namespace VoiceModelValidation
