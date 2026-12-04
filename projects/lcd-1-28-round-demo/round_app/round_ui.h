// SPDX-License-Identifier: MIT
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "round_model.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Draw a smooth stroke onto the 240x240 1-byte-per-pixel touch canvas (0 = empty, 1..5 = color). */
void round_ui_canvas_stroke(uint8_t *canvas, int x0, int y0, int x1, int y1, uint8_t color_idx);

/* Render the current state into a 240x240 RGB565 (host-endian) framebuffer. */
void round_ui_render(uint16_t *fb, const round_state_t *st, const uint8_t *touch_canvas);

/* Hit-test a tap at (x, y) on the current page. */
round_action_t round_ui_hit_test(const round_state_t *st, int x, int y);

/* Returns true if (x, y) falls inside a control button on the Touch page (rather than canvas). */
bool round_ui_touch_is_control(int x, int y);

#ifdef __cplusplus
}
#endif
