// This source file is compatible with model compiler version: 0.14.2
#include "tflite_micro_model_config.h"
#pragma once

#include "tensorflow/lite/c/common.h"

// Tensor indices as defined by Tensorflow
// https://github.com/tensorflow/tensorflow/blob/master/tensorflow/lite/micro/kernels/mul.cc
constexpr int kInputTensor1 = 0;
constexpr int kInputTensor2 = 1;
constexpr int kOutputTensor = 0;

constexpr const unsigned MVP_INPUT1_ARRAY = 0;
constexpr const unsigned MVP_INPUT2_ARRAY = 1;
constexpr const unsigned MVP_OUTPUT_ARRAY = 2;

namespace tflite
{

extern int          cmsis_nn_mul_get_init_size();
extern TfLiteStatus cmsis_nn_mul_prepare(TfLiteContext* context, TfLiteNode* node);
extern TfLiteStatus cmsis_nn_mul_invoke(TfLiteContext* context, TfLiteNode* node);

void* mvp_compiled_mul_init(TfLiteContext* context, const char* buffer, size_t length);
TfLiteStatus mvp_compiled_mul_prepare(TfLiteContext* context, TfLiteNode* node);
TfLiteStatus mvp_compiled_mul_invoke(TfLiteContext* context, TfLiteNode* node);

}  // namespace tflite
