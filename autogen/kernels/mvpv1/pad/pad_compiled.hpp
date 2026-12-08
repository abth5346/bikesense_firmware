// This source file is compatible with model compiler version: 0.14.2
#include "tflite_micro_model_config.h"
#pragma once

#include "tensorflow/lite/c/common.h"

constexpr int kInputTensor = 0;
constexpr int kPaddingsTensor = 1;
constexpr int kConstantValuesTensor = 2;
constexpr int kOutputTensor = 0;

constexpr const unsigned MVP_OUTPUT_ARRAY = 0;
constexpr const unsigned MVP_INPUT_ARRAY = 1;

namespace tflite {

int cmsis_nn_pad_get_init_size();
TfLiteStatus cmsis_nn_pad_prepare(TfLiteContext* context, TfLiteNode* node);
TfLiteStatus cmsis_nn_pad_invoke(TfLiteContext* context, TfLiteNode* node);

void* mvp_compiled_pad_init(TfLiteContext* context, const char* buffer, size_t length);
TfLiteStatus mvp_compiled_pad_prepare(TfLiteContext* context, TfLiteNode* node);
TfLiteStatus mvp_compiled_pad_invoke(TfLiteContext* context, TfLiteNode* node);

} // namespace tflite
