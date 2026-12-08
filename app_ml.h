#ifndef APP_ML_H
#define APP_ML_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define APP_ML_SAMPLE_COUNT       25U
#define APP_ML_AXIS_COUNT         3U
#define APP_ML_INPUT_VALUE_COUNT  (APP_ML_SAMPLE_COUNT * APP_ML_AXIS_COUNT)

typedef enum {
  APP_ML_TERRAIN_ROAD = 0,
  APP_ML_TERRAIN_SIDEWALK = 1,
  APP_ML_TERRAIN_GRASS = 2,
  APP_ML_TERRAIN_UNKNOWN = 0xFF
} app_ml_terrain_t;

/** Initialize/load the generated terrain model. Call once during startup. */
bool app_ml_init(void);

/**
 * Run one terrain inference using 25 consecutive XYZ samples.
 *
 * samples_xyz_mg must contain 75 int16_t values in sample-major order:
 * X0,Y0,Z0, X1,Y1,Z1, ... X24,Y24,Z24.
 * Values must be in the same units used by training (mg).
 *
 * Returns true on successful inference. On success, terrain_out receives
 * the winning class and confidence_out receives its dequantized output.
 * Either output pointer may be NULL.
 */
bool app_ml_infer(const int16_t *samples_xyz_mg,
                  app_ml_terrain_t *terrain_out,
                  float *confidence_out);

/** Unload model resources if the application needs to shut ML down. */
void app_ml_deinit(void);

#ifdef __cplusplus
}
#endif

#endif /* APP_ML_H */
