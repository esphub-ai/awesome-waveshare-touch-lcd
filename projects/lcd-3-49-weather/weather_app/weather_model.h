// SPDX-License-Identifier: MIT
#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define WEATHER_PANEL_W 172
#define WEATHER_PANEL_H 640

typedef enum {
    WEATHER_ROT_0 = 0,    /* Portrait 172x640 upright */
    WEATHER_ROT_90 = 1,   /* Landscape 640x172 upright */
    WEATHER_ROT_180 = 2,  /* Portrait 172x640 inverted 180 deg */
    WEATHER_ROT_270 = 3,  /* Landscape 640x172 inverted 180 deg */
} weather_rotation_t;

typedef enum {
    WEATHER_VIEW_DAILY = 0,
    WEATHER_VIEW_HOURLY = 1,
} weather_view_t;

typedef enum {
    WEATHER_NET_WIFI_CONNECTING = 0,
    WEATHER_NET_LOCATING = 1,
    WEATHER_NET_FETCHING = 2,
    WEATHER_NET_READY = 3,
    WEATHER_NET_ERROR = 4,
} weather_net_state_t;

typedef enum {
    WEATHER_CAT_CLEAR = 0,
    WEATHER_CAT_PARTLY_CLOUDY = 1,
    WEATHER_CAT_CLOUDY = 2,
    WEATHER_CAT_FOG = 3,
    WEATHER_CAT_DRIZZLE = 4,
    WEATHER_CAT_RAIN = 5,
    WEATHER_CAT_SNOW = 6,
    WEATHER_CAT_STORM = 7,
} weather_category_t;

typedef struct {
    uint8_t hour;        /* 0..23 */
    float temp_c;
    int wmo_code;
    uint8_t precip_prob; /* 0..100 */
} weather_hourly_t;

typedef struct {
    char weekday[4];     /* "MON" .. "SUN" */
    int wmo_code;
    float temp_max_c;
    float temp_min_c;
    float uv_max;
} weather_daily_t;

typedef struct {
    /* Network & sync */
    weather_net_state_t net_state;
    char status_msg[48];
    bool wifi_connected;
    int8_t wifi_rssi;
    char ip_str[20];
    uint16_t last_update_age_min;
    uint8_t anim_frame;

    /* Location (auto-detected from IP) */
    bool has_location;
    char city[40];
    char region[32];
    char country[8];
    double lat;
    double lon;
    int32_t utc_offset_sec;

    /* Current weather */
    bool has_weather;
    float temp_c;
    float feels_like_c;
    int humidity;
    float wind_kmh;
    int pressure_hpa;
    float uv_index;
    int wmo_code;
    bool is_day;
    float today_high_c;
    float today_low_c;
    char sunrise[8]; /* "06:34" */
    char sunset[8];  /* "16:54" */

    /* Forecasts */
    weather_hourly_t hourly[6];
    uint8_t hourly_count;
    weather_daily_t daily[4]; /* index 0 = today, 1..3 = upcoming */
    uint8_t daily_count;

    /* Local time */
    bool has_time;
    uint8_t local_hour;
    uint8_t local_min;
    uint8_t local_sec;
    uint8_t local_day;
    uint8_t local_month; /* 1..12 */
    uint8_t local_wday;  /* 0=Sun..6=Sat */

    /* UI & sensor state */
    weather_rotation_t rotation;
    bool auto_rotate;
    bool use_fahrenheit;
    weather_view_t view_mode;
    bool imu_ok;
    float imu_ax;
    float imu_ay;
    float imu_az;
} weather_state_t;

static inline bool weather_rot_is_landscape(weather_rotation_t rot)
{
    return rot == WEATHER_ROT_90 || rot == WEATHER_ROT_270;
}

static inline int weather_rot_width(weather_rotation_t rot)
{
    return weather_rot_is_landscape(rot) ? WEATHER_PANEL_H : WEATHER_PANEL_W;
}

static inline int weather_rot_height(weather_rotation_t rot)
{
    return weather_rot_is_landscape(rot) ? WEATHER_PANEL_W : WEATHER_PANEL_H;
}

#ifdef __cplusplus
}
#endif
