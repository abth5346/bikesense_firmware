// This source file is compatible with model compiler version: 0.14.2
#include "tflite_micro_model_config.h"
#include "tflite_micro_accelerator.hpp"
#include "tflite_micro_model_helper.hpp"
#include "tflite_micro_model.hpp"


namespace npu_toolkit
{

const char* TfliteMicroAccelerator::name() const
{
    return "unknown";
}

const char* TfliteMicroAccelerator::description() const
{
    return "unknown";
}

bool TfliteMicroAccelerator::init(const void* flatbuffer)
{
  // Each acclerator implemenation should override this
  return false;
}


static TfliteMicroAccelerator* _registered_accelerator = nullptr;
TfliteMicroAccelerator* register_tflite_micro_accelerator(TfliteMicroAccelerator* accelerator)
{
    _registered_accelerator = accelerator;
    return accelerator;
}

TfliteMicroAccelerator* get_registered_tflite_micro_accelerator()
{
    return _registered_accelerator;
}


} // namespace npu_toolkit