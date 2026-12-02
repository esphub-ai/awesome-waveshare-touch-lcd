// SPDX-License-Identifier: MIT
#include "weather_app.h"
#include "weather_hw.h"
#include "weather_model.h"
#include "weather_net.h"
#include "weather_orientation.h"
#include "weather_ui.h"

#include "eh_agent.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static const char *TAG = "weather_app";

static weather_state_t s_state;
static SemaphoreHandle_t s_state_mtx = NULL;
static bool s_dirty = true;
static weather_orient_t s_orient;

static void cycle_rotation_mode_locked(void)
{
    if (s_state.auto_rotate) {
        s_state.auto_rotate = false;
        s_state.rotation = WEATHER_ROT_90;
    } else {
        switch (s_state.rotation) {
        case WEATHER_ROT_90:
            s_state.rotation = WEATHER_ROT_270;
            break;
        case WEATHER_ROT_270:
            s_state.rotation = WEATHER_ROT_0;
            break;
        case WEATHER_ROT_0:
            s_state.rotation = WEATHER_ROT_180;
            break;
        case WEATHER_ROT_180:
        default:
            s_state.auto_rotate = true;
            s_state.rotation = s_orient.current;
            break;
        }
    }
}

static bool update_local_clock_locked(void)
{
    time_t now = time(NULL);
    if (now < 1700000000) {
        return false;
    }
    time_t local_t = now + (time_t)s_state.utc_offset_sec;
    struct tm tm_buf;
    gmtime_r(&local_t, &tm_buf);

    bool changed = (!s_state.has_time ||
                    s_state.local_min != (uint8_t)tm_buf.tm_min ||
                    s_state.local_hour != (uint8_t)tm_buf.tm_hour ||
                    s_state.local_day != (uint8_t)tm_buf.tm_mday);
    s_state.has_time = true;
    s_state.local_hour = (uint8_t)tm_buf.tm_hour;
    s_state.local_min = (uint8_t)tm_buf.tm_min;
    s_state.local_sec = (uint8_t)tm_buf.tm_sec;
    s_state.local_day = (uint8_t)tm_buf.tm_mday;
    s_state.local_month = (uint8_t)(tm_buf.tm_mon + 1);
    s_state.local_wday = (uint8_t)tm_buf.tm_wday;
    return changed;
}

void weather_app_start(void)
{
    memset(&s_state, 0, sizeof(s_state));
    s_state.net_state = WEATHER_NET_WIFI_CONNECTING;
    snprintf(s_state.status_msg, sizeof(s_state.status_msg), "Connecting to Wi-Fi...");
    s_state.rotation = WEATHER_ROT_0;
    s_state.auto_rotate = true;
    s_state.is_day = true;
    s_state.view_mode = WEATHER_VIEW_DAILY;

    weather_orient_init(&s_orient, WEATHER_ROT_0);

    s_state_mtx = xSemaphoreCreateMutex();
    if (!s_state_mtx) {
        ESP_LOGE(TAG, "Failed to create state mutex");
        return;
    }

    ESP_ERROR_CHECK(weather_hw_init());
    s_state.imu_ok = weather_hw_imu_ready();

    /* Sample initial gravity so boot screen already starts in the right orientation */
    float init_ax = 0.0f, init_ay = 0.0f, init_az = 0.0f;
    if (weather_hw_read_imu(&init_ax, &init_ay, &init_az)) {
        weather_orient_update(&s_orient, init_ax, init_ay, init_az, 500);
        weather_orient_update(&s_orient, init_ax, init_ay, init_az, 500);
        s_state.rotation = s_orient.current;
        s_state.imu_ax = init_ax;
        s_state.imu_ay = init_ay;
        s_state.imu_az = init_az;
        ESP_LOGI(TAG, "Initial IMU: ax=%.2f ay=%.2f az=%.2f -> rot=%d",
                 init_ax, init_ay, init_az, (int)s_state.rotation);
    }

    const size_t fb_bytes = WEATHER_PANEL_W * WEATHER_PANEL_H * sizeof(uint16_t);
    uint16_t *logical_fb = (uint16_t *)heap_caps_malloc(fb_bytes, MALLOC_CAP_SPIRAM);
    uint16_t *panel_fb = (uint16_t *)heap_caps_malloc(fb_bytes, MALLOC_CAP_SPIRAM);
    if (!logical_fb || !panel_fb) {
        ESP_LOGE(TAG, "Failed to allocate framebuffers in PSRAM");
        return;
    }

    /* Draw initial boot status immediately so backlight turns on cleanly */
    weather_ui_render(logical_fb, &s_state);
    weather_ui_blit_to_panel(logical_fb, panel_fb, s_state.rotation, true);
    weather_hw_flush(panel_fb);
    s_dirty = false;

    /* Start background IP geolocation + Open-Meteo + SNTP task */
    weather_net_start(&s_state, s_state_mtx, &s_dirty);

    const uint32_t tick_ms = 50;
    bool prev_touch = false;
    int64_t last_tap_us = 0;
    bool prev_boot = false;
    int64_t boot_press_us = 0;
    bool boot_long_handled = false;
    uint32_t anim_acc_ms = 0;
    uint32_t clock_acc_ms = 0;

    for (;;) {
        int64_t now_us = esp_timer_get_time();

        /* 1. Read QMI8658 IMU for automatic gravity rotation */
        float ax = 0.0f, ay = 0.0f, az = 0.0f;
        if (weather_hw_read_imu(&ax, &ay, &az)) {
            bool rot_changed = weather_orient_update(&s_orient, ax, ay, az, tick_ms);
            if (xSemaphoreTake(s_state_mtx, pdMS_TO_TICKS(50)) == pdTRUE) {
                s_state.imu_ax = ax;
                s_state.imu_ay = ay;
                s_state.imu_az = az;
                if (rot_changed && s_state.auto_rotate && s_state.rotation != s_orient.current) {
                    s_state.rotation = s_orient.current;
                    s_dirty = true;
                    ESP_LOGI(TAG, "Auto-rotated to mode %d (ax=%.2f ay=%.2f az=%.2f)",
                             (int)s_state.rotation, ax, ay, az);
                }
                xSemaphoreGive(s_state_mtx);
            }
        }

        /* 2. Read capacitive touch with rotation-aware mapping */
        uint16_t px = 0, py = 0;
        bool touched = weather_hw_read_touch(&px, &py);
        if (touched && !prev_touch && (now_us - last_tap_us) > 250000) {
            last_tap_us = now_us;
            weather_action_t act = WEATHER_ACT_NONE;
            if (xSemaphoreTake(s_state_mtx, pdMS_TO_TICKS(50)) == pdTRUE) {
                int lx = 0, ly = 0;
                weather_touch_map(s_state.rotation, px, py, &lx, &ly);
                act = weather_ui_hit_test(&s_state, lx, ly);
                switch (act) {
                case WEATHER_ACT_TOGGLE_UNIT:
                    s_state.use_fahrenheit = !s_state.use_fahrenheit;
                    s_dirty = true;
                    break;
                case WEATHER_ACT_CYCLE_ROT:
                    cycle_rotation_mode_locked();
                    s_dirty = true;
                    break;
                case WEATHER_ACT_TOGGLE_VIEW:
                    s_state.view_mode = (s_state.view_mode == WEATHER_VIEW_DAILY)
                                            ? WEATHER_VIEW_HOURLY
                                            : WEATHER_VIEW_DAILY;
                    s_dirty = true;
                    break;
                case WEATHER_ACT_REFRESH:
                    s_dirty = true;
                    break;
                default:
                    break;
                }
                xSemaphoreGive(s_state_mtx);
            }
            if (act == WEATHER_ACT_REFRESH) {
                weather_net_request_refresh(true);
            }
        }
        prev_touch = touched;

        /* 3. BOOT button: short press refreshes weather, 3s hold returns to EspHub Bootloader */
        bool boot_down = weather_hw_boot_pressed();
        if (boot_down && !prev_boot) {
            boot_press_us = now_us;
            boot_long_handled = false;
        } else if (boot_down && !boot_long_handled && (now_us - boot_press_us) >= 3000000) {
            boot_long_handled = true;
            ESP_LOGI(TAG, "BOOT long-press: entering EspHub Bootloader");
            esp_err_t err = eh_enter_bootloader();
            if (err != ESP_OK) {
                ESP_LOGE(TAG, "eh_enter_bootloader failed: %s", esp_err_to_name(err));
            }
        } else if (!boot_down && prev_boot && !boot_long_handled) {
            if ((now_us - boot_press_us) >= 50000) {
                weather_net_request_refresh(true);
            }
        }
        prev_boot = boot_down;

        /* 4. Periodic clock & loading animation updates */
        clock_acc_ms += tick_ms;
        anim_acc_ms += tick_ms;
        bool need_render = false;
        weather_state_t snap;

        if (xSemaphoreTake(s_state_mtx, pdMS_TO_TICKS(50)) == pdTRUE) {
            if (clock_acc_ms >= 1000) {
                clock_acc_ms = 0;
                if (update_local_clock_locked()) {
                    s_dirty = true;
                }
            }
            if (!s_state.has_weather && anim_acc_ms >= 450) {
                anim_acc_ms = 0;
                s_state.anim_frame++;
                s_dirty = true;
            }
            if (s_dirty) {
                snap = s_state;
                s_dirty = false;
                need_render = true;
            }
            xSemaphoreGive(s_state_mtx);
        }

        if (need_render) {
            weather_ui_render(logical_fb, &snap);
            weather_ui_blit_to_panel(logical_fb, panel_fb, snap.rotation, true);
            weather_hw_flush(panel_fb);
        }

        vTaskDelay(pdMS_TO_TICKS(tick_ms));
    }
}
