#include "voice/voice_model_validation.h"

#include <math.h>
#include <tensorflow/lite/schema/schema_generated.h>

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
}  // namespace VoiceModelValidation
