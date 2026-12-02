// SPDX-License-Identifier: MIT
#include "weather_net.h"
#include "weather_parse.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "esp_crt_bundle.h"
#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_sntp.h"
#include "esp_wifi.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"

static const char *TAG = "weather_net";

#define HTTP_MAX_BODY_SIZE     32768
#define WEATHER_REFRESH_MS     (15u * 60u * 1000u)
#define GEO_REFRESH_MS         (6u * 60u * 60u * 1000u)

#define BIT_WIFI_CONNECTED     (1 << 0)
#define BIT_REFRESH_NOW        (1 << 1)
#define BIT_RELOCATE_NOW       (1 << 2)

static weather_state_t *s_state = NULL;
static SemaphoreHandle_t s_mtx = NULL;
static bool *s_dirty = NULL;
static EventGroupHandle_t s_events = NULL;
static bool s_sntp_started = false;

typedef struct {
    char *buf;
    size_t len;
    size_t cap;
} http_buf_t;

static esp_err_t http_event_cb(esp_http_client_event_t *evt)
{
    http_buf_t *hb = (http_buf_t *)evt->user_data;
    if (evt->event_id == HTTP_EVENT_ON_DATA && hb && evt->data && evt->data_len > 0) {
        size_t avail = (hb->cap > 1 + hb->len) ? (hb->cap - 1 - hb->len) : 0;
        size_t copy = ((size_t)evt->data_len < avail) ? (size_t)evt->data_len : avail;
        if (copy > 0) {
            memcpy(hb->buf + hb->len, evt->data, copy);
            hb->len += copy;
            hb->buf[hb->len] = '\0';
        }
    }
    return ESP_OK;
}

static bool http_get_json(const char *url, bool use_tls, char *out_buf, size_t out_cap)
{
    http_buf_t hb = {.buf = out_buf, .len = 0, .cap = out_cap};
    out_buf[0] = '\0';

    esp_http_client_config_t cfg = {
        .url = url,
        .event_handler = http_event_cb,
        .user_data = &hb,
        .timeout_ms = 12000,
        .buffer_size = 2048,
        .buffer_size_tx = 1024,
        .user_agent = "EspHub-Weather/1.0",
    };
    if (use_tls) {
        cfg.crt_bundle_attach = esp_crt_bundle_attach;
    }

    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    if (!client) return false;

    esp_err_t err = esp_http_client_perform(client);
    int status = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);

    if (err != ESP_OK || status < 200 || status >= 300 || hb.len == 0) {
        ESP_LOGW(TAG, "GET %s failed: err=%s http=%d len=%u",
                 url, esp_err_to_name(err), status, (unsigned)hb.len);
        return false;
    }
    return true;
}

static void start_sntp_once(void)
{
    if (s_sntp_started) return;
    s_sntp_started = true;
    esp_sntp_setoperatingmode(ESP_SNTP_OPMODE_POLL);
    esp_sntp_setservername(0, "pool.ntp.org");
    esp_sntp_setservername(1, "ntp.aliyun.com");
    esp_sntp_setservername(2, "time.cloudflare.com");
    esp_sntp_init();
    ESP_LOGI(TAG, "SNTP started");
}

static void update_wifi_meta_locked(const esp_ip4_addr_t *ip)
{
    s_state->wifi_connected = true;
    if (ip) {
        snprintf(s_state->ip_str, sizeof(s_state->ip_str), IPSTR, IP2STR(ip));
    }
    wifi_ap_record_t ap;
    if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK) {
        s_state->wifi_rssi = ap.rssi;
    }
    *s_dirty = true;
}

static void net_event_handler(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *ev = (ip_event_got_ip_t *)data;
        ESP_LOGI(TAG, "Wi-Fi got IP: " IPSTR, IP2STR(&ev->ip_info.ip));
        start_sntp_once();
        if (xSemaphoreTake(s_mtx, pdMS_TO_TICKS(200)) == pdTRUE) {
            update_wifi_meta_locked(&ev->ip_info.ip);
            if (!s_state->has_weather) {
                s_state->net_state = WEATHER_NET_LOCATING;
                snprintf(s_state->status_msg, sizeof(s_state->status_msg), "Locating city via IP...");
            }
            xSemaphoreGive(s_mtx);
        }
        xEventGroupSetBits(s_events, BIT_WIFI_CONNECTED | BIT_REFRESH_NOW | BIT_RELOCATE_NOW);
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        xEventGroupClearBits(s_events, BIT_WIFI_CONNECTED);
        if (xSemaphoreTake(s_mtx, pdMS_TO_TICKS(200)) == pdTRUE) {
            s_state->wifi_connected = false;
            if (!s_state->has_weather) {
                s_state->net_state = WEATHER_NET_WIFI_CONNECTING;
                snprintf(s_state->status_msg, sizeof(s_state->status_msg), "Connecting to Wi-Fi...");
            }
            *s_dirty = true;
            xSemaphoreGive(s_mtx);
        }
    }
}

static bool fetch_ip_location(char *buf, size_t cap, weather_state_t *tmp)
{
    /* Provider 1: ip-api.com (fast, HTTP, works globally including CN) */
    if (http_get_json("http://ip-api.com/json/?fields=status,city,regionName,countryCode,lat,lon,offset",
                      false, buf, cap) &&
        weather_parse_ip_api(buf, tmp)) {
        ESP_LOGI(TAG, "IP geolocation (ip-api): %s, %s (%.4f, %.4f)",
                 tmp->city, tmp->country, tmp->lat, tmp->lon);
        return true;
    }

    /* Provider 2: ipwho.is (HTTPS fallback) */
    if (http_get_json("https://ipwho.is/", true, buf, cap) &&
        weather_parse_ipwhois(buf, tmp)) {
        ESP_LOGI(TAG, "IP geolocation (ipwho.is): %s, %s (%.4f, %.4f)",
                 tmp->city, tmp->country, tmp->lat, tmp->lon);
        return true;
    }

    /* Provider 3: get.geojs.io (HTTPS fallback) */
    if (http_get_json("https://get.geojs.io/v1/ip/geo.json", true, buf, cap) &&
        weather_parse_geojs(buf, tmp)) {
        ESP_LOGI(TAG, "IP geolocation (geojs): %s, %s (%.4f, %.4f)",
                 tmp->city, tmp->country, tmp->lat, tmp->lon);
        return true;
    }

    return false;
}

static bool fetch_weather(char *buf, size_t cap, weather_state_t *tmp)
{
    char url[420];
    snprintf(url, sizeof(url),
             "https://api.open-meteo.com/v1/forecast?"
             "latitude=%.4f&longitude=%.4f"
             "&current=temperature_2m,relative_humidity_2m,apparent_temperature,is_day,weather_code,wind_speed_10m,surface_pressure"
             "&hourly=temperature_2m,weather_code,precipitation_probability"
             "&daily=weather_code,temperature_2m_max,temperature_2m_min,sunrise,sunset,uv_index_max"
             "&timezone=auto&forecast_days=4",
             tmp->lat, tmp->lon);

    if (http_get_json(url, true, buf, cap) && weather_parse_open_meteo(buf, tmp)) {
        ESP_LOGI(TAG, "Weather updated for %s: %.1fC (%s)",
                 tmp->city, tmp->temp_c, weather_wmo_label(tmp->wmo_code));
        return true;
    }
    return false;
}

static void weather_net_task(void *arg)
{
    (void)arg;
    char *http_buf = (char *)heap_caps_malloc(HTTP_MAX_BODY_SIZE, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!http_buf) {
        http_buf = (char *)malloc(HTTP_MAX_BODY_SIZE);
    }
    if (!http_buf) {
        ESP_LOGE(TAG, "Out of memory for HTTP buffer");
        vTaskDelete(NULL);
        return;
    }

    TickType_t last_geo_tick = 0;
    uint32_t backoff_ms = 15000;

    for (;;) {
        /* Wait until Wi-Fi is connected */
        xEventGroupWaitBits(s_events, BIT_WIFI_CONNECTED, pdFALSE, pdFALSE, portMAX_DELAY);

        EventBits_t req = xEventGroupClearBits(s_events, BIT_REFRESH_NOW | BIT_RELOCATE_NOW);
        bool need_geo = (req & BIT_RELOCATE_NOW) != 0;

        weather_state_t work;
        if (xSemaphoreTake(s_mtx, portMAX_DELAY) == pdTRUE) {
            work = *s_state;
            wifi_ap_record_t ap;
            if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK) {
                s_state->wifi_rssi = ap.rssi;
                work.wifi_rssi = ap.rssi;
            }
            if (!work.has_location ||
                (last_geo_tick != 0 && (xTaskGetTickCount() - last_geo_tick) >= pdMS_TO_TICKS(GEO_REFRESH_MS))) {
                need_geo = true;
            }
            if (!work.has_weather) {
                s_state->net_state = need_geo ? WEATHER_NET_LOCATING : WEATHER_NET_FETCHING;
                snprintf(s_state->status_msg, sizeof(s_state->status_msg), "%s",
                         need_geo ? "Locating city via IP..." : "Fetching weather...");
                *s_dirty = true;
            }
            xSemaphoreGive(s_mtx);
        }

        bool ok = true;
        if (need_geo) {
            if (fetch_ip_location(http_buf, HTTP_MAX_BODY_SIZE, &work)) {
                last_geo_tick = xTaskGetTickCount();
                if (xSemaphoreTake(s_mtx, portMAX_DELAY) == pdTRUE) {
                    memcpy(s_state->city, work.city, sizeof(s_state->city));
                    memcpy(s_state->region, work.region, sizeof(s_state->region));
                    memcpy(s_state->country, work.country, sizeof(s_state->country));
                    s_state->lat = work.lat;
                    s_state->lon = work.lon;
                    s_state->utc_offset_sec = work.utc_offset_sec;
                    s_state->has_location = true;
                    if (!s_state->has_weather) {
                        s_state->net_state = WEATHER_NET_FETCHING;
                        snprintf(s_state->status_msg, sizeof(s_state->status_msg),
                                 "Fetching weather: %.24s...", work.city);
                    }
                    *s_dirty = true;
                    xSemaphoreGive(s_mtx);
                }
            } else {
                ok = work.has_location;
                if (!ok && xSemaphoreTake(s_mtx, portMAX_DELAY) == pdTRUE) {
                    s_state->net_state = WEATHER_NET_ERROR;
                    snprintf(s_state->status_msg, sizeof(s_state->status_msg), "IP lookup failed, retrying...");
                    *s_dirty = true;
                    xSemaphoreGive(s_mtx);
                }
            }
        }

        if (ok && work.has_location) {
            if (fetch_weather(http_buf, HTTP_MAX_BODY_SIZE, &work)) {
                backoff_ms = 15000;
                if (xSemaphoreTake(s_mtx, portMAX_DELAY) == pdTRUE) {
                    s_state->utc_offset_sec = work.utc_offset_sec;
                    s_state->has_weather = true;
                    s_state->temp_c = work.temp_c;
                    s_state->feels_like_c = work.feels_like_c;
                    s_state->humidity = work.humidity;
                    s_state->wind_kmh = work.wind_kmh;
                    s_state->pressure_hpa = work.pressure_hpa;
                    s_state->uv_index = work.uv_index;
                    s_state->wmo_code = work.wmo_code;
                    s_state->is_day = work.is_day;
                    s_state->today_high_c = work.today_high_c;
                    s_state->today_low_c = work.today_low_c;
                    memcpy(s_state->sunrise, work.sunrise, sizeof(s_state->sunrise));
                    memcpy(s_state->sunset, work.sunset, sizeof(s_state->sunset));
                    memcpy(s_state->hourly, work.hourly, sizeof(s_state->hourly));
                    s_state->hourly_count = work.hourly_count;
                    memcpy(s_state->daily, work.daily, sizeof(s_state->daily));
                    s_state->daily_count = work.daily_count;
                    if (!s_state->has_time && work.has_time) {
                        s_state->has_time = true;
                        s_state->local_hour = work.local_hour;
                        s_state->local_min = work.local_min;
                        s_state->local_sec = work.local_sec;
                        s_state->local_day = work.local_day;
                        s_state->local_month = work.local_month;
                        s_state->local_wday = work.local_wday;
                    }
                    s_state->net_state = WEATHER_NET_READY;
                    s_state->last_update_age_min = 0;
                    *s_dirty = true;
                    xSemaphoreGive(s_mtx);
                }
            } else {
                ok = false;
                if (xSemaphoreTake(s_mtx, portMAX_DELAY) == pdTRUE) {
                    if (!s_state->has_weather) {
                        s_state->net_state = WEATHER_NET_ERROR;
                        snprintf(s_state->status_msg, sizeof(s_state->status_msg), "Weather fetch failed, retrying...");
                        *s_dirty = true;
                    }
                    xSemaphoreGive(s_mtx);
                }
            }
        }

        uint32_t wait_ms = ok ? WEATHER_REFRESH_MS : backoff_ms;
        if (!ok && backoff_ms < 120000) {
            backoff_ms *= 2;
        }
        xEventGroupWaitBits(s_events, BIT_REFRESH_NOW | BIT_RELOCATE_NOW,
                            pdFALSE, pdFALSE, pdMS_TO_TICKS(wait_ms));
    }
}

void weather_net_start(weather_state_t *shared_state, SemaphoreHandle_t state_mtx, bool *dirty_flag)
{
    s_state = shared_state;
    s_mtx = state_mtx;
    s_dirty = dirty_flag;
    s_events = xEventGroupCreate();

    /* Default event loop already created by eh_agent_start(). */
    esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, net_event_handler, NULL);
    esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, net_event_handler, NULL);

    /* Guard against Wi-Fi already having an IP before our handler registered. */
    esp_netif_t *sta = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    if (sta) {
        esp_netif_ip_info_t ip_info;
        if (esp_netif_get_ip_info(sta, &ip_info) == ESP_OK && ip_info.ip.addr != 0) {
            start_sntp_once();
            if (xSemaphoreTake(s_mtx, pdMS_TO_TICKS(200)) == pdTRUE) {
                update_wifi_meta_locked(&ip_info.ip);
                s_state->net_state = WEATHER_NET_LOCATING;
                snprintf(s_state->status_msg, sizeof(s_state->status_msg), "Locating city via IP...");
                xSemaphoreGive(s_mtx);
            }
            xEventGroupSetBits(s_events, BIT_WIFI_CONNECTED | BIT_REFRESH_NOW | BIT_RELOCATE_NOW);
        }
    }

    xTaskCreate(weather_net_task, "weather_net", 8192, NULL, 4, NULL);
}

void weather_net_request_refresh(bool force_relocate)
{
    if (!s_events) return;
    EventBits_t bits = BIT_REFRESH_NOW | (force_relocate ? BIT_RELOCATE_NOW : 0);
    xEventGroupSetBits(s_events, bits);
}
