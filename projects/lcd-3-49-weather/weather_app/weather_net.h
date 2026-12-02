// SPDX-License-Identifier: MIT
#pragma once

#include "weather_model.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#ifdef __cplusplus
extern "C" {
#endif

void weather_net_start(weather_state_t *shared_state, SemaphoreHandle_t state_mtx, bool *dirty_flag);
void weather_net_request_refresh(bool force_relocate);

#ifdef __cplusplus
}
#endif
