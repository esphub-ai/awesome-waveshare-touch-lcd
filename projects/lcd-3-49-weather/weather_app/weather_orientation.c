// SPDX-License-Identifier: MIT
#include "weather_orientation.h"
#include <math.h>

#define ORIENT_EMA_ALPHA        0.22f
#define ORIENT_FLAT_Z_THRESH    0.88f
#define ORIENT_AXIS_ENTER_G     0.42f
#define ORIENT_AXIS_MARGIN_G    0.16f
#define ORIENT_HOLD_MS          400u

void weather_orient_init(weather_orient_t *ctx, weather_rotation_t initial)
{
    ctx->initialized = false;
    ctx->fx = 0.0f;
    ctx->fy = 0.0f;
    ctx->fz = 0.0f;
    ctx->current = initial;
    ctx->pending = initial;
    ctx->pending_ms = 0;
}

bool weather_orient_update(weather_orient_t *ctx, float ax, float ay, float az, uint32_t dt_ms)
{
    if (!ctx->initialized) {
        ctx->fx = ax;
        ctx->fy = ay;
        ctx->fz = az;
        ctx->initialized = true;
    } else {
        ctx->fx += ORIENT_EMA_ALPHA * (ax - ctx->fx);
        ctx->fy += ORIENT_EMA_ALPHA * (ay - ctx->fy);
        ctx->fz += ORIENT_EMA_ALPHA * (az - ctx->fz);
    }

    float abs_x = fabsf(ctx->fx);
    float abs_y = fabsf(ctx->fy);
    float abs_z = fabsf(ctx->fz);

    /* Ignore when lying nearly flat on a table so screen keeps last upright orientation. */
    if (abs_z > ORIENT_FLAT_Z_THRESH) {
        ctx->pending = ctx->current;
        ctx->pending_ms = 0;
        return false;
    }

    weather_rotation_t candidate = ctx->current;

    if (abs_x >= ORIENT_AXIS_ENTER_G && (abs_x - abs_y) >= ORIENT_AXIS_MARGIN_G) {
        /* QMI8658 X axis runs along the 640px display axis -> portrait (172x640) */
        candidate = (ctx->fx >= 0.0f) ? WEATHER_ROT_0 : WEATHER_ROT_180;
    } else if (abs_y >= ORIENT_AXIS_ENTER_G && (abs_y - abs_x) >= ORIENT_AXIS_MARGIN_G) {
        /* QMI8658 Y axis runs along the 172px display axis -> landscape (640x172) */
        candidate = (ctx->fy >= 0.0f) ? WEATHER_ROT_270 : WEATHER_ROT_90;
    } else {
        ctx->pending = ctx->current;
        ctx->pending_ms = 0;
        return false;
    }

    if (candidate == ctx->current) {
        ctx->pending = ctx->current;
        ctx->pending_ms = 0;
        return false;
    }

    if (candidate != ctx->pending) {
        ctx->pending = candidate;
        ctx->pending_ms = dt_ms;
        return false;
    }

    ctx->pending_ms += dt_ms;
    if (ctx->pending_ms >= ORIENT_HOLD_MS) {
        ctx->current = candidate;
        ctx->pending_ms = 0;
        return true;
    }

    return false;
}

void weather_touch_map(weather_rotation_t rot, uint16_t px, uint16_t py, int *lx, int *ly)
{
    int x = (int)px;
    int y = (int)py;
    if (x >= WEATHER_PANEL_W) x = WEATHER_PANEL_W - 1;
    if (y >= WEATHER_PANEL_H) y = WEATHER_PANEL_H - 1;

    switch (rot) {
    case WEATHER_ROT_0:
        *lx = x;
        *ly = y;
        break;
    case WEATHER_ROT_180:
        *lx = (WEATHER_PANEL_W - 1) - x;
        *ly = (WEATHER_PANEL_H - 1) - y;
        break;
    case WEATHER_ROT_90:
        *lx = y;
        *ly = (WEATHER_PANEL_W - 1) - x;
        break;
    case WEATHER_ROT_270:
        *lx = (WEATHER_PANEL_H - 1) - y;
        *ly = x;
        break;
    }
}
