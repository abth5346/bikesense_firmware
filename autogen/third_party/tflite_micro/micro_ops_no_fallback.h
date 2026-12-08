/**
 *
 * SPDX-License-Identifier: Zlib
 *
 * The licensor of this software is Silicon Laboratories Inc.
 *
 * This software is provided 'as-is', without any express or implied
 * warranty. In no event will the authors be held liable for any damages
 * arising from the use of this software.
 *
 * Permission is granted to anyone to use this software for any purpose,
 * including commercial applications, and to alter it and redistribute it
 * freely, subject to the following restrictions:
 *
 * 1. The origin of this software must not be misrepresented; you must not
 *    claim that you wrote the original software. If you use this software
 *    in a product, an acknowledgment in the product documentation would be
 *    appreciated but is not required.
 * 2. Altered source versions must be plainly marked as such, and must not be
 *    misrepresented as being the original software.
 * 3. This notice may not be removed or altered from any source distribution.
 */
// This source file is compatible with model compiler version: 0.14.2
#include "tflite_micro_model_config.h"
#pragma once

#include "tensorflow/lite/c/common.h"
#include "tensorflow/lite/micro/micro_common.h"

// This supplements:
// tensorflow/lite/micro/kernels/micro_ops.h
//
// It allows for using the accelerated kernels without falling back to the reference implementations.
// This allows for reducing code space by not linking in unused kernel implementations.
//
// Forward declaration of all micro op kernel registration methods. These
// registrations are included with the standard `BuiltinOpResolver`.
//
// This header is particularly useful in cases where only a subset of ops are
// needed. In such cases, the client can selectively add only the registrations
// their model requires, using a custom `(Micro)MutableOpResolver`. Selective
// registration in turn allows the linker to strip unused kernels.

namespace tflite {

TFLMRegistration Register_ADD_no_fallback();
TFLMRegistration Register_AVERAGE_POOL_2D_no_fallback();
TFLMRegistration Register_BATCH_MATMUL_no_fallback();
TFLMRegistration Register_CONCATENATION_no_fallback();
TFLMRegistration Register_CONV_2D_no_fallback();
TFLMRegistration Register_DEPTHWISE_CONV_2D_no_fallback();
TFLMRegistration Register_FULLY_CONNECTED_no_fallback();
TFLMRegistration Register_MAXIMUM_no_fallback();
TFLMRegistration Register_MAX_POOL_2D_no_fallback();
TFLMRegistration Register_MEAN_no_fallback();
TFLMRegistration Register_MINIMUM_no_fallback();
TFLMRegistration Register_MUL_no_fallback();
TFLMRegistration Register_PAD_no_fallback();
TFLMRegistration Register_PADV2_no_fallback();
TFLMRegistration Register_RESHAPE_no_fallback();
TFLMRegistration Register_SQUARED_DIFFERENCE_no_fallback();
TFLMRegistration Register_SUB_no_fallback();
TFLMRegistration Register_TRANSPOSE_no_fallback();
TFLMRegistration Register_TRANSPOSE_CONV_no_fallback();

}  // namespace tflite


