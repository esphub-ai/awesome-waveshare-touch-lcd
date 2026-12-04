// SPDX-License-Identifier: MIT
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    float ax;     /* g */
    float ay;     /* g */
    float az;     /* g */
    float gx;     /* dps */
    float gy;     /* dps */
    float gz;     /* dps */
    float temp_c; /* deg C */
} round_imu_sample_t;

typedef struct {
    bool     pressed;
    uint16_t x;
    uint16_t y;
    uint8_t  gesture;
} round_touch_sample_t;

esp_err_t round_hw_init(void);
void round_hw_flush(const uint16_t *fb);
void round_hw_set_brightness(uint8_t pct);

bool round_hw_imu_ready(void);
bool round_hw_read_imu(round_imu_sample_t *out);

bool round_hw_touch_ready(void);
bool round_hw_read_touch(round_touch_sample_t *out);

float round_hw_read_battery_v(void);
bool round_hw_boot_pressed(void);

#ifdef __cplusplus
}
#endif
