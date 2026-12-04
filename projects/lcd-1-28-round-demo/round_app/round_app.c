// SPDX-License-Identifier: MIT
#include "round_app.h"
#include "round_hw.h"
#include "round_model.h"
#include "round_ui.h"

#include "eh_agent.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "cJSON.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_sntp.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static const char *TAG = "round_app";

static round_state_t s_state;
static SemaphoreHandle_t s_mtx = NULL;
static uint8_t *s_touch_canvas = NULL;
static bool s_dirty = true;

static uint8_t battery_v_to_pct(float v)
{
    if (v <= 3.30f) return 0;
    if (v >= 4.20f) return 100;
    return (uint8_t)((v - 3.30f) / (4.20f - 3.30f) * 100.0f);
}

static void cycle_brightness_locked(void)
{
    static const uint8_t levels[4] = {25, 55, 85, 100};
    for (int i = 0; i < 4; i++) {
        if (s_state.brightness_pct < levels[i]) {
            s_state.brightness_pct = levels[i];
            round_hw_set_brightness(s_state.brightness_pct);
            return;
        }
    }
    s_state.brightness_pct = levels[0];
    round_hw_set_brightness(s_state.brightness_pct);
}

static void fetch_ip_timezone(void)
{
    char buf[512];
    int total = 0;

    esp_http_client_config_t cfg = {
        .url = "http://ip-api.com/json/?fields=status,offset,city",
        .timeout_ms = 5000,
    };
    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    if (!client) return;

    if (esp_http_client_open(client, 0) == ESP_OK) {
        esp_http_client_fetch_headers(client);
        int status = esp_http_client_get_status_code(client);
        if (status == 200) {
            int n;
            while (total < (int)sizeof(buf) - 1 &&
                   (n = esp_http_client_read(client, buf + total, (int)sizeof(buf) - 1 - total)) > 0) {
                total += n;
            }
            buf[total] = '\0';
        }
        esp_http_client_close(client);
    }
    esp_http_client_cleanup(client);

    if (total <= 0) return;

    cJSON *root = cJSON_Parse(buf);
    if (!root) return;
    cJSON *st = cJSON_GetObjectItem(root, "status");
    cJSON *off = cJSON_GetObjectItem(root, "offset");
    cJSON *city = cJSON_GetObjectItem(root, "city");
    if (cJSON_IsString(st) && strcmp(st->valuestring, "success") == 0 && cJSON_IsNumber(off)) {
        xSemaphoreTake(s_mtx, portMAX_DELAY);
        s_state.utc_offset_sec = (int32_t)off->valueint;
        if (cJSON_IsString(city) && city->valuestring[0]) {
            snprintf(s_state.city, sizeof(s_state.city), "%s", city->valuestring);
        }
        s_dirty = true;
        xSemaphoreGive(s_mtx);
        ESP_LOGI(TAG, "Detected timezone offset %+ld s (%s)",
                 (long)off->valueint, cJSON_IsString(city) ? city->valuestring : "");
    }
    cJSON_Delete(root);
}

static void net_sync_task(void *arg)
{
    (void)arg;
    bool sntp_started = false;
    bool tz_fetched = false;

    while (true) {
        esp_netif_t *sta = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
        esp_netif_ip_info_t ip_info = {0};
        bool got_ip = (sta && esp_netif_get_ip_info(sta, &ip_info) == ESP_OK && ip_info.ip.addr != 0);

        wifi_ap_record_t ap = {0};
        bool got_ap = (got_ip && esp_wifi_sta_get_ap_info(&ap) == ESP_OK);

        bool hub_ok = eh_connected();

        xSemaphoreTake(s_mtx, portMAX_DELAY);
        bool prev_wifi = s_state.wifi_connected;
        bool prev_hub = s_state.esphub_connected;
        s_state.wifi_connected = got_ip;
        s_state.esphub_connected = hub_ok;
        if (got_ip) {
            snprintf(s_state.ip_addr, sizeof(s_state.ip_addr), IPSTR, IP2STR(&ip_info.ip));
        } else {
            s_state.ip_addr[0] = '\0';
        }
        if (got_ap) {
            snprintf(s_state.wifi_ssid, sizeof(s_state.wifi_ssid), "%.32s", (const char *)ap.ssid);
            s_state.wifi_rssi = ap.rssi;
        }
        if (prev_wifi != got_ip || prev_hub != hub_ok) {
            s_dirty = true;
        }
        xSemaphoreGive(s_mtx);

        if (got_ip && !sntp_started) {
            esp_sntp_setoperatingmode(ESP_SNTP_OPMODE_POLL);
            esp_sntp_setservername(0, "pool.ntp.org");
            esp_sntp_setservername(1, "time.google.com");
            esp_sntp_init();
            sntp_started = true;
            ESP_LOGI(TAG, "SNTP started");
        }
        if (got_ip && !tz_fetched) {
            fetch_ip_timezone();
            tz_fetched = true;
        }

        vTaskDelay(pdMS_TO_TICKS(2000));
    }
}

static void handle_action_locked(round_action_t act, int64_t now_ms, int64_t *arm_deadline_ms)
{
    switch (act) {
    case ROUND_ACT_NEXT_PAGE:
        s_state.page = (round_page_t)((s_state.page + 1) % ROUND_PAGE_COUNT);
        s_state.bootloader_armed = false;
        s_dirty = true;
        break;
    case ROUND_ACT_PREV_PAGE:
        s_state.page = (round_page_t)((s_state.page + ROUND_PAGE_COUNT - 1) % ROUND_PAGE_COUNT);
        s_state.bootloader_armed = false;
        s_dirty = true;
        break;
    case ROUND_ACT_CYCLE_BRIGHTNESS:
        cycle_brightness_locked();
        s_dirty = true;
        break;
    case ROUND_ACT_TOUCH_COLOR:
        s_state.ink_color_idx = (uint8_t)((s_state.ink_color_idx + 1u) % 5u);
        s_dirty = true;
        break;
    case ROUND_ACT_TOUCH_CLEAR:
        if (s_touch_canvas) {
            memset(s_touch_canvas, 0, ROUND_LCD_W * ROUND_LCD_H);
        }
        s_state.stroke_points = 0;
        s_dirty = true;
        break;
    case ROUND_ACT_BOOTLOADER_TAP:
        if (s_state.bootloader_armed && now_ms <= *arm_deadline_ms) {
            ESP_LOGI(TAG, "Bootloader confirmed via touch; entering EspHub Bootloader");
            xSemaphoreGive(s_mtx);
            eh_enter_bootloader();
            vTaskDelay(pdMS_TO_TICKS(500));
            xSemaphoreTake(s_mtx, portMAX_DELAY);
        } else {
            s_state.bootloader_armed = true;
            *arm_deadline_ms = now_ms + 4000;
            s_dirty = true;
        }
        break;
    case ROUND_ACT_NONE:
    default:
        break;
    }
}

void round_app_start(void)
{
    memset(&s_state, 0, sizeof(s_state));
    s_state.page = ROUND_PAGE_CLOCK;
    s_state.brightness_pct = 85;
    s_state.battery_v = 4.10f;
    s_state.battery_pct = 90;
    s_state.acc_z = 1.0f;

    s_mtx = xSemaphoreCreateMutex();
    ESP_ERROR_CHECK(round_hw_init());

    uint16_t *fb = heap_caps_calloc(ROUND_LCD_W * ROUND_LCD_H, sizeof(uint16_t),
                                    MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!fb) {
        fb = heap_caps_calloc(ROUND_LCD_W * ROUND_LCD_H, sizeof(uint16_t), MALLOC_CAP_8BIT);
    }
    s_touch_canvas = heap_caps_calloc(ROUND_LCD_W * ROUND_LCD_H, 1,
                                      MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!s_touch_canvas) {
        s_touch_canvas = heap_caps_calloc(ROUND_LCD_W * ROUND_LCD_H, 1, MALLOC_CAP_8BIT);
    }
    if (!fb) {
        ESP_LOGE(TAG, "Failed to allocate 240x240 framebuffer");
        return;
    }

    s_state.imu_ok = round_hw_imu_ready();
    s_state.touch_ok = round_hw_touch_ready();
    s_state.battery_v = round_hw_read_battery_v();
    s_state.battery_pct = battery_v_to_pct(s_state.battery_v);
    s_state.free_heap_kb = (uint32_t)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024u);
    s_state.free_psram_kb = (uint32_t)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024u);

    /* Render initial frame before enabling backlight */
    round_ui_render(fb, &s_state, s_touch_canvas);
    round_hw_flush(fb);
    round_hw_set_brightness(s_state.brightness_pct);
    ESP_LOGI(TAG, "Initial frame rendered (vbat=%.2fV, heap=%luK, psram=%luK)",
             s_state.battery_v, (unsigned long)s_state.free_heap_kb, (unsigned long)s_state.free_psram_kb);

    xTaskCreate(net_sync_task, "net_sync", 4096, NULL, 3, NULL);

    /* Touch & gesture tracking state */
    bool prev_pressed = false;
    bool stroke_active = false;
    int start_x = 0, start_y = 0;
    int last_x = 0, last_y = 0;
    int64_t boot_press_start_ms = 0;
    int64_t arm_deadline_ms = 0;
    int64_t last_sensor_ms = 0;
    int64_t last_clock_ms = 0;
    int64_t last_diag_ms = 0;
    int64_t last_log_ms = 0;

    while (true) {
        int64_t now_ms = esp_timer_get_time() / 1000;

        /* 1. BOOT button (GPIO0) 3-second hold -> return to EspHub Bootloader */
        if (round_hw_boot_pressed()) {
            if (boot_press_start_ms == 0) {
                boot_press_start_ms = now_ms;
            }
            int64_t held = now_ms - boot_press_start_ms;
            xSemaphoreTake(s_mtx, portMAX_DELAY);
            s_state.boot_hold_ms = (uint16_t)(held > 3000 ? 3000 : held);
            s_dirty = true;
            xSemaphoreGive(s_mtx);
            if (held >= 3000) {
                ESP_LOGI(TAG, "BOOT held 3s; entering EspHub Bootloader");
                eh_enter_bootloader();
                vTaskDelay(pdMS_TO_TICKS(1000));
            }
        } else if (boot_press_start_ms != 0) {
            boot_press_start_ms = 0;
            xSemaphoreTake(s_mtx, portMAX_DELAY);
            s_state.boot_hold_ms = 0;
            s_dirty = true;
            xSemaphoreGive(s_mtx);
        }

        /* 2. Capacitive touch polling (CST816S) */
        round_touch_sample_t ts;
        if (round_hw_read_touch(&ts)) {
            xSemaphoreTake(s_mtx, portMAX_DELAY);
            s_state.touch_ok = true;
            if (ts.pressed) {
                s_state.touch_down = true;
                s_state.touch_x = ts.x;
                s_state.touch_y = ts.y;
                s_state.touch_gesture = ts.gesture;
                if (!prev_pressed) {
                    start_x = ts.x;
                    start_y = ts.y;
                    last_x = ts.x;
                    last_y = ts.y;
                    stroke_active = (s_state.page == ROUND_PAGE_TOUCH &&
                                     !round_ui_touch_is_control(ts.x, ts.y));
                }
                if (stroke_active && s_touch_canvas) {
                    round_ui_canvas_stroke(s_touch_canvas, last_x, last_y, ts.x, ts.y,
                                           (uint8_t)(s_state.ink_color_idx + 1u));
                    s_state.stroke_points++;
                    s_dirty = true;
                }
                last_x = ts.x;
                last_y = ts.y;
                prev_pressed = true;
            } else if (prev_pressed) {
                /* Finger released: check swipe vs tap */
                s_state.touch_down = false;
                int dx = last_x - start_x;
                int dy = last_y - start_y;
                if (!stroke_active) {
                    if (abs(dx) >= 42 && abs(dx) > abs(dy)) {
                        handle_action_locked(dx < 0 ? ROUND_ACT_NEXT_PAGE : ROUND_ACT_PREV_PAGE,
                                             now_ms, &arm_deadline_ms);
                    } else {
                        round_action_t act = round_ui_hit_test(&s_state, last_x, last_y);
                        handle_action_locked(act, now_ms, &arm_deadline_ms);
                    }
                } else {
                    s_dirty = true;
                }
                prev_pressed = false;
                stroke_active = false;
            }
            xSemaphoreGive(s_mtx);
        }

        /* 3. IMU polling (20 Hz on IMU page, 2 Hz otherwise) */
        int64_t imu_interval = (s_state.page == ROUND_PAGE_IMU) ? 50 : 500;
        if (now_ms - last_sensor_ms >= imu_interval) {
            last_sensor_ms = now_ms;
            round_imu_sample_t imu;
            if (round_hw_read_imu(&imu)) {
                xSemaphoreTake(s_mtx, portMAX_DELAY);
                s_state.imu_ok = true;
                /* Light exponential smoothing for rock-steady bubble movement */
                const float alpha = 0.35f;
                s_state.acc_x = s_state.acc_x * (1.0f - alpha) + imu.ax * alpha;
                s_state.acc_y = s_state.acc_y * (1.0f - alpha) + imu.ay * alpha;
                s_state.acc_z = s_state.acc_z * (1.0f - alpha) + imu.az * alpha;
                s_state.gyr_x = imu.gx;
                s_state.gyr_y = imu.gy;
                s_state.gyr_z = imu.gz;
                s_state.imu_temp_c = imu.temp_c;
                if (s_state.page == ROUND_PAGE_IMU) {
                    s_dirty = true;
                }
                xSemaphoreGive(s_mtx);
            }
        }

        /* 4. Clock & uptime tick (4 Hz check, redraw on second change) */
        if (now_ms - last_clock_ms >= 250) {
            last_clock_ms = now_ms;
            xSemaphoreTake(s_mtx, portMAX_DELAY);
            uint32_t up = (uint32_t)(now_ms / 1000);
            bool tick = (up != s_state.uptime_sec);
            s_state.uptime_sec = up;

            time_t epoch = time(NULL);
            if (epoch >= 1700000000) {
                time_t local_t = epoch + (time_t)s_state.utc_offset_sec;
                struct tm tm_now;
                gmtime_r(&local_t, &tm_now);
                if (!s_state.has_time || s_state.second != (uint8_t)tm_now.tm_sec) {
                    tick = true;
                }
                s_state.has_time = true;
                s_state.hour   = (uint8_t)tm_now.tm_hour;
                s_state.minute = (uint8_t)tm_now.tm_min;
                s_state.second = (uint8_t)tm_now.tm_sec;
                s_state.year   = (uint16_t)(tm_now.tm_year + 1900);
                s_state.month  = (uint8_t)(tm_now.tm_mon + 1);
                s_state.day    = (uint8_t)tm_now.tm_mday;
                s_state.wday   = (uint8_t)tm_now.tm_wday;
            }
            if (s_state.bootloader_armed && now_ms > arm_deadline_ms) {
                s_state.bootloader_armed = false;
                s_dirty = true;
            }
            if (tick && s_state.page == ROUND_PAGE_CLOCK) {
                s_dirty = true;
            }
            xSemaphoreGive(s_mtx);
        }

        /* 5. Battery & heap telemetry (every 1.5s) */
        if (now_ms - last_diag_ms >= 1500) {
            last_diag_ms = now_ms;
            float vbat = round_hw_read_battery_v();
            uint32_t fheap = (uint32_t)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024u);
            uint32_t fpsram = (uint32_t)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024u);
            xSemaphoreTake(s_mtx, portMAX_DELAY);
            s_state.battery_v = vbat;
            s_state.battery_pct = battery_v_to_pct(vbat);
            s_state.free_heap_kb = fheap;
            s_state.free_psram_kb = fpsram;
            if (s_state.page == ROUND_PAGE_DIAG || s_state.page == ROUND_PAGE_CLOCK) {
                s_dirty = true;
            }
            xSemaphoreGive(s_mtx);
        }

        /* Periodic compact telemetry log (every 15s) */
        if (now_ms - last_log_ms >= 15000) {
            last_log_ms = now_ms;
            xSemaphoreTake(s_mtx, portMAX_DELAY);
            ESP_LOGI(TAG, "page=%d vbat=%.2fV imu=%s(%.2f,%.2f,%.2fg) wifi=%d hub=%d heap=%luK",
                     (int)s_state.page, s_state.battery_v, s_state.imu_ok ? "ok" : "no",
                     s_state.acc_x, s_state.acc_y, s_state.acc_z,
                     s_state.wifi_connected, s_state.esphub_connected,
                     (unsigned long)s_state.free_heap_kb);
            xSemaphoreGive(s_mtx);
        }

        /* 6. Render & flush if dirty */
        bool need_render = false;
        round_state_t snap;
        xSemaphoreTake(s_mtx, portMAX_DELAY);
        if (s_dirty) {
            snap = s_state;
            s_dirty = false;
            need_render = true;
        }
        xSemaphoreGive(s_mtx);

        if (need_render) {
            round_ui_render(fb, &snap, s_touch_canvas);
            round_hw_flush(fb);
        }

        vTaskDelay(pdMS_TO_TICKS(20));
    }
}
