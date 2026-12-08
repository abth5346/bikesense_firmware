#include "app_ml.h"

#include <math.h>
#include <stddef.h>
#include <stdint.h>

#include "tflite_micro_tensor.hpp"
#include "tflite_micro_model.hpp"

// This is the generated header from the Silicon Labs model compiler.
// Keep it included in this .cpp only: it defines global model buffers and
// the generated operator resolver, so including it in multiple translation
// units can cause duplicate-definition linker errors.
#include "autogen/bikesense_terrain_int8_generated.hpp"

namespace {

static npu_toolkit::TfliteMicroModel g_model;
static bool g_model_initialized = false;

static int8_t quantize_int8(float value, float scale, int zero_point)
{
  // TFLite quantization: q = round(value / scale) + zero_point.
  // Clamp to the representable int8 range before conversion.
  float q = roundf(value / scale) + static_cast<float>(zero_point);
  if (q < -128.0f) {
    q = -128.0f;
  } else if (q > 127.0f) {
    q = 127.0f;
  }
  return static_cast<int8_t>(q);
}

static bool valid_int8_tensor(const npu_toolkit::TfliteTensorView *tensor)
{
  return tensor != nullptr &&
         tensor->type == kTfLiteInt8 &&
         tensor->params.scale > 0.0f &&
         tensor->bytes > 0;
}

} // namespace

extern "C" bool app_ml_init(void)
{
  if (g_model_initialized) {
    return true;
  }

  if (!load_tflite_micro_model(g_model)) {
    return false;
  }

  if (g_model.n_inputs() != 1U || g_model.n_outputs() != 1U) {
    g_model.unload();
    return false;
  }

  npu_toolkit::TfliteTensorView *input = g_model.input(0);
  npu_toolkit::TfliteTensorView *output = g_model.output(0);

  if (!valid_int8_tensor(input) || !valid_int8_tensor(output)) {
    g_model.unload();
    return false;
  }

  const npu_toolkit::TfliteTensorShape input_shape = input->shape();
  const npu_toolkit::TfliteTensorShape output_shape = output->shape();

  // Model compiler reports input shape [1,25,3] and three output classes.
  if (input_shape.length != 3U ||
      input_shape[0] != 1U ||
      input_shape[1] != APP_ML_SAMPLE_COUNT ||
      input_shape[2] != APP_ML_AXIS_COUNT ||
      input->bytes < APP_ML_INPUT_VALUE_COUNT ||
      output_shape.flat_size() != 3U ||
      output->bytes < 3U) {
    g_model.unload();
    return false;
  }

  g_model_initialized = true;
  return true;
}

extern "C" bool app_ml_infer(const int16_t *samples_xyz_mg,
                             app_ml_terrain_t *terrain_out,
                             float *confidence_out)
{
  if (samples_xyz_mg == nullptr || !g_model_initialized) {
    return false;
  }

  npu_toolkit::TfliteTensorView *input = g_model.input(0);
  npu_toolkit::TfliteTensorView *output = g_model.output(0);
}
