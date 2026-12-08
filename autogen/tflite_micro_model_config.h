/***************************************************************************//**
 * @file
 * @brief Configuration file for TensorFlow Lite Micro Model.
 *******************************************************************************
 * # License
 * <b>Copyright 2021 Silicon Laboratories Inc. www.silabs.com</b>
 *******************************************************************************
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
 *
 ******************************************************************************/

// <<< Use Configuration Wizard in Context Menu >>>

#ifndef TFLITE_MICRO_MODEL_CONFIG_H
#define TFLITE_MICRO_MODEL_CONFIG_H

/*******************************************************************************
 ******************************   DEFINES   ************************************
 ******************************************************************************/

// <e TFLITE_MICRO_LOG_LEVEL> TF-Lite Micro Logging Level
// <i> This specifies the logging level for TF-Lite Micro.
// <i> 0 - Enable all logs
// <i> 1 - Enable info,warn,error logs (debug logs disabled)
// <i> 2 - Enable warn,error logs (debug,info logs disabled)
// <i> 3 - Enable error logs (debug,info,warn logs disabled)
// <i> 4 - Disable all logs
// <i> If a given log level is disabled, then its corresponding
// <i> log macro is disabled which reduces code space.
// <i> Default: 4 (all logs disabled)
#define TFLITE_MICRO_LOG_LEVEL    4


// If the model profiler is not used and TF-Lite Micro logs are disabled,
// then strip all error strings from TF-Lite Micro. This reduces code space.
#if !defined(SL_ML_ENABLE_SILABS_PROFILER) && TFLITE_MICRO_LOG_LEVEL >= 4
#define TF_LITE_STRIP_ERROR_STRINGS
#endif


#endif // TFLITE_MICRO_MODEL_CONFIG_H

// <<< end of configuration section >>>
