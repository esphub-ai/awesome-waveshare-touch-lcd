// SPDX-License-Identifier: MIT
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t weather_hw_init(void);
bool weather_hw_imu_ready(void);
bool weather_hw_read_imu(float *ax, float *ay, float *az);
bool weather_hw_read_touch(uint16_t *px, uint16_t *py);
bool weather_hw_boot_pressed(void);
void weather_hw_set_brightness(uint8_t pct);
void weather_hw_flush(const uint16_t *panel_fb);

#ifdef __cplusplus
}
#endif
