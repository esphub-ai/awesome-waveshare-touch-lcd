// SPDX-License-Identifier: MIT
#pragma once

#include "weather_model.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    bool initialized;
    float fx;
    float fy;
    float fz;
    weather_rotation_t current;
    weather_rotation_t pending;
    uint32_t pending_ms;
} weather_orient_t;

void weather_orient_init(weather_orient_t *ctx, weather_rotation_t initial);

/**
 * Feed raw accelerometer reading (g) and elapsed time (ms).
 * Returns true when the active orientation changes.
 */
bool weather_orient_update(weather_orient_t *ctx, float ax, float ay, float az, uint32_t dt_ms);

/**
 * Map physical panel touch (px: 0..171, py: 0..639) into logical coordinates
 * for the active display rotation.
 */
void weather_touch_map(weather_rotation_t rot, uint16_t px, uint16_t py, int *lx, int *ly);

#ifdef __cplusplus
}
#endif
