// SPDX-License-Identifier: MIT
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define ROUND_LCD_W       240
#define ROUND_LCD_H       240
#define ROUND_LCD_CX      120
#define ROUND_LCD_CY      120
#define ROUND_LCD_RADIUS  120

typedef enum {
    ROUND_PAGE_CLOCK = 0,
    ROUND_PAGE_IMU   = 1,
    ROUND_PAGE_TOUCH = 2,
    ROUND_PAGE_DIAG  = 3,
    ROUND_PAGE_COUNT = 4,
} round_page_t;

typedef enum {
    ROUND_ACT_NONE = 0,
    ROUND_ACT_NEXT_PAGE,
    ROUND_ACT_PREV_PAGE,
    ROUND_ACT_CYCLE_BRIGHTNESS,
    ROUND_ACT_TOUCH_COLOR,
    ROUND_ACT_TOUCH_CLEAR,
    ROUND_ACT_BOOTLOADER_TAP,
} round_action_t;

typedef struct {
    round_page_t page;

    /* Clock & time */
    bool     has_time;
    uint8_t  hour;
    uint8_t  minute;
    uint8_t  second;
    uint16_t year;
    uint8_t  month;
    uint8_t  day;
    uint8_t  wday; /* 0 = Sun .. 6 = Sat */
    uint32_t uptime_sec;
    int32_t  utc_offset_sec;
    char     city[28];

    /* QMI8658 6-axis IMU */
    bool     imu_ok;
    float    acc_x; /* g */
    float    acc_y; /* g */
    float    acc_z; /* g */
    float    gyr_x; /* dps */
    float    gyr_y; /* dps */
    float    gyr_z; /* dps */
    float    imu_temp_c;

    /* CST816S Capacitive Touch */
    bool     touch_ok;
    bool     touch_down;
    uint16_t touch_x;
    uint16_t touch_y;
    uint8_t  touch_gesture;
    uint8_t  ink_color_idx; /* 0..4 */
    uint32_t stroke_points;

    /* Battery & Backlight */
    float    battery_v;
    uint8_t  battery_pct;
    uint8_t  brightness_pct;

    /* Wi-Fi & EspHub */
    bool     wifi_connected;
    bool     esphub_connected;
    int8_t   wifi_rssi;
    char     wifi_ssid[33];
    char     ip_addr[20];
    uint32_t free_heap_kb;
    uint32_t free_psram_kb;

    /* Bootloader hold / double-tap confirmation */
    uint16_t boot_hold_ms;     /* > 0 shows circular countdown overlay */
    bool     bootloader_armed; /* tap once on Diagnostics screen to arm */
} round_state_t;
