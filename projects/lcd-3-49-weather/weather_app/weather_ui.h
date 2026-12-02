// SPDX-License-Identifier: MIT
#pragma once

#include "weather_model.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    WEATHER_ACT_NONE = 0,
    WEATHER_ACT_TOGGLE_UNIT = 1,
    WEATHER_ACT_CYCLE_ROT = 2,
    WEATHER_ACT_TOGGLE_VIEW = 3,
    WEATHER_ACT_REFRESH = 4,
} weather_action_t;

/**
 * Render the active weather dashboard into a logical RGB565 framebuffer
 * (host-endian RGB565, width = weather_rot_width(st->rotation), height = weather_rot_height(st->rotation)).
 */
void weather_ui_render(uint16_t *fb, const weather_state_t *st);

/**
 * Rotate & byte-swap the logical RGB565 framebuffer into the physical
 * 172x640 AXS15231B panel buffer (big-endian RGB565 for QSPI DMA).
 */
void weather_ui_blit_to_panel(const uint16_t *logical_fb,
                              uint16_t *panel_fb,
                              weather_rotation_t rot,
                              bool byte_swap);

/**
 * Classify a logical-coordinate tap into a UI action.
 */
weather_action_t weather_ui_hit_test(const weather_state_t *st, int lx, int ly);

#ifdef __cplusplus
}
#endif
