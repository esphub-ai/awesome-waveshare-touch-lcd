// SPDX-License-Identifier: MIT
#include "round_ui.h"
#include "round_fonts.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

typedef struct {
    uint8_t r, g, b;
} rgb_t;

static const rgb_t s_ink_colors[5] = {
    { 56, 189, 248}, /* Cyan */
    {255,  94,  91}, /* Coral */
    { 74, 222, 128}, /* Lime */
    {251, 191,  36}, /* Amber */
    {248, 250, 252}, /* White */
};

static const char *const s_ink_names[5] = {
    "CYN", "RED", "GRN", "AMB", "WHT"
};

static const char *const s_wday_names[7] = {
    "SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"
};

static const char *const s_month_names[12] = {
    "JAN", "FEB", "MAR", "APR", "MAY", "JUN",
    "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"
};

static inline uint16_t rgb_to_565(rgb_t c)
{
    return (uint16_t)(((c.r & 0xF8) << 8) | ((c.g & 0xFC) << 3) | (c.b >> 3));
}

static inline rgb_t rgb_from_565(uint16_t v)
{
    rgb_t c;
    c.r = (uint8_t)(((v >> 11) & 0x1F) * 255 / 31);
    c.g = (uint8_t)(((v >> 5) & 0x3F) * 255 / 63);
    c.b = (uint8_t)((v & 0x1F) * 255 / 31);
    return c;
}

static inline uint16_t blend_565(uint16_t dst, rgb_t src, uint8_t alpha)
{
    if (alpha == 0) return dst;
    if (alpha == 255) return rgb_to_565(src);
    rgb_t d = rgb_from_565(dst);
    uint8_t inv = (uint8_t)(255 - alpha);
    rgb_t out = {
        .r = (uint8_t)((src.r * alpha + d.r * inv + 127) / 255),
        .g = (uint8_t)((src.g * alpha + d.g * inv + 127) / 255),
        .b = (uint8_t)((src.b * alpha + d.b * inv + 127) / 255),
    };
    return rgb_to_565(out);
}

static inline void put_px(uint16_t *fb, int x, int y, rgb_t c, uint8_t a)
{
    if (x < 0 || x >= ROUND_LCD_W || y < 0 || y >= ROUND_LCD_H || a == 0) return;
    int idx = y * ROUND_LCD_W + x;
    fb[idx] = blend_565(fb[idx], c, a);
}

static inline float clampf(float v, float lo, float hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static void fill_radial_bg(uint16_t *fb, rgb_t center, rgb_t edge)
{
    for (int y = 0; y < ROUND_LCD_H; y++) {
        float dy = (float)(y - ROUND_LCD_CY);
        for (int x = 0; x < ROUND_LCD_W; x++) {
            float dx = (float)(x - ROUND_LCD_CX);
            float d2 = dx * dx + dy * dy;
            if (d2 > (float)(ROUND_LCD_RADIUS * ROUND_LCD_RADIUS)) {
                fb[y * ROUND_LCD_W + x] = 0x0000;
                continue;
            }
            float t = sqrtf(d2) / (float)ROUND_LCD_RADIUS;
            if (t > 1.0f) t = 1.0f;
            rgb_t c = {
                .r = (uint8_t)(center.r + (int)((edge.r - center.r) * t)),
                .g = (uint8_t)(center.g + (int)((edge.g - center.g) * t)),
                .b = (uint8_t)(center.b + (int)((edge.b - center.b) * t)),
            };
            fb[y * ROUND_LCD_W + x] = rgb_to_565(c);
        }
    }
}

static void draw_circle_aa(uint16_t *fb, float cx, float cy, float r, rgb_t col, uint8_t alpha)
{
    int x0 = (int)floorf(cx - r - 1.5f);
    int x1 = (int)ceilf(cx + r + 1.5f);
    int y0 = (int)floorf(cy - r - 1.5f);
    int y1 = (int)ceilf(cy + r + 1.5f);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= ROUND_LCD_W) x1 = ROUND_LCD_W - 1;
    if (y1 >= ROUND_LCD_H) y1 = ROUND_LCD_H - 1;

    for (int y = y0; y <= y1; y++) {
        float dy = (float)y + 0.5f - cy;
        for (int x = x0; x <= x1; x++) {
            float dx = (float)x + 0.5f - cx;
            float dist = sqrtf(dx * dx + dy * dy);
            float cov = clampf(r + 0.5f - dist, 0.0f, 1.0f);
            if (cov > 0.0f) {
                put_px(fb, x, y, col, (uint8_t)(cov * (float)alpha));
            }
        }
    }
}

static void draw_ring_aa(uint16_t *fb, float cx, float cy, float r, float thickness, rgb_t col, uint8_t alpha)
{
    float half = thickness * 0.5f;
    float r_out = r + half;
    float r_in = r - half;
    int x0 = (int)floorf(cx - r_out - 1.5f);
    int x1 = (int)ceilf(cx + r_out + 1.5f);
    int y0 = (int)floorf(cy - r_out - 1.5f);
    int y1 = (int)ceilf(cy + r_out + 1.5f);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= ROUND_LCD_W) x1 = ROUND_LCD_W - 1;
    if (y1 >= ROUND_LCD_H) y1 = ROUND_LCD_H - 1;

    for (int y = y0; y <= y1; y++) {
        float dy = (float)y + 0.5f - cy;
        for (int x = x0; x <= x1; x++) {
            float dx = (float)x + 0.5f - cx;
            float dist = sqrtf(dx * dx + dy * dy);
            float cov_out = clampf(r_out + 0.5f - dist, 0.0f, 1.0f);
            float cov_in = clampf(dist - (r_in - 0.5f), 0.0f, 1.0f);
            float cov = cov_out < cov_in ? cov_out : cov_in;
            if (cov > 0.0f) {
                put_px(fb, x, y, col, (uint8_t)(cov * (float)alpha));
            }
        }
    }
}

static void draw_arc_aa(uint16_t *fb, float cx, float cy, float r, float thickness,
                        float start_deg, float sweep_deg, rgb_t col, uint8_t alpha)
{
    if (sweep_deg <= 0.1f) return;
    float half = thickness * 0.5f;
    float r_out = r + half;
    float r_in = r - half;
    int x0 = (int)floorf(cx - r_out - 1.5f);
    int x1 = (int)ceilf(cx + r_out + 1.5f);
    int y0 = (int)floorf(cy - r_out - 1.5f);
    int y1 = (int)ceilf(cy + r_out + 1.5f);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= ROUND_LCD_W) x1 = ROUND_LCD_W - 1;
    if (y1 >= ROUND_LCD_H) y1 = ROUND_LCD_H - 1;

    for (int y = y0; y <= y1; y++) {
        float dy = (float)y + 0.5f - cy;
        for (int x = x0; x <= x1; x++) {
            float dx = (float)x + 0.5f - cx;
            float dist = sqrtf(dx * dx + dy * dy);
            float cov_out = clampf(r_out + 0.5f - dist, 0.0f, 1.0f);
            float cov_in = clampf(dist - (r_in - 0.5f), 0.0f, 1.0f);
            float cov = cov_out < cov_in ? cov_out : cov_in;
            if (cov <= 0.0f) continue;

            /* Angle: 0 deg at 12 o'clock, increasing clockwise */
            float ang = atan2f(dx, -dy) * (180.0f / (float)M_PI);
            if (ang < 0.0f) ang += 360.0f;
            float rel = ang - start_deg;
            while (rel < 0.0f) rel += 360.0f;
            while (rel >= 360.0f) rel -= 360.0f;
            if (rel <= sweep_deg) {
                put_px(fb, x, y, col, (uint8_t)(cov * (float)alpha));
            }
        }
    }
}

static void draw_capsule_aa(uint16_t *fb, float x0, float y0, float x1, float y1,
                            float radius, rgb_t col, uint8_t alpha)
{
    float minx = (x0 < x1 ? x0 : x1) - radius - 1.5f;
    float maxx = (x0 > x1 ? x0 : x1) + radius + 1.5f;
    float miny = (y0 < y1 ? y0 : y1) - radius - 1.5f;
    float maxy = (y0 > y1 ? y0 : y1) + radius + 1.5f;
    int ix0 = (int)floorf(minx);
    int ix1 = (int)ceilf(maxx);
    int iy0 = (int)floorf(miny);
    int iy1 = (int)ceilf(maxy);
    if (ix0 < 0) ix0 = 0;
    if (iy0 < 0) iy0 = 0;
    if (ix1 >= ROUND_LCD_W) ix1 = ROUND_LCD_W - 1;
    if (iy1 >= ROUND_LCD_H) iy1 = ROUND_LCD_H - 1;

    float vx = x1 - x0;
    float vy = y1 - y0;
    float len2 = vx * vx + vy * vy;

    for (int y = iy0; y <= iy1; y++) {
        float py = (float)y + 0.5f - y0;
        for (int x = ix0; x <= ix1; x++) {
            float px = (float)x + 0.5f - x0;
            float t = (len2 > 1e-4f) ? clampf((px * vx + py * vy) / len2, 0.0f, 1.0f) : 0.0f;
            float dx = px - vx * t;
            float dy = py - vy * t;
            float dist = sqrtf(dx * dx + dy * dy);
            float cov = clampf(radius + 0.5f - dist, 0.0f, 1.0f);
            if (cov > 0.0f) {
                put_px(fb, x, y, col, (uint8_t)(cov * (float)alpha));
            }
        }
    }
}

static void fill_rrect(uint16_t *fb, int x, int y, int w, int h, int r, rgb_t col, uint8_t alpha)
{
    if (w <= 0 || h <= 0) return;
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    for (int py = y; py < y + h; py++) {
        for (int px = x; px < x + w; px++) {
            float dx = 0.0f, dy = 0.0f;
            if (px < x + r) dx = (float)(x + r - px) - 0.5f;
            else if (px >= x + w - r) dx = (float)(px - (x + w - r - 1)) - 0.5f;
            if (py < y + r) dy = (float)(y + r - py) - 0.5f;
            else if (py >= y + h - r) dy = (float)(py - (y + h - r - 1)) - 0.5f;
            if (dx > 0.0f && dy > 0.0f) {
                float dist = sqrtf(dx * dx + dy * dy);
                float cov = clampf((float)r - dist + 0.5f, 0.0f, 1.0f);
                if (cov > 0.0f) put_px(fb, px, py, col, (uint8_t)(cov * (float)alpha));
            } else {
                put_px(fb, px, py, col, alpha);
            }
        }
    }
}

static void stroke_rrect(uint16_t *fb, int x, int y, int w, int h, int r, rgb_t col, uint8_t alpha)
{
    if (w <= 2 || h <= 2) return;
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    for (int py = y; py < y + h; py++) {
        for (int px = x; px < x + w; px++) {
            float dx = 0.0f, dy = 0.0f;
            if (px < x + r) dx = (float)(x + r - px) - 0.5f;
            else if (px >= x + w - r) dx = (float)(px - (x + w - r - 1)) - 0.5f;
            if (py < y + r) dy = (float)(y + r - py) - 0.5f;
            else if (py >= y + h - r) dy = (float)(py - (y + h - r - 1)) - 0.5f;
            if (dx > 0.0f && dy > 0.0f) {
                float dist = sqrtf(dx * dx + dy * dy);
                float d = fabsf(dist - ((float)r - 0.5f));
                float cov = clampf(1.0f - d, 0.0f, 1.0f);
                if (cov > 0.0f) put_px(fb, px, py, col, (uint8_t)(cov * (float)alpha));
            } else if (px == x || px == x + w - 1 || py == y || py == y + h - 1) {
                put_px(fb, px, py, col, alpha);
            }
        }
    }
}

static const round_glyph_t *find_glyph(const round_font_t *font, uint8_t ch)
{
    for (uint16_t i = 0; i < font->glyph_count; i++) {
        if (font->glyphs[i].code == ch) {
            return &font->glyphs[i];
        }
    }
    return NULL;
}

static int text_width(const round_font_t *font, const char *s)
{
    int w = 0;
    while (*s) {
        uint8_t ch = (uint8_t)*s++;
        if (ch == 0xC2 && (uint8_t)*s == 0xB0) {
            ch = 0x7F; /* UTF-8 degree sign */
            s++;
        }
        const round_glyph_t *g = find_glyph(font, ch);
        w += g ? g->advance : 6;
    }
    return w;
}

static void draw_text(uint16_t *fb, const round_font_t *font, int x, int y_top,
                      const char *s, rgb_t col, uint8_t alpha)
{
    int pen_x = x;
    int baseline = y_top + font->ascent;
    while (*s) {
        uint8_t ch = (uint8_t)*s++;
        if (ch == 0xC2 && (uint8_t)*s == 0xB0) {
            ch = 0x7F;
            s++;
        }
        const round_glyph_t *g = find_glyph(font, ch);
        if (!g) {
            pen_x += 6;
            continue;
        }
        int gx = pen_x + g->x_off;
        int gy = baseline - g->y_off;
        uint32_t bit_idx = 0;
        const uint8_t *bm = font->bitmap + g->offset;
        for (int row = 0; row < g->height; row++) {
            for (int c = 0; c < g->width; c++) {
                uint8_t byte = bm[bit_idx >> 1];
                uint8_t nib = (bit_idx & 1u) ? (byte & 0x0Fu) : (byte >> 4);
                bit_idx++;
                if (nib > 0) {
                    uint8_t a = (uint8_t)((nib * 17u * alpha + 127u) / 255u);
                    put_px(fb, gx + c, gy + row, col, a);
                }
            }
        }
        pen_x += g->advance;
    }
}

static void draw_text_centered(uint16_t *fb, const round_font_t *font, int cx, int y_top,
                               const char *s, rgb_t col, uint8_t alpha)
{
    int w = text_width(font, s);
    draw_text(fb, font, cx - w / 2, y_top, s, col, alpha);
}

static void draw_page_dots(uint16_t *fb, round_page_t active, int y)
{
    const int spacing = 12;
    const int start_x = ROUND_LCD_CX - ((ROUND_PAGE_COUNT - 1) * spacing) / 2;
    for (int i = 0; i < ROUND_PAGE_COUNT; i++) {
        bool is_cur = (i == (int)active);
        rgb_t c = is_cur ? (rgb_t){56, 189, 248} : (rgb_t){71, 85, 105};
        draw_circle_aa(fb, (float)(start_x + i * spacing), (float)y, is_cur ? 3.2f : 2.1f, c, 255);
    }
}

/* ---------- Page 0: Analog + Digital Round Watchface ---------- */
static void render_page_clock(uint16_t *fb, const round_state_t *st)
{
    fill_radial_bg(fb, (rgb_t){16, 28, 52}, (rgb_t){6, 10, 20});

    /* Outer subtle bezel ring */
    draw_ring_aa(fb, ROUND_LCD_CX, ROUND_LCD_CY, 117.0f, 1.5f, (rgb_t){40, 66, 108}, 180);

    /* 60 minute / 12 hour ticks */
    for (int i = 0; i < 60; i++) {
        float rad = (float)i * (float)(M_PI / 30.0);
        float s = sinf(rad);
        float c = -cosf(rad);
        bool is_hour = (i % 5 == 0);
        bool is_cardinal = (i % 15 == 0);
        float r0 = is_cardinal ? 100.0f : (is_hour ? 104.0f : 110.0f);
        float r1 = 114.5f;
        float w = is_cardinal ? 1.8f : (is_hour ? 1.2f : 0.7f);
        rgb_t col = is_cardinal ? (rgb_t){56, 189, 248}
                  : (is_hour ? (rgb_t){186, 210, 238} : (rgb_t){65, 86, 118});
        draw_capsule_aa(fb,
                        ROUND_LCD_CX + s * r0, ROUND_LCD_CY + c * r0,
                        ROUND_LCD_CX + s * r1, ROUND_LCD_CY + c * r1,
                        w, col, 240);
    }

    draw_page_dots(fb, st->page, 26);

    /* Top status pill: EspHub dot + battery voltage */
    char top_buf[24];
    snprintf(top_buf, sizeof(top_buf), "%.2fV", st->battery_v);
    fill_rrect(fb, 84, 36, 72, 18, 9, (rgb_t){18, 32, 58}, 210);
    stroke_rrect(fb, 84, 36, 72, 18, 9, (rgb_t){56, 92, 138}, 180);
    rgb_t net_col = st->esphub_connected ? (rgb_t){34, 197, 94}
                  : (st->wifi_connected ? (rgb_t){56, 189, 248} : (rgb_t){245, 158, 11});
    draw_circle_aa(fb, 95.0f, 45.0f, 3.2f, net_col, 255);
    draw_text(fb, &font_noto_12, 104, 38, top_buf, (rgb_t){226, 236, 248}, 255);

    /* Digital time + date sub-dial (drawn underneath analog hands for layered watch look) */
    uint8_t hh = st->has_time ? st->hour : (uint8_t)((st->uptime_sec / 3600u) % 24u);
    uint8_t mm = st->has_time ? st->minute : (uint8_t)((st->uptime_sec / 60u) % 60u);
    uint8_t ss = st->has_time ? st->second : (uint8_t)(st->uptime_sec % 60u);

    fill_rrect(fb, 60, 144, 120, 28, 12, (rgb_t){12, 22, 42}, 215);
    stroke_rrect(fb, 60, 144, 120, 28, 12, (rgb_t){46, 82, 128}, 180);
    char time_str[16];
    snprintf(time_str, sizeof(time_str), "%02u:%02u:%02u", hh, mm, ss);
    draw_text_centered(fb, &font_noto_18b, ROUND_LCD_CX, 148, time_str, (rgb_t){241, 245, 249}, 255);

    char sub_str[40];
    if (st->has_time) {
        const char *wd = s_wday_names[st->wday % 7];
        const char *mo = s_month_names[(st->month >= 1 && st->month <= 12) ? (st->month - 1) : 0];
        if (st->city[0]) {
            snprintf(sub_str, sizeof(sub_str), "%s %s %02u | %.12s", wd, mo, st->day, st->city);
        } else {
            snprintf(sub_str, sizeof(sub_str), "%s %s %02u %04u", wd, mo, st->day, st->year);
        }
    } else {
        snprintf(sub_str, sizeof(sub_str), "%s",
                 st->wifi_connected ? "SYNCING TIME..." : "ESPHUB ROUND 1.28");
    }
    draw_text_centered(fb, &font_noto_12, ROUND_LCD_CX, 178, sub_str, (rgb_t){148, 178, 214}, 255);

    /* Bottom interactive brightness pill */
    char bl_str[16];
    snprintf(bl_str, sizeof(bl_str), "BL %u%%", st->brightness_pct);
    fill_rrect(fb, 92, 198, 56, 17, 8, (rgb_t){20, 36, 66}, 200);
    draw_text_centered(fb, &font_noto_12, ROUND_LCD_CX, 199, bl_str, (rgb_t){125, 211, 252}, 240);

    /* Analog clock hands */
    float sec_deg = (float)ss * 6.0f;
    float min_deg = ((float)mm + (float)ss / 60.0f) * 6.0f;
    float hr_deg  = ((float)(hh % 12u) + (float)mm / 60.0f) * 30.0f;

    float hr_rad  = hr_deg * (float)(M_PI / 180.0);
    float min_rad = min_deg * (float)(M_PI / 180.0);
    float sec_rad = sec_deg * (float)(M_PI / 180.0);

    /* Hour hand with shadow */
    draw_capsule_aa(fb, ROUND_LCD_CX, ROUND_LCD_CY + 2.0f,
                    ROUND_LCD_CX + sinf(hr_rad) * 48.0f,
                    ROUND_LCD_CY - cosf(hr_rad) * 48.0f + 2.0f,
                    3.6f, (rgb_t){4, 8, 16}, 140);
    draw_capsule_aa(fb, ROUND_LCD_CX, ROUND_LCD_CY,
                    ROUND_LCD_CX + sinf(hr_rad) * 48.0f,
                    ROUND_LCD_CY - cosf(hr_rad) * 48.0f,
                    2.9f, (rgb_t){226, 232, 240}, 255);

    /* Minute hand */
    draw_capsule_aa(fb, ROUND_LCD_CX, ROUND_LCD_CY + 2.0f,
                    ROUND_LCD_CX + sinf(min_rad) * 76.0f,
                    ROUND_LCD_CY - cosf(min_rad) * 76.0f + 2.0f,
                    2.6f, (rgb_t){4, 8, 16}, 140);
    draw_capsule_aa(fb, ROUND_LCD_CX, ROUND_LCD_CY,
                    ROUND_LCD_CX + sinf(min_rad) * 76.0f,
                    ROUND_LCD_CY - cosf(min_rad) * 76.0f,
                    2.0f, (rgb_t){248, 250, 252}, 255);

    /* Second hand (coral red + tail) */
    draw_capsule_aa(fb,
                    ROUND_LCD_CX - sinf(sec_rad) * 18.0f,
                    ROUND_LCD_CY + cosf(sec_rad) * 18.0f,
                    ROUND_LCD_CX + sinf(sec_rad) * 88.0f,
                    ROUND_LCD_CY - cosf(sec_rad) * 88.0f,
                    1.1f, (rgb_t){255, 94, 91}, 255);

    /* Center cap */
    draw_circle_aa(fb, ROUND_LCD_CX, ROUND_LCD_CY, 5.2f, (rgb_t){255, 94, 91}, 255);
    draw_circle_aa(fb, ROUND_LCD_CX, ROUND_LCD_CY, 2.2f, (rgb_t){12, 20, 38}, 255);
}

/* ---------- Page 1: QMI8658 6-Axis IMU Bubble Level ---------- */
static void render_page_imu(uint16_t *fb, const round_state_t *st)
{
    fill_radial_bg(fb, (rgb_t){14, 30, 48}, (rgb_t){6, 12, 22});
    draw_ring_aa(fb, ROUND_LCD_CX, ROUND_LCD_CY, 117.0f, 1.5f, (rgb_t){40, 76, 108}, 180);

    draw_page_dots(fb, st->page, 18);
    draw_text_centered(fb, &font_noto_14b, ROUND_LCD_CX, 28, "IMU 6-AXIS", (rgb_t){186, 230, 253}, 255);

    /* Circular spirit bubble level at (120, 100), radius 46 */
    const float bcx = 120.0f;
    const float bcy = 100.0f;
    const float br = 46.0f;

    draw_circle_aa(fb, bcx, bcy, br, (rgb_t){10, 20, 36}, 235);
    draw_ring_aa(fb, bcx, bcy, br, 1.5f, (rgb_t){56, 130, 180}, 220);
    draw_ring_aa(fb, bcx, bcy, 29.0f, 1.0f, (rgb_t){40, 76, 110}, 170);
    draw_ring_aa(fb, bcx, bcy, 13.0f, 1.0f, (rgb_t){56, 108, 148}, 190);

    /* Crosshair */
    draw_capsule_aa(fb, bcx - br + 4.0f, bcy, bcx + br - 4.0f, bcy, 0.5f, (rgb_t){52, 86, 120}, 150);
    draw_capsule_aa(fb, bcx, bcy - br + 4.0f, bcx, bcy + br - 4.0f, 0.5f, (rgb_t){52, 86, 120}, 150);

    /* Compute tilt & bubble position from accelerometer */
    float tilt_mag = sqrtf(st->acc_x * st->acc_x + st->acc_y * st->acc_y);
    float bx = clampf(st->acc_x, -1.0f, 1.0f) * 34.0f;
    float by = clampf(-st->acc_y, -1.0f, 1.0f) * 34.0f;
    float bdist = sqrtf(bx * bx + by * by);
    if (bdist > 34.0f) {
        bx = bx * (34.0f / bdist);
        by = by * (34.0f / bdist);
    }

    rgb_t bub_col = (tilt_mag < 0.08f) ? (rgb_t){34, 197, 94}
                  : (tilt_mag < 0.45f) ? (rgb_t){56, 189, 248}
                                       : (rgb_t){251, 191, 36};
    draw_circle_aa(fb, bcx + bx, bcy + by, 14.5f, bub_col, 65);
    draw_circle_aa(fb, bcx + bx, bcy + by, 10.0f, bub_col, 245);
    draw_circle_aa(fb, bcx + bx - 3.0f, bcy + by - 3.0f, 2.8f, (rgb_t){255, 255, 255}, 180);

    /* Pitch / Roll side labels */
    float roll_deg = atan2f(st->acc_x, sqrtf(st->acc_y * st->acc_y + st->acc_z * st->acc_z)) * (180.0f / (float)M_PI);
    float pitch_deg = atan2f(st->acc_y, sqrtf(st->acc_x * st->acc_x + st->acc_z * st->acc_z)) * (180.0f / (float)M_PI);
    char side_l[16], side_r[16];
    snprintf(side_l, sizeof(side_l), "%+.0f\xC2\xB0", roll_deg);
    snprintf(side_r, sizeof(side_r), "%+.0f\xC2\xB0", pitch_deg);
    draw_text_centered(fb, &font_noto_12, 42, 84, "ROLL", (rgb_t){120, 152, 188}, 255);
    draw_text_centered(fb, &font_noto_14b, 42, 99, side_l, (rgb_t){241, 245, 249}, 255);
    draw_text_centered(fb, &font_noto_12, 198, 84, "PITCH", (rgb_t){120, 152, 188}, 255);
    draw_text_centered(fb, &font_noto_14b, 198, 99, side_r, (rgb_t){241, 245, 249}, 255);

    /* Accel + Gyro numeric card */
    fill_rrect(fb, 34, 152, 172, 44, 10, (rgb_t){14, 26, 46}, 220);
    stroke_rrect(fb, 34, 152, 172, 44, 10, (rgb_t){44, 78, 118}, 180);

    char acc_line[48], gyr_line[48];
    snprintf(acc_line, sizeof(acc_line), "A %+.2f %+.2f %+.2fg", st->acc_x, st->acc_y, st->acc_z);
    snprintf(gyr_line, sizeof(gyr_line), "G %+4.0f %+4.0f %+4.0f", st->gyr_x, st->gyr_y, st->gyr_z);
    draw_text_centered(fb, &font_noto_12, ROUND_LCD_CX, 158, acc_line, (rgb_t){125, 211, 252}, 255);
    draw_text_centered(fb, &font_noto_12, ROUND_LCD_CX, 176, gyr_line, (rgb_t){203, 213, 225}, 255);

    /* Footer */
    char foot[32];
    if (st->imu_ok) {
        snprintf(foot, sizeof(foot), "QMI8658 | %.1f\xC2\xB0""C", st->imu_temp_c);
        draw_text_centered(fb, &font_noto_12, ROUND_LCD_CX, 202, foot, (rgb_t){134, 239, 172}, 240);
    } else {
        draw_text_centered(fb, &font_noto_12, ROUND_LCD_CX, 202, "QMI8658 NOT FOUND", (rgb_t){248, 113, 113}, 255);
    }
}

/* ---------- Page 2: Capacitive Touch Paint Pad ---------- */
static void render_page_touch(uint16_t *fb, const round_state_t *st, const uint8_t *touch_canvas)
{
    fill_radial_bg(fb, (rgb_t){12, 18, 32}, (rgb_t){6, 9, 18});
    draw_ring_aa(fb, ROUND_LCD_CX, ROUND_LCD_CY, 117.0f, 1.5f, (rgb_t){52, 84, 128}, 200);

    /* Subtle dot grid inside drawing area */
    for (int gy = 56; gy <= 176; gy += 24) {
        for (int gx = 36; gx <= 204; gx += 24) {
            int dx = gx - ROUND_LCD_CX;
            int dy = gy - ROUND_LCD_CY;
            if (dx * dx + dy * dy < 104 * 104) {
                put_px(fb, gx, gy, (rgb_t){44, 62, 92}, 150);
            }
        }
    }

    /* Blit user strokes from touch canvas */
    if (touch_canvas) {
        for (int y = 0; y < ROUND_LCD_H; y++) {
            int dy = y - ROUND_LCD_CY;
            for (int x = 0; x < ROUND_LCD_W; x++) {
                uint8_t ci = touch_canvas[y * ROUND_LCD_W + x];
                if (ci >= 1 && ci <= 5) {
                    int dx = x - ROUND_LCD_CX;
                    if (dx * dx + dy * dy <= 115 * 115) {
                        fb[y * ROUND_LCD_W + x] = rgb_to_565(s_ink_colors[ci - 1]);
                    }
                }
            }
        }
    }

    /* Prompt hint when canvas is empty */
    if (st->stroke_points == 0) {
        draw_text_centered(fb, &font_noto_14b, ROUND_LCD_CX, 108, "DRAW HERE", (rgb_t){71, 96, 134}, 220);
        draw_text_centered(fb, &font_noto_12, ROUND_LCD_CX, 128, "CST816S CAPACITIVE", (rgb_t){58, 80, 114}, 200);
    }

    /* Live touch reticle */
    if (st->touch_down) {
        rgb_t ink = s_ink_colors[st->ink_color_idx % 5];
        draw_ring_aa(fb, (float)st->touch_x, (float)st->touch_y, 11.0f, 1.5f, ink, 220);
    }

    /* Top coordinate pill */
    draw_page_dots(fb, st->page, 18);
    char coord[32];
    if (st->touch_down || st->stroke_points > 0) {
        snprintf(coord, sizeof(coord), "X:%03u Y:%03u", st->touch_x, st->touch_y);
    } else {
        snprintf(coord, sizeof(coord), "TOUCH PAD");
    }
    fill_rrect(fb, 68, 28, 104, 20, 10, (rgb_t){15, 26, 48}, 220);
    stroke_rrect(fb, 68, 28, 104, 20, 10, (rgb_t){52, 86, 128}, 180);
    draw_text_centered(fb, &font_noto_12, ROUND_LCD_CX, 31, coord, (rgb_t){226, 236, 248}, 255);

    /* Bottom control pills: INK | CLR | NEXT> */
    rgb_t ink = s_ink_colors[st->ink_color_idx % 5];
    fill_rrect(fb, 46, 184, 48, 24, 12, (rgb_t){18, 32, 56}, 235);
    stroke_rrect(fb, 46, 184, 48, 24, 12, ink, 220);
    draw_circle_aa(fb, 57.0f, 196.0f, 4.0f, ink, 255);
    draw_text(fb, &font_noto_12, 64, 189, s_ink_names[st->ink_color_idx % 5], (rgb_t){241, 245, 249}, 255);

    fill_rrect(fb, 98, 184, 44, 24, 12, (rgb_t){24, 34, 54}, 235);
    stroke_rrect(fb, 98, 184, 44, 24, 12, (rgb_t){100, 116, 139}, 200);
    draw_text_centered(fb, &font_noto_12, 120, 189, "CLR", (rgb_t){226, 232, 240}, 255);

    fill_rrect(fb, 146, 184, 48, 24, 12, (rgb_t){18, 42, 68}, 235);
    stroke_rrect(fb, 146, 184, 48, 24, 12, (rgb_t){56, 189, 248}, 210);
    draw_text_centered(fb, &font_noto_12, 170, 189, "NEXT>", (rgb_t){125, 211, 252}, 255);
}

/* ---------- Page 3: System, Battery, Wi-Fi & Color Diagnostics ---------- */
static void render_page_diag(uint16_t *fb, const round_state_t *st)
{
    fill_radial_bg(fb, (rgb_t){16, 24, 44}, (rgb_t){6, 10, 20});
    draw_ring_aa(fb, ROUND_LCD_CX, ROUND_LCD_CY, 117.0f, 1.5f, (rgb_t){44, 72, 112}, 180);

    draw_page_dots(fb, st->page, 18);
    draw_text_centered(fb, &font_noto_14b, ROUND_LCD_CX, 27, "DIAGNOSTICS", (rgb_t){186, 230, 253}, 255);

    /* RGB + CMY + W color purity verification bar */
    static const rgb_t swatches[6] = {
        {255,   0,   0},
        {  0, 255,   0},
        {  0,   0, 255},
        {  0, 255, 255},
        {255, 180,   0},
        {255, 255, 255},
    };
    const int bar_x = 48;
    const int bar_w = 144;
    const int sw_w = bar_w / 6;
    for (int i = 0; i < 6; i++) {
        fill_rrect(fb, bar_x + i * sw_w, 46, sw_w - 2, 12, 3, swatches[i], 255);
    }

    /* Card 1: Battery & Backlight (tappable to cycle BL) */
    fill_rrect(fb, 26, 65, 188, 32, 9, (rgb_t){14, 28, 50}, 225);
    stroke_rrect(fb, 26, 65, 188, 32, 9, (rgb_t){48, 84, 124}, 180);
    char bat_line[36];
    snprintf(bat_line, sizeof(bat_line), "BAT %.2fV (%u%%)", st->battery_v, st->battery_pct);
    draw_text(fb, &font_noto_12, 36, 69, bat_line, (rgb_t){241, 245, 249}, 255);
    char bl_line[16];
    snprintf(bl_line, sizeof(bl_line), "BL %u%%", st->brightness_pct);
    draw_text(fb, &font_noto_12, 162, 69, bl_line, (rgb_t){125, 211, 252}, 255);
    /* Battery progress bar */
    fill_rrect(fb, 36, 86, 168, 5, 2, (rgb_t){30, 48, 76}, 255);
    int fill_w = (int)((168u * (uint32_t)st->battery_pct) / 100u);
    if (fill_w < 6 && st->battery_pct > 0) fill_w = 6;
    rgb_t bat_col = st->battery_pct > 40 ? (rgb_t){34, 197, 94}
                  : (st->battery_pct > 15 ? (rgb_t){251, 191, 36} : (rgb_t){239, 68, 68});
    if (fill_w > 0) fill_rrect(fb, 36, 86, fill_w, 5, 2, bat_col, 255);

    /* Card 2: Wi-Fi & EspHub */
    fill_rrect(fb, 24, 102, 192, 36, 9, (rgb_t){14, 28, 50}, 225);
    stroke_rrect(fb, 24, 102, 192, 36, 9, (rgb_t){48, 84, 124}, 180);
    rgb_t hub_col = st->esphub_connected ? (rgb_t){34, 197, 94} : (rgb_t){251, 191, 36};
    draw_circle_aa(fb, 35.0f, 113.0f, 3.2f, hub_col, 255);
    char net1[44], net2[44];
    if (st->wifi_connected) {
        snprintf(net1, sizeof(net1), "%.14s (%ddBm)",
                 st->wifi_ssid[0] ? st->wifi_ssid : "Wi-Fi", (int)st->wifi_rssi);
        snprintf(net2, sizeof(net2), "%s | %s",
                 st->ip_addr[0] ? st->ip_addr : "DHCP",
                 st->esphub_connected ? "HUB OK" : "HUB...");
    } else {
        snprintf(net1, sizeof(net1), "Wi-Fi Connecting...");
        snprintf(net2, sizeof(net2), "EspHub SDK Managed");
    }
    draw_text(fb, &font_noto_12, 43, 106, net1, (rgb_t){241, 245, 249}, 255);
    draw_text(fb, &font_noto_12, 36, 121, net2, (rgb_t){148, 178, 214}, 255);

    /* Card 3: Sensors & Memory */
    fill_rrect(fb, 32, 143, 176, 34, 9, (rgb_t){14, 28, 50}, 225);
    stroke_rrect(fb, 32, 143, 176, 34, 9, (rgb_t){48, 84, 124}, 180);
    char hw1[40], hw2[40];
    snprintf(hw1, sizeof(hw1), "IMU:%s  TOUCH:%s",
             st->imu_ok ? "OK" : "--", st->touch_ok ? "OK" : "--");
    snprintf(hw2, sizeof(hw2), "RAM %luK | PSRAM %luK",
             (unsigned long)st->free_heap_kb, (unsigned long)st->free_psram_kb);
    draw_text_centered(fb, &font_noto_12, ROUND_LCD_CX, 146, hw1, (rgb_t){134, 239, 172}, 255);
    draw_text_centered(fb, &font_noto_12, ROUND_LCD_CX, 161, hw2, (rgb_t){148, 178, 214}, 255);

    /* Bottom Bootloader pill */
    if (st->bootloader_armed) {
        fill_rrect(fb, 58, 185, 124, 24, 12, (rgb_t){220, 38, 38}, 245);
        draw_text_centered(fb, &font_noto_12, ROUND_LCD_CX, 190, "TAP TO REBOOT", (rgb_t){255, 255, 255}, 255);
    } else {
        fill_rrect(fb, 66, 185, 108, 24, 12, (rgb_t){48, 18, 28}, 220);
        stroke_rrect(fb, 66, 185, 108, 24, 12, (rgb_t){220, 76, 86}, 200);
        draw_text_centered(fb, &font_noto_12, ROUND_LCD_CX, 190, "BOOTLOADER", (rgb_t){252, 165, 165}, 255);
    }
}

/* ---------- Global 3-Second BOOT Hold Overlay ---------- */
static void render_boot_overlay(uint16_t *fb, uint16_t hold_ms)
{
    /* Darken framebuffer */
    for (int i = 0; i < ROUND_LCD_W * ROUND_LCD_H; i++) {
        fb[i] = blend_565(fb[i], (rgb_t){4, 8, 16}, 190);
    }
    float frac = clampf((float)hold_ms / 3000.0f, 0.0f, 1.0f);
    draw_ring_aa(fb, ROUND_LCD_CX, ROUND_LCD_CY, 76.0f, 8.0f, (rgb_t){42, 56, 78}, 220);
    draw_arc_aa(fb, ROUND_LCD_CX, ROUND_LCD_CY, 76.0f, 8.0f, 0.0f, frac * 360.0f, (rgb_t){251, 191, 36}, 255);

    draw_text_centered(fb, &font_noto_14b, ROUND_LCD_CX, 98, "ESPHUB LOADER", (rgb_t){255, 255, 255}, 255);
    char cd[24];
    float rem = clampf((3000.0f - (float)hold_ms) / 1000.0f, 0.0f, 3.0f);
    snprintf(cd, sizeof(cd), "HOLD %.1fs...", rem);
    draw_text_centered(fb, &font_noto_14b, ROUND_LCD_CX, 122, cd, (rgb_t){251, 191, 36}, 255);
}

void round_ui_canvas_stroke(uint8_t *canvas, int x0, int y0, int x1, int y1, uint8_t color_idx)
{
    if (!canvas || color_idx < 1 || color_idx > 5) return;
    int dx = x1 - x0;
    int dy = y1 - y0;
    int steps = (dx < 0 ? -dx : dx);
    int ady = (dy < 0 ? -dy : dy);
    if (ady > steps) steps = ady;
    if (steps < 1) steps = 1;

    const int brush_r = 3;
    for (int s = 0; s <= steps; s++) {
        int cx = x0 + (dx * s) / steps;
        int cy = y0 + (dy * s) / steps;
        for (int oy = -brush_r; oy <= brush_r; oy++) {
            int py = cy + oy;
            if (py < 0 || py >= ROUND_LCD_H) continue;
            for (int ox = -brush_r; ox <= brush_r; ox++) {
                if (ox * ox + oy * oy > brush_r * brush_r) continue;
                int px = cx + ox;
                if (px < 0 || px >= ROUND_LCD_W) continue;
                int rdx = px - ROUND_LCD_CX;
                int rdy = py - ROUND_LCD_CY;
                if (rdx * rdx + rdy * rdy <= 112 * 112) {
                    canvas[py * ROUND_LCD_W + px] = color_idx;
                }
            }
        }
    }
}

void round_ui_render(uint16_t *fb, const round_state_t *st, const uint8_t *touch_canvas)
{
    if (!fb || !st) return;

    switch (st->page) {
    case ROUND_PAGE_CLOCK:
        render_page_clock(fb, st);
        break;
    case ROUND_PAGE_IMU:
        render_page_imu(fb, st);
        break;
    case ROUND_PAGE_TOUCH:
        render_page_touch(fb, st, touch_canvas);
        break;
    case ROUND_PAGE_DIAG:
    default:
        render_page_diag(fb, st);
        break;
    }

    if (st->boot_hold_ms > 0) {
        render_boot_overlay(fb, st->boot_hold_ms);
    }
}

bool round_ui_touch_is_control(int x, int y)
{
    return (y >= 178 && y <= 220 && x >= 38 && x <= 202);
}

round_action_t round_ui_hit_test(const round_state_t *st, int x, int y)
{
    if (!st) return ROUND_ACT_NONE;

    if (st->page == ROUND_PAGE_TOUCH) {
        if (y >= 178 && y <= 220) {
            if (x >= 38 && x < 96)  return ROUND_ACT_TOUCH_COLOR;
            if (x >= 96 && x < 144) return ROUND_ACT_TOUCH_CLEAR;
            if (x >= 144 && x <= 204) return ROUND_ACT_NEXT_PAGE;
        }
        return ROUND_ACT_NONE;
    }

    if (st->page == ROUND_PAGE_CLOCK) {
        if (y >= 190 && x >= 76 && x <= 164) return ROUND_ACT_CYCLE_BRIGHTNESS;
        if (x < 72) return ROUND_ACT_PREV_PAGE;
        return ROUND_ACT_NEXT_PAGE;
    }

    if (st->page == ROUND_PAGE_DIAG) {
        if (y >= 180 && y <= 220 && x >= 52 && x <= 188) return ROUND_ACT_BOOTLOADER_TAP;
        if (y >= 62 && y <= 98 && x >= 24 && x <= 216) return ROUND_ACT_CYCLE_BRIGHTNESS;
        if (x < 72) return ROUND_ACT_PREV_PAGE;
        return ROUND_ACT_NEXT_PAGE;
    }

    /* IMU page: tap left edge for prev, elsewhere for next */
    if (x < 72) return ROUND_ACT_PREV_PAGE;
    return ROUND_ACT_NEXT_PAGE;
}
