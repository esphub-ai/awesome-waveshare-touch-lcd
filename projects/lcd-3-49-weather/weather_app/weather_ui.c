// SPDX-License-Identifier: MIT
#include "weather_ui.h"
#include "weather_fonts.h"
#include "weather_parse.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    uint8_t r, g, b;
} rgb_t;

typedef struct {
    rgb_t bg_top;
    rgb_t bg_bot;
    rgb_t glow;
    rgb_t card;
    rgb_t border;
    rgb_t accent;
    rgb_t accent2;
    rgb_t text_pri;
    rgb_t text_sec;
} palette_t;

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

static inline rgb_t rgb_lerp(rgb_t a, rgb_t b, int num, int den)
{
    if (den <= 0) return a;
    if (num <= 0) return a;
    if (num >= den) return b;
    rgb_t out;
    out.r = (uint8_t)(a.r + ((int)(b.r - a.r) * num) / den);
    out.g = (uint8_t)(a.g + ((int)(b.g - a.g) * num) / den);
    out.b = (uint8_t)(a.b + ((int)(b.b - a.b) * num) / den);
    return out;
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

static inline void put_px(uint16_t *fb, int w, int h, int x, int y, rgb_t c, uint8_t a)
{
    if (x < 0 || x >= w || y < 0 || y >= h || a == 0) return;
    int idx = y * w + x;
    fb[idx] = blend_565(fb[idx], c, a);
}

static inline uint8_t clamp_u8(int v)
{
    if (v < 0) return 0;
    if (v > 255) return 255;
    return (uint8_t)v;
}

static void fill_bg_gradient(uint16_t *fb, int w, int h, rgb_t top, rgb_t bot,
                             int glow_cx, int glow_cy, int glow_r, rgb_t glow_c)
{
    /* 4x4 Bayer dither matrix eliminates RGB565 gradient banding */
    static const int8_t bayer4[4][4] = {
        {-7,  1, -5,  3},
        { 5, -3,  7, -1},
        {-4,  4, -6,  2},
        { 8,  0,  6, -2},
    };
    float inv_r2 = (glow_r > 0) ? (1.0f / (float)(glow_r * glow_r)) : 0.0f;
    for (int y = 0; y < h; y++) {
        rgb_t base = rgb_lerp(top, bot, y, h > 1 ? h - 1 : 1);
        int dy = y - glow_cy;
        for (int x = 0; x < w; x++) {
            rgb_t col = base;
            if (glow_r > 0) {
                int dx = x - glow_cx;
                float d2 = (float)(dx * dx + dy * dy) * inv_r2;
                if (d2 < 1.0f) {
                    float f = (1.0f - d2);
                    f = f * f * 0.30f;
                    col.r = (uint8_t)(col.r + (int)((glow_c.r - col.r) * f));
                    col.g = (uint8_t)(col.g + (int)((glow_c.g - col.g) * f));
                    col.b = (uint8_t)(col.b + (int)((glow_c.b - col.b) * f));
                }
            }
            int d = bayer4[y & 3][x & 3];
            rgb_t dcol = {
                .r = clamp_u8((int)col.r + (d >> 1)),
                .g = clamp_u8((int)col.g + (d >> 2)),
                .b = clamp_u8((int)col.b + (d >> 1)),
            };
            fb[y * w + x] = rgb_to_565(dcol);
        }
    }
}

static void fill_rrect(uint16_t *fb, int w, int h, int x0, int y0, int rw, int rh,
                       int radius, rgb_t fill, uint8_t fill_a, rgb_t border, uint8_t border_a)
{
    if (rw <= 0 || rh <= 0) return;
    if (radius * 2 > rw) radius = rw / 2;
    if (radius * 2 > rh) radius = rh / 2;

    float r = (float)radius;
    float cx0 = (float)x0 + r - 0.5f;
    float cy0 = (float)y0 + r - 0.5f;
    float cx1 = (float)(x0 + rw) - r - 0.5f;
    float cy1 = (float)(y0 + rh) - r - 0.5f;

    int min_x = x0 < 0 ? 0 : x0;
    int min_y = y0 < 0 ? 0 : y0;
    int max_x = (x0 + rw) > w ? w : (x0 + rw);
    int max_y = (y0 + rh) > h ? h : (y0 + rh);

    for (int y = min_y; y < max_y; y++) {
        for (int x = min_x; x < max_x; x++) {
            float fx = (float)x;
            float fy = (float)y;
            float dx = 0.0f, dy = 0.0f;
            if (fx < cx0) dx = cx0 - fx;
            else if (fx > cx1) dx = fx - cx1;
            if (fy < cy0) dy = cy0 - fy;
            else if (fy > cy1) dy = fy - cy1;

            float dist;
            if (dx > 0.0f && dy > 0.0f) {
                dist = sqrtf(dx * dx + dy * dy) - r;
            } else {
                float d_left = (float)x0 - fx;
                float d_right = fx - (float)(x0 + rw - 1);
                float d_top = (float)y0 - fy;
                float d_bot = fy - (float)(y0 + rh - 1);
                float mx = d_left > d_right ? d_left : d_right;
                float my = d_top > d_bot ? d_top : d_bot;
                dist = mx > my ? mx : my;
            }

            if (dist <= 0.5f) {
                float cov = 0.5f - dist;
                if (cov > 1.0f) cov = 1.0f;
                if (cov < 0.0f) cov = 0.0f;
                uint8_t a = (uint8_t)(fill_a * cov + 0.5f);
                put_px(fb, w, h, x, y, fill, a);

                if (border_a > 0 && dist > -1.35f) {
                    float bcov = 1.0f - fabsf(dist + 0.35f);
                    if (bcov > 0.0f) {
                        if (bcov > 1.0f) bcov = 1.0f;
                        uint8_t ba = (uint8_t)(border_a * bcov + 0.5f);
                        put_px(fb, w, h, x, y, border, ba);
                    }
                }
            }
        }
    }
}

static void draw_circle_aa(uint16_t *fb, int w, int h, float cx, float cy, float rad,
                           rgb_t col, uint8_t alpha)
{
    int min_x = (int)floorf(cx - rad - 1.5f);
    int max_x = (int)ceilf(cx + rad + 1.5f);
    int min_y = (int)floorf(cy - rad - 1.5f);
    int max_y = (int)ceilf(cy + rad + 1.5f);
    if (min_x < 0) min_x = 0;
    if (min_y < 0) min_y = 0;
    if (max_x >= w) max_x = w - 1;
    if (max_y >= h) max_y = h - 1;

    for (int y = min_y; y <= max_y; y++) {
        float dy = (float)y - cy;
        for (int x = min_x; x <= max_x; x++) {
            float dx = (float)x - cx;
            float d = sqrtf(dx * dx + dy * dy) - rad;
            if (d < 0.7f) {
                float cov = 0.7f - d;
                if (cov > 1.0f) cov = 1.0f;
                put_px(fb, w, h, x, y, col, (uint8_t)(alpha * cov + 0.5f));
            }
        }
    }
}

static void draw_capsule_aa(uint16_t *fb, int w, int h, float x0, float y0, float x1, float y1,
                            float rad, rgb_t col, uint8_t alpha)
{
    float min_fx = (x0 < x1 ? x0 : x1) - rad - 1.5f;
    float max_fx = (x0 > x1 ? x0 : x1) + rad + 1.5f;
    float min_fy = (y0 < y1 ? y0 : y1) - rad - 1.5f;
    float max_fy = (y0 > y1 ? y0 : y1) + rad + 1.5f;

    int min_x = (int)floorf(min_fx);
    int max_x = (int)ceilf(max_fx);
    int min_y = (int)floorf(min_fy);
    int max_y = (int)ceilf(max_fy);
    if (min_x < 0) min_x = 0;
    if (min_y < 0) min_y = 0;
    if (max_x >= w) max_x = w - 1;
    if (max_y >= h) max_y = h - 1;

    float vx = x1 - x0;
    float vy = y1 - y0;
    float len2 = vx * vx + vy * vy;

    for (int y = min_y; y <= max_y; y++) {
        for (int x = min_x; x <= max_x; x++) {
            float wx = (float)x - x0;
            float wy = (float)y - y0;
            float t = (len2 > 1e-4f) ? ((wx * vx + wy * vy) / len2) : 0.0f;
            if (t < 0.0f) t = 0.0f;
            if (t > 1.0f) t = 1.0f;
            float px = x0 + t * vx;
            float py = y0 + t * vy;
            float d = sqrtf(((float)x - px) * ((float)x - px) + ((float)y - py) * ((float)y - py)) - rad;
            if (d < 0.7f) {
                float cov = 0.7f - d;
                if (cov > 1.0f) cov = 1.0f;
                put_px(fb, w, h, x, y, col, (uint8_t)(alpha * cov + 0.5f));
            }
        }
    }
}

static void draw_hline(uint16_t *fb, int w, int h, int x0, int x1, int y, rgb_t col, uint8_t a)
{
    if (y < 0 || y >= h) return;
    if (x0 < 0) x0 = 0;
    if (x1 >= w) x1 = w - 1;
    for (int x = x0; x <= x1; x++) {
        put_px(fb, w, h, x, y, col, a);
    }
}

/* ---- Antialiased 4-bit font rendering ---- */

static const weather_glyph_t *find_glyph(const weather_font_t *font, uint8_t code)
{
    int lo = 0;
    int hi = (int)font->glyph_count - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        uint8_t c = font->glyphs[mid].code;
        if (c == code) return &font->glyphs[mid];
        if (c < code) lo = mid + 1;
        else hi = mid - 1;
    }
    return NULL;
}

/* Decode next ASCII or UTF-8 degree sign (0xC2 0xB0 -> 0x7F). */
static uint8_t next_code(const char **p)
{
    const unsigned char *s = (const unsigned char *)(*p);
    if (!s || *s == 0) return 0;
    if (s[0] == 0xC2 && s[1] == 0xB0) {
        *p += 2;
        return 0x7F;
    }
    if ((s[0] & 0xE0) == 0xC0 && s[1]) {
        *p += 2;
        return '?';
    }
    if ((s[0] & 0xF0) == 0xE0 && s[1] && s[2]) {
        *p += 3;
        return '?';
    }
    if ((s[0] & 0xF8) == 0xF0 && s[1] && s[2] && s[3]) {
        *p += 4;
        return '?';
    }
    *p += 1;
    return s[0];
}

static int measure_text(const weather_font_t *font, const char *str)
{
    int total = 0;
    const char *p = str;
    uint8_t c;
    while ((c = next_code(&p)) != 0) {
        const weather_glyph_t *g = find_glyph(font, c);
        if (!g) g = find_glyph(font, ' ');
        if (g) total += g->advance;
    }
    return total;
}

static void draw_text(uint16_t *fb, int w, int h, const weather_font_t *font,
                      int x, int y, const char *str, rgb_t col, uint8_t alpha)
{
    int baseline = y + font->ascent;
    int pen_x = x;
    const char *p = str;
    uint8_t c;
    while ((c = next_code(&p)) != 0) {
        const weather_glyph_t *g = find_glyph(font, c);
        if (!g) g = find_glyph(font, ' ');
        if (!g) continue;

        int gx = pen_x + g->x_off;
        int gy = baseline - g->y_off;
        int gw = g->width;
        int gh = g->height;
        const uint8_t *bm = font->bitmap + g->offset;

        for (int row = 0; row < gh; row++) {
            int dy = gy + row;
            if (dy < 0 || dy >= h) continue;
            for (int col_i = 0; col_i < gw; col_i++) {
                int dx = gx + col_i;
                if (dx < 0 || dx >= w) continue;
                int pidx = row * gw + col_i;
                uint8_t byte = bm[pidx >> 1];
                uint8_t nib = (pidx & 1) ? (byte & 0x0F) : (byte >> 4);
                if (nib == 0) continue;
                uint8_t a = (uint8_t)((nib * 17 * alpha + 127) / 255);
                put_px(fb, w, h, dx, dy, col, a);
            }
        }
        pen_x += g->advance;
    }
}

static void draw_text_centered(uint16_t *fb, int w, int h, const weather_font_t *font,
                               int cx, int y, const char *str, rgb_t col, uint8_t alpha)
{
    int tw = measure_text(font, str);
    draw_text(fb, w, h, font, cx - tw / 2, y, str, col, alpha);
}

static void draw_text_right(uint16_t *fb, int w, int h, const weather_font_t *font,
                            int right_x, int y, const char *str, rgb_t col, uint8_t alpha)
{
    int tw = measure_text(font, str);
    draw_text(fb, w, h, font, right_x - tw, y, str, col, alpha);
}

static void draw_text_clipped(uint16_t *fb, int w, int h, const weather_font_t *font,
                              int x, int y, int max_w, const char *str, rgb_t col, uint8_t alpha)
{
    if (measure_text(font, str) <= max_w) {
        draw_text(fb, w, h, font, x, y, str, col, alpha);
        return;
    }
    char buf[64];
    size_t len = strlen(str);
    if (len >= sizeof(buf)) len = sizeof(buf) - 1;
    memcpy(buf, str, len);
    buf[len] = '\0';
    while (len > 1) {
        len--;
        buf[len] = '\0';
        char tmp[68];
        snprintf(tmp, sizeof(tmp), "%s...", buf);
        if (measure_text(font, tmp) <= max_w) {
            draw_text(fb, w, h, font, x, y, tmp, col, alpha);
            return;
        }
    }
}

/* ---- Weather Palettes ---- */

static palette_t pick_palette(int wmo_code, bool is_day)
{
    weather_category_t cat = weather_wmo_category(wmo_code);
    palette_t p;
    p.text_pri = (rgb_t){248, 250, 252};
    p.text_sec = (rgb_t){164, 184, 208};

    if (!is_day) {
        p.bg_top  = (rgb_t){10, 18, 42};
        p.bg_bot  = (rgb_t){20, 32, 66};
        p.glow    = (rgb_t){96, 130, 214};
        p.card    = (rgb_t){28, 42, 78};
        p.border  = (rgb_t){94, 128, 192};
        p.accent  = (rgb_t){125, 211, 252};
        p.accent2 = (rgb_t){251, 191, 36};
        return p;
    }

    switch (cat) {
    case WEATHER_CAT_CLEAR:
        p.bg_top  = (rgb_t){16, 62, 132};
        p.bg_bot  = (rgb_t){28, 108, 178};
        p.glow    = (rgb_t){255, 206, 86};
        p.card    = (rgb_t){14, 42, 86};
        p.border  = (rgb_t){126, 194, 255};
        p.accent  = (rgb_t){253, 212, 72};
        p.accent2 = (rgb_t){125, 226, 255};
        break;
    case WEATHER_CAT_PARTLY_CLOUDY:
        p.bg_top  = (rgb_t){22, 54, 106};
        p.bg_bot  = (rgb_t){44, 86, 136};
        p.glow    = (rgb_t){252, 200, 96};
        p.card    = (rgb_t){18, 38, 72};
        p.border  = (rgb_t){130, 178, 224};
        p.accent  = (rgb_t){253, 204, 78};
        p.accent2 = (rgb_t){116, 218, 255};
        break;
    case WEATHER_CAT_CLOUDY:
    case WEATHER_CAT_FOG:
        p.bg_top  = (rgb_t){36, 48, 68};
        p.bg_bot  = (rgb_t){60, 74, 96};
        p.glow    = (rgb_t){154, 178, 206};
        p.card    = (rgb_t){24, 34, 48};
        p.border  = (rgb_t){138, 158, 184};
        p.accent  = (rgb_t){148, 214, 246};
        p.accent2 = (rgb_t){251, 191, 36};
        break;
    case WEATHER_CAT_DRIZZLE:
    case WEATHER_CAT_RAIN:
        p.bg_top  = (rgb_t){14, 38, 66};
        p.bg_bot  = (rgb_t){24, 66, 98};
        p.glow    = (rgb_t){56, 189, 248};
        p.card    = (rgb_t){12, 28, 52};
        p.border  = (rgb_t){92, 176, 226};
        p.accent  = (rgb_t){56, 189, 248};
        p.accent2 = (rgb_t){253, 224, 71};
        break;
    case WEATHER_CAT_SNOW:
        p.bg_top  = (rgb_t){34, 58, 92};
        p.bg_bot  = (rgb_t){66, 98, 136};
        p.glow    = (rgb_t){216, 240, 255};
        p.card    = (rgb_t){22, 40, 66};
        p.border  = (rgb_t){180, 220, 248};
        p.accent  = (rgb_t){186, 230, 253};
        p.accent2 = (rgb_t){253, 224, 71};
        break;
    case WEATHER_CAT_STORM:
    default:
        p.bg_top  = (rgb_t){24, 22, 52};
        p.bg_bot  = (rgb_t){44, 36, 78};
        p.glow    = (rgb_t){250, 204, 21};
        p.card    = (rgb_t){18, 16, 40};
        p.border  = (rgb_t){138, 124, 204};
        p.accent  = (rgb_t){250, 204, 21};
        p.accent2 = (rgb_t){96, 186, 255};
        break;
    }
    return p;
}

/* ---- Custom Geometric Antialiased Weather Icons ---- */

static void draw_sun(uint16_t *fb, int w, int h, float cx, float cy, float r)
{
    rgb_t glow = {255, 196, 54};
    rgb_t core = {255, 224, 96};
    rgb_t ray  = {255, 206, 68};

    draw_circle_aa(fb, w, h, cx, cy, r * 0.72f, glow, 72);
    for (int i = 0; i < 8; i++) {
        float ang = (float)i * 0.78539816f;
        float ca = cosf(ang), sa = sinf(ang);
        float r0 = r * 0.64f;
        float r1 = r * 0.94f;
        draw_capsule_aa(fb, w, h, cx + ca * r0, cy + sa * r0,
                        cx + ca * r1, cy + sa * r1,
                        r * 0.09f > 0.8f ? r * 0.09f : 0.8f, ray, 235);
    }
    draw_circle_aa(fb, w, h, cx, cy, r * 0.46f, core, 255);
}

static void draw_moon(uint16_t *fb, int w, int h, float cx, float cy, float r, rgb_t bg_cut)
{
    rgb_t moon = {236, 242, 255};
    rgb_t star = {253, 224, 110};
    /* Draw crescent by evaluating circle difference directly so it composites cleanly */
    float mr = r * 0.56f;
    float cut_x = cx + mr * 0.44f;
    float cut_y = cy - mr * 0.30f;
    float cut_r = mr * 0.84f;
    (void)bg_cut;

    int min_x = (int)floorf(cx - mr - 1.5f);
    int max_x = (int)ceilf(cx + mr + 1.5f);
    int min_y = (int)floorf(cy - mr - 1.5f);
    int max_y = (int)ceilf(cy + mr + 1.5f);
    for (int y = min_y; y <= max_y; y++) {
        for (int x = min_x; x <= max_x; x++) {
            float d1 = sqrtf(((float)x - cx) * ((float)x - cx) + ((float)y - cy) * ((float)y - cy)) - mr;
            float d2 = sqrtf(((float)x - cut_x) * ((float)x - cut_x) + ((float)y - cut_y) * ((float)y - cut_y)) - cut_r;
            float cov1 = 0.6f - d1;
            float cov2 = d2 + 0.6f;
            float cov = cov1 < cov2 ? cov1 : cov2;
            if (cov > 0.0f) {
                if (cov > 1.0f) cov = 1.0f;
                put_px(fb, w, h, x, y, moon, (uint8_t)(cov * 255.0f));
            }
        }
    }
    /* Two tiny twinkling stars */
    draw_circle_aa(fb, w, h, cx + r * 0.58f, cy - r * 0.48f, r * 0.09f > 0.9f ? r * 0.09f : 0.9f, star, 240);
    draw_circle_aa(fb, w, h, cx + r * 0.72f, cy + r * 0.14f, r * 0.06f > 0.7f ? r * 0.06f : 0.7f, star, 195);
}

static void draw_cloud(uint16_t *fb, int w, int h, float cx, float cy, float r, rgb_t main_c, rgb_t shade_c)
{
    /* Soft lower shadow puff */
    draw_circle_aa(fb, w, h, cx - r * 0.34f, cy + r * 0.16f, r * 0.34f, shade_c, 255);
    draw_circle_aa(fb, w, h, cx + r * 0.36f, cy + r * 0.18f, r * 0.32f, shade_c, 255);
    fill_rrect(fb, w, h,
               (int)floorf(cx - r * 0.38f), (int)floorf(cy + r * 0.05f),
               (int)ceilf(r * 0.76f), (int)ceilf(r * 0.46f),
               (int)(r * 0.2f), shade_c, 255, shade_c, 0);

    /* Bright top puffs */
    draw_circle_aa(fb, w, h, cx - r * 0.36f, cy + r * 0.10f, r * 0.33f, main_c, 255);
    draw_circle_aa(fb, w, h, cx - r * 0.06f, cy - r * 0.16f, r * 0.44f, main_c, 255);
    draw_circle_aa(fb, w, h, cx + r * 0.34f, cy + r * 0.06f, r * 0.33f, main_c, 255);
    fill_rrect(fb, w, h,
               (int)floorf(cx - r * 0.36f), (int)floorf(cy + r * 0.02f),
               (int)ceilf(r * 0.72f), (int)ceilf(r * 0.40f),
               (int)(r * 0.18f), main_c, 255, main_c, 0);
}

static void draw_weather_icon(uint16_t *fb, int w, int h, float cx, float cy, float r,
                              int wmo_code, bool is_day)
{
    weather_category_t cat = weather_wmo_category(wmo_code);
    rgb_t cloud_hi   = {238, 245, 255};
    rgb_t cloud_lo   = {184, 204, 228};
    rgb_t storm_hi   = {156, 174, 200};
    rgb_t storm_lo   = {104, 122, 152};
    rgb_t drop_c     = {72, 206, 255};
    rgb_t snow_c     = {224, 244, 255};
    rgb_t bolt_c     = {253, 224, 56};
    rgb_t fog_c      = {206, 222, 240};

    switch (cat) {
    case WEATHER_CAT_CLEAR:
        if (is_day) draw_sun(fb, w, h, cx, cy, r);
        else draw_moon(fb, w, h, cx, cy, r, (rgb_t){12, 20, 46});
        break;
    case WEATHER_CAT_PARTLY_CLOUDY:
        if (is_day) draw_sun(fb, w, h, cx - r * 0.24f, cy - r * 0.24f, r * 0.64f);
        else draw_moon(fb, w, h, cx - r * 0.24f, cy - r * 0.24f, r * 0.66f, (rgb_t){12, 20, 46});
        draw_cloud(fb, w, h, cx + r * 0.12f, cy + r * 0.16f, r * 0.82f, cloud_hi, cloud_lo);
        break;
    case WEATHER_CAT_CLOUDY:
        draw_cloud(fb, w, h, cx - r * 0.14f, cy - r * 0.10f, r * 0.72f, cloud_lo, storm_lo);
        draw_cloud(fb, w, h, cx + r * 0.08f, cy + r * 0.12f, r * 0.86f, cloud_hi, cloud_lo);
        break;
    case WEATHER_CAT_FOG:
        draw_cloud(fb, w, h, cx, cy - r * 0.18f, r * 0.78f, cloud_hi, cloud_lo);
        draw_capsule_aa(fb, w, h, cx - r * 0.56f, cy + r * 0.38f, cx + r * 0.56f, cy + r * 0.38f,
                        r * 0.07f > 0.8f ? r * 0.07f : 0.8f, fog_c, 220);
        draw_capsule_aa(fb, w, h, cx - r * 0.40f, cy + r * 0.62f, cx + r * 0.44f, cy + r * 0.62f,
                        r * 0.07f > 0.8f ? r * 0.07f : 0.8f, fog_c, 180);
        break;
    case WEATHER_CAT_DRIZZLE:
    case WEATHER_CAT_RAIN: {
        draw_cloud(fb, w, h, cx, cy - r * 0.22f, r * 0.82f,
                   cat == WEATHER_CAT_RAIN ? storm_hi : cloud_hi,
                   cat == WEATHER_CAT_RAIN ? storm_lo : cloud_lo);
        int drops = (cat == WEATHER_CAT_RAIN) ? 3 : 2;
        float dr = r * 0.085f > 0.9f ? r * 0.085f : 0.9f;
        for (int i = 0; i < drops; i++) {
            float ox = (drops == 3) ? ((i - 1) * r * 0.34f) : ((i == 0 ? -0.22f : 0.22f) * r);
            float oy = (i == 1) ? r * 0.08f : 0.0f;
            draw_capsule_aa(fb, w, h,
                            cx + ox + r * 0.06f, cy + r * 0.32f + oy,
                            cx + ox - r * 0.08f, cy + r * 0.66f + oy,
                            dr, drop_c, 245);
        }
        break;
    }
    case WEATHER_CAT_SNOW:
        draw_cloud(fb, w, h, cx, cy - r * 0.22f, r * 0.82f, cloud_hi, cloud_lo);
        for (int i = -1; i <= 1; i++) {
            float sx = cx + i * r * 0.34f;
            float sy = cy + r * (i == 0 ? 0.58f : 0.44f);
            draw_circle_aa(fb, w, h, sx, sy, r * 0.11f > 1.1f ? r * 0.11f : 1.1f, snow_c, 245);
        }
        break;
    case WEATHER_CAT_STORM:
    default: {
        draw_cloud(fb, w, h, cx, cy - r * 0.24f, r * 0.84f, storm_hi, storm_lo);
        float bw = r * 0.095f > 1.0f ? r * 0.095f : 1.0f;
        draw_capsule_aa(fb, w, h, cx + r * 0.04f, cy + r * 0.20f, cx - r * 0.14f, cy + r * 0.50f, bw, bolt_c, 255);
        draw_capsule_aa(fb, w, h, cx - r * 0.14f, cy + r * 0.50f, cx + r * 0.10f, cy + r * 0.50f, bw, bolt_c, 255);
        draw_capsule_aa(fb, w, h, cx + r * 0.10f, cy + r * 0.50f, cx - r * 0.08f, cy + r * 0.82f, bw, bolt_c, 255);
        draw_capsule_aa(fb, w, h, cx - r * 0.42f, cy + r * 0.34f, cx - r * 0.52f, cy + r * 0.62f, bw * 0.8f, drop_c, 220);
        draw_capsule_aa(fb, w, h, cx + r * 0.44f, cy + r * 0.34f, cx + r * 0.34f, cy + r * 0.62f, bw * 0.8f, drop_c, 220);
        break;
    }
    }
}

static void draw_wifi_icon(uint16_t *fb, int w, int h, int x, int y, bool connected, int8_t rssi)
{
    int bars = 0;
    if (connected) {
        if (rssi >= -60) bars = 3;
        else if (rssi >= -75) bars = 2;
        else bars = 1;
    }
    rgb_t on_c = {74, 222, 128};
    rgb_t off_c = {110, 126, 150};

    for (int i = 0; i < 3; i++) {
        int bh = 4 + i * 3;
        int bx = x + i * 5;
        int by = y + (10 - bh);
        rgb_t col = (i < bars) ? on_c : off_c;
        fill_rrect(fb, w, h, bx, by, 3, bh, 1, col, 240, col, 0);
    }
}

static void draw_pin_icon(uint16_t *fb, int w, int h, float cx, float cy, rgb_t col)
{
    draw_circle_aa(fb, w, h, cx, cy - 1.5f, 4.0f, col, 250);
    draw_capsule_aa(fb, w, h, cx, cy + 0.5f, cx, cy + 5.2f, 1.4f, col, 250);
    draw_circle_aa(fb, w, h, cx, cy - 1.5f, 1.5f, (rgb_t){16, 30, 56}, 255);
}

static int conv_temp(float c, bool use_f)
{
    float v = use_f ? (c * 9.0f / 5.0f + 32.0f) : c;
    return (int)(v >= 0.0f ? (v + 0.5f) : (v - 0.5f));
}

static const char *rot_label(weather_rotation_t rot, bool auto_rot)
{
    if (auto_rot) {
        switch (rot) {
        case WEATHER_ROT_0:   return "AUTO 0\xC2\xB0";
        case WEATHER_ROT_90:  return "AUTO 90\xC2\xB0";
        case WEATHER_ROT_180: return "AUTO 180\xC2\xB0";
        case WEATHER_ROT_270: return "AUTO 270\xC2\xB0";
        }
    } else {
        switch (rot) {
        case WEATHER_ROT_0:   return "LOCK 0\xC2\xB0";
        case WEATHER_ROT_90:  return "LOCK 90\xC2\xB0";
        case WEATHER_ROT_180: return "LOCK 180\xC2\xB0";
        case WEATHER_ROT_270: return "LOCK 270\xC2\xB0";
        }
    }
    return "AUTO";
}

static void format_date(const weather_state_t *st, char *wday_out, size_t wsz,
                        char *md_out, size_t msz)
{
    static const char *wdays[7] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
    static const char *months[12] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN",
                                     "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
    if (!st->has_time || st->local_month < 1 || st->local_month > 12 || st->local_wday > 6) {
        snprintf(wday_out, wsz, "---");
        snprintf(md_out, msz, "-- --");
        return;
    }
    snprintf(wday_out, wsz, "%s", wdays[st->local_wday]);
    snprintf(md_out, msz, "%s %02d", months[st->local_month - 1], st->local_day);
}

/* ---- Connecting / Status Overlay ---- */

static void render_status_screen(uint16_t *fb, int w, int h, const weather_state_t *st)
{
    palette_t pal = pick_palette(2, true);
    fill_bg_gradient(fb, w, h, pal.bg_top, pal.bg_bot, w / 2, h / 3, w / 2, pal.glow);

    int cw = w > 300 ? 440 : 156;
    int ch = w > 300 ? 116 : 210;
    int cx = (w - cw) / 2;
    int cy = (h - ch) / 2;
    fill_rrect(fb, w, h, cx, cy, cw, ch, 14, pal.card, 195, pal.border, 90);

    if (w > 300) {
        draw_weather_icon(fb, w, h, (float)(cx + 56), (float)(cy + ch / 2), 28.0f, 2, true);
        draw_text(fb, w, h, &font_noto_18b, cx + 106, cy + 24, "EspHub Weather", pal.text_pri, 255);
        const char *msg = st->status_msg[0] ? st->status_msg : "Connecting to Wi-Fi...";
        draw_text_clipped(fb, w, h, &font_noto_14b, cx + 106, cy + 54, cw - 122, msg, pal.accent, 255);
        char sub[64];
        snprintf(sub, sizeof(sub), "Auto IP Geolocation  |  %s", rot_label(st->rotation, st->auto_rotate));
        draw_text(fb, w, h, &font_noto_12, cx + 106, cy + 82, sub, pal.text_sec, 230);
    } else {
        draw_weather_icon(fb, w, h, (float)(w / 2), (float)(cy + 52), 28.0f, 2, true);
        draw_text_centered(fb, w, h, &font_noto_18b, w / 2, cy + 94, "Weather", pal.text_pri, 255);
        const char *msg = st->status_msg[0] ? st->status_msg : "Connecting Wi-Fi...";
        draw_text_centered(fb, w, h, &font_noto_12, w / 2, cy + 128, msg, pal.accent, 255);
        draw_text_centered(fb, w, h, &font_noto_12, w / 2, cy + 156, "Auto IP Geolocation", pal.text_sec, 220);
        draw_text_centered(fb, w, h, &font_noto_12, w / 2, cy + 178, rot_label(st->rotation, st->auto_rotate), pal.text_sec, 200);
    }

    /* Animated 3-dot progress indicator */
    int dot_y = cy + ch - 12;
    for (int i = 0; i < 3; i++) {
        uint8_t a = ((st->anim_frame % 3) == i) ? 255 : 85;
        draw_circle_aa(fb, w, h, (float)(w / 2 + (i - 1) * 12), (float)dot_y, 2.5f, pal.accent, a);
    }
}

/* ---- Landscape Dashboard (640 x 172) ---- */

static void render_landscape(uint16_t *fb, const weather_state_t *st)
{
    const int W = WEATHER_PANEL_H; /* 640 */
    const int H = WEATHER_PANEL_W; /* 172 */
    palette_t pal = pick_palette(st->wmo_code, st->is_day);

    fill_bg_gradient(fb, W, H, pal.bg_top, pal.bg_bot, 76, 54, 150, pal.glow);

    /* === Zone 1: Hero Current Weather Card (x=10..226, y=10..162) === */
    fill_rrect(fb, W, H, 10, 10, 216, 152, 14, pal.card, 168, pal.border, 78);

    /* Weather icon */
    draw_weather_icon(fb, W, H, 58.0f, 60.0f, 30.0f, st->wmo_code, st->is_day);

    /* Giant temperature (auto-shift left for 3-digit °F or negative values) */
    char tbuf[16];
    snprintf(tbuf, sizeof(tbuf), "%d\xC2\xB0", conv_temp(st->temp_c, st->use_fahrenheit));
    int tw = measure_text(&font_noto_52b, tbuf);
    int tx = (tw > 94) ? (190 - tw) : 94;
    if (tx < 82) tx = 82;
    draw_text(fb, W, H, &font_noto_52b, tx, 24, tbuf, pal.text_pri, 255);

    /* Clickable °C / °F pill */
    fill_rrect(fb, W, H, 194, 18, 24, 20, 6, pal.border, 55, pal.border, 110);
    draw_text_centered(fb, W, H, &font_noto_12, 206, 22, st->use_fahrenheit ? "\xC2\xB0""F" : "\xC2\xB0""C", pal.text_pri, 245);

    /* Condition label */
    draw_text_clipped(fb, W, H, &font_noto_18b, 22, 102, 192, weather_wmo_label(st->wmo_code), pal.text_pri, 255);

    /* Feels-like & High/Low */
    char hlbuf[48];
    snprintf(hlbuf, sizeof(hlbuf), "Feels %d\xC2\xB0   H:%d\xC2\xB0  L:%d\xC2\xB0",
             conv_temp(st->feels_like_c, st->use_fahrenheit),
             conv_temp(st->today_high_c, st->use_fahrenheit),
             conv_temp(st->today_low_c, st->use_fahrenheit));
    draw_text(fb, W, H, &font_noto_12, 22, 134, hlbuf, pal.text_sec, 245);

    /* === Zone 2: Location, Live Clock & Metrics (x=236..430, y=10..162) === */
    fill_rrect(fb, W, H, 236, 10, 194, 152, 14, pal.card, 158, pal.border, 70);

    /* City + Country + Wi-Fi icon */
    draw_pin_icon(fb, W, H, 250.0f, 27.0f, pal.accent);
    char loc[56];
    if (st->country[0]) {
        snprintf(loc, sizeof(loc), "%s, %s", st->city[0] ? st->city : "Locating", st->country);
    } else {
        snprintf(loc, sizeof(loc), "%s", st->city[0] ? st->city : "Locating");
    }
    draw_text_clipped(fb, W, H, &font_noto_14b, 260, 20, 140, loc, pal.text_pri, 255);
    draw_wifi_icon(fb, W, H, 405, 22, st->wifi_connected, st->wifi_rssi);

    draw_hline(fb, W, H, 246, 420, 42, pal.border, 55);

    /* Live local clock + weekday/date */
    char clk[12];
    if (st->has_time) {
        snprintf(clk, sizeof(clk), "%02u:%02u", st->local_hour, st->local_min);
    } else {
        snprintf(clk, sizeof(clk), "--:--");
    }
    draw_text(fb, W, H, &font_noto_28b, 248, 52, clk, pal.text_pri, 255);

    char wd[8], md[16];
    format_date(st, wd, sizeof(wd), md, sizeof(md));
    draw_text(fb, W, H, &font_noto_14b, 352, 52, wd, pal.accent, 250);
    draw_text(fb, W, H, &font_noto_12, 352, 72, md, pal.text_sec, 235);

    /* 3 metric pills */
    const int pill_y = 102;
    const int pill_h = 50;
    const int pill_w = 56;
    const int pill_x[3] = {246, 305, 364};
    char m_lbl[3][8];
    char m_val[3][16];

    snprintf(m_lbl[0], sizeof(m_lbl[0]), "HUM");
    snprintf(m_val[0], sizeof(m_val[0]), "%d%%", st->humidity);
    snprintf(m_lbl[1], sizeof(m_lbl[1]), "WIND");
    snprintf(m_val[1], sizeof(m_val[1]), "%dkm", (int)(st->wind_kmh + 0.5f));
    if (st->is_day && st->uv_index > 0.1f) {
        snprintf(m_lbl[2], sizeof(m_lbl[2]), "UV");
        snprintf(m_val[2], sizeof(m_val[2]), "%.1f", st->uv_index);
    } else {
        snprintf(m_lbl[2], sizeof(m_lbl[2]), "hPa");
        snprintf(m_val[2], sizeof(m_val[2]), "%d", st->pressure_hpa);
    }

    for (int i = 0; i < 3; i++) {
        fill_rrect(fb, W, H, pill_x[i], pill_y, pill_w, pill_h, 8, pal.border, 30, pal.border, 65);
        draw_text_centered(fb, W, H, &font_noto_12, pill_x[i] + pill_w / 2, pill_y + 7, m_lbl[i], pal.text_sec, 225);
        draw_text_centered(fb, W, H, &font_noto_14b, pill_x[i] + pill_w / 2, pill_y + 26, m_val[i], pal.text_pri, 255);
    }

    /* === Zone 3: Forecast Panel (x=440..630, y=10..162) === */
    fill_rrect(fb, W, H, 440, 10, 190, 152, 14, pal.card, 168, pal.border, 78);

    /* Header: View title + clickable Rotation pill */
    draw_text(fb, W, H, &font_noto_12, 452, 22,
              st->view_mode == WEATHER_VIEW_HOURLY ? "HOURLY" : "3-DAY",
              pal.text_sec, 240);

    fill_rrect(fb, W, H, 540, 17, 80, 20, 6, pal.border, 48, pal.border, 105);
    draw_text_centered(fb, W, H, &font_noto_12, 580, 21, rot_label(st->rotation, st->auto_rotate), pal.accent2, 250);

    draw_hline(fb, W, H, 450, 620, 42, pal.border, 55);

    if (st->view_mode == WEATHER_VIEW_DAILY) {
        /* 3 upcoming days (index 1..3 if 4 days available, else 0..2) */
        int start = (st->daily_count >= 4) ? 1 : 0;
        int count = st->daily_count - start;
        if (count > 3) count = 3;

        /* Find global min/max across shown days for temperature bar scaling */
        float gmin = 999.0f, gmax = -999.0f;
        for (int i = 0; i < count; i++) {
            const weather_daily_t *d = &st->daily[start + i];
            if (d->temp_min_c < gmin) gmin = d->temp_min_c;
            if (d->temp_max_c > gmax) gmax = d->temp_max_c;
        }
        float span = gmax - gmin;
        if (span < 2.0f) span = 2.0f;

        for (int i = 0; i < count; i++) {
            const weather_daily_t *d = &st->daily[start + i];
            int ry = 50 + i * 36;
            draw_text(fb, W, H, &font_noto_14b, 452, ry + 8, d->weekday, pal.text_pri, 250);
            draw_weather_icon(fb, W, H, 505.0f, (float)(ry + 16), 11.0f, d->wmo_code, true);

            /* Mini temperature range pill bar */
            float bx0 = 526.0f, bx1 = 558.0f, by = (float)(ry + 16);
            draw_capsule_aa(fb, W, H, bx0, by, bx1, by, 2.5f, pal.border, 65);
            float f0 = (d->temp_min_c - gmin) / span;
            float f1 = (d->temp_max_c - gmin) / span;
            float px0 = bx0 + f0 * (bx1 - bx0);
            float px1 = bx0 + f1 * (bx1 - bx0);
            if (px1 - px0 < 5.0f) px1 = px0 + 5.0f;
            if (px1 > bx1) px1 = bx1;
            draw_capsule_aa(fb, W, H, px0, by, px1, by, 2.5f, pal.accent, 240);

            char tb[18];
            snprintf(tb, sizeof(tb), "%d/%d\xC2\xB0",
                     conv_temp(d->temp_min_c, st->use_fahrenheit),
                     conv_temp(d->temp_max_c, st->use_fahrenheit));
            draw_text_right(fb, W, H, &font_noto_14b, 620, ry + 8, tb, pal.text_pri, 245);
        }
    } else {
        /* Hourly mode: 4 columns */
        int count = st->hourly_count;
        if (count > 4) count = 4;
        for (int i = 0; i < count; i++) {
            const weather_hourly_t *hr = &st->hourly[i];
            int col_x = 448 + i * 44;
            int col_cx = col_x + 21;
            fill_rrect(fb, W, H, col_x, 50, 41, 102, 8, pal.border, 24, pal.border, 55);

            char hb[8];
            snprintf(hb, sizeof(hb), "%02uh", hr->hour);
            draw_text_centered(fb, W, H, &font_noto_12, col_cx, 56, hb, pal.text_sec, 240);

            bool hday = (hr->hour >= 6 && hr->hour < 19);
            draw_weather_icon(fb, W, H, (float)col_cx, 88.0f, 11.0f, hr->wmo_code, hday);

            char tb[10];
            snprintf(tb, sizeof(tb), "%d\xC2\xB0", conv_temp(hr->temp_c, st->use_fahrenheit));
            draw_text_centered(fb, W, H, &font_noto_14b, col_cx, 110, tb, pal.text_pri, 255);

            char pb[8];
            snprintf(pb, sizeof(pb), "%u%%", hr->precip_prob);
            draw_text_centered(fb, W, H, &font_noto_12, col_cx, 132, pb, (rgb_t){96, 212, 255}, 240);
        }
    }
}

/* ---- Portrait Dashboard (172 x 640) ---- */

static void render_portrait(uint16_t *fb, const weather_state_t *st)
{
    const int W = WEATHER_PANEL_W; /* 172 */
    const int H = WEATHER_PANEL_H; /* 640 */
    palette_t pal = pick_palette(st->wmo_code, st->is_day);

    fill_bg_gradient(fb, W, H, pal.bg_top, pal.bg_bot, W / 2, 196, 150, pal.glow);

    /* Top Status Bar (y=8..34) */
    draw_wifi_icon(fb, W, H, 12, 15, st->wifi_connected, st->wifi_rssi);

    /* Rotation pill */
    fill_rrect(fb, W, H, 40, 10, 86, 22, 6, pal.card, 175, pal.border, 95);
    draw_text_centered(fb, W, H, &font_noto_12, 83, 15, rot_label(st->rotation, st->auto_rotate), pal.accent2, 250);

    /* Unit pill */
    fill_rrect(fb, W, H, 132, 10, 32, 22, 6, pal.card, 175, pal.border, 95);
    draw_text_centered(fb, W, H, &font_noto_12, 148, 15, st->use_fahrenheit ? "\xC2\xB0""F" : "\xC2\xB0""C", pal.text_pri, 250);

    /* Location & Clock Card (y=40..136) */
    fill_rrect(fb, W, H, 8, 40, 156, 96, 12, pal.card, 160, pal.border, 70);

    draw_pin_icon(fb, W, H, 22.0f, 56.0f, pal.accent);
    char loc[56];
    if (st->country[0]) {
        snprintf(loc, sizeof(loc), "%s, %s", st->city[0] ? st->city : "Locating", st->country);
    } else {
        snprintf(loc, sizeof(loc), "%s", st->city[0] ? st->city : "Locating");
    }
    draw_text_clipped(fb, W, H, &font_noto_14b, 32, 49, 126, loc, pal.text_pri, 255);

    char clk[12];
    if (st->has_time) snprintf(clk, sizeof(clk), "%02u:%02u", st->local_hour, st->local_min);
    else snprintf(clk, sizeof(clk), "--:--");
    draw_text_centered(fb, W, H, &font_noto_28b, W / 2, 74, clk, pal.text_pri, 255);

    char wd[8], md[16], full_date[28];
    format_date(st, wd, sizeof(wd), md, sizeof(md));
    snprintf(full_date, sizeof(full_date), "%s, %s", wd, md);
    draw_text_centered(fb, W, H, &font_noto_12, W / 2, 114, full_date, pal.text_sec, 240);

    /* Hero Weather Card (y=144..336) */
    fill_rrect(fb, W, H, 8, 144, 156, 192, 14, pal.card, 168, pal.border, 82);
    draw_weather_icon(fb, W, H, 86.0f, 192.0f, 32.0f, st->wmo_code, st->is_day);

    char tbuf[16];
    snprintf(tbuf, sizeof(tbuf), "%d\xC2\xB0", conv_temp(st->temp_c, st->use_fahrenheit));
    draw_text_centered(fb, W, H, &font_noto_52b, W / 2 + 4, 228, tbuf, pal.text_pri, 255);

    draw_text_centered(fb, W, H, &font_noto_14b, W / 2, 290, weather_wmo_label(st->wmo_code), pal.accent, 255);

    char hlbuf[40];
    snprintf(hlbuf, sizeof(hlbuf), "F:%d\xC2\xB0  H:%d\xC2\xB0 L:%d\xC2\xB0",
             conv_temp(st->feels_like_c, st->use_fahrenheit),
             conv_temp(st->today_high_c, st->use_fahrenheit),
             conv_temp(st->today_low_c, st->use_fahrenheit));
    draw_text_centered(fb, W, H, &font_noto_12, W / 2, 314, hlbuf, pal.text_sec, 245);

    /* 2x2 Metrics Grid (y=344..448) */
    const int gx[2] = {8, 89};
    const int gy[2] = {344, 399};
    const char *glbl[4] = {"HUMIDITY", "WIND", "PRESSURE", (st->is_day && st->uv_index > 0.1f) ? "UV INDEX" : "SUNSET"};
    char gval[4][16];
    snprintf(gval[0], sizeof(gval[0]), "%d%%", st->humidity);
    snprintf(gval[1], sizeof(gval[1]), "%d km/h", (int)(st->wind_kmh + 0.5f));
    snprintf(gval[2], sizeof(gval[2]), "%d hPa", st->pressure_hpa);
    if (st->is_day && st->uv_index > 0.1f) {
        snprintf(gval[3], sizeof(gval[3]), "%.1f", st->uv_index);
    } else {
        snprintf(gval[3], sizeof(gval[3]), "%s", st->sunset[0] ? st->sunset : "--:--");
    }

    for (int i = 0; i < 4; i++) {
        int x = gx[i % 2];
        int y = gy[i / 2];
        fill_rrect(fb, W, H, x, y, 75, 49, 10, pal.card, 160, pal.border, 68);
        draw_text_centered(fb, W, H, &font_noto_12, x + 37, y + 7, glbl[i], pal.text_sec, 225);
        draw_text_centered(fb, W, H, &font_noto_14b, x + 37, y + 25, gval[i], pal.text_pri, 255);
    }

    /* Forecast Card (y=456..614) */
    fill_rrect(fb, W, H, 8, 456, 156, 158, 14, pal.card, 168, pal.border, 78);
    draw_text(fb, W, H, &font_noto_12, 18, 466,
              st->view_mode == WEATHER_VIEW_HOURLY ? "NEXT 4 HOURS" : "3-DAY FORECAST",
              pal.text_sec, 240);
    draw_hline(fb, W, H, 16, 156, 484, pal.border, 55);

    if (st->view_mode == WEATHER_VIEW_DAILY) {
        int start = (st->daily_count >= 4) ? 1 : 0;
        int count = st->daily_count - start;
        if (count > 3) count = 3;
        for (int i = 0; i < count; i++) {
            const weather_daily_t *d = &st->daily[start + i];
            int ry = 494 + i * 38;
            draw_text(fb, W, H, &font_noto_14b, 18, ry + 8, d->weekday, pal.text_pri, 250);
            draw_weather_icon(fb, W, H, 76.0f, (float)(ry + 16), 12.0f, d->wmo_code, true);
            char tb[18];
            snprintf(tb, sizeof(tb), "%d/%d\xC2\xB0",
                     conv_temp(d->temp_min_c, st->use_fahrenheit),
                     conv_temp(d->temp_max_c, st->use_fahrenheit));
            draw_text_right(fb, W, H, &font_noto_14b, 154, ry + 8, tb, pal.text_pri, 250);
        }
    } else {
        int count = st->hourly_count;
        if (count > 4) count = 4;
        for (int i = 0; i < count; i++) {
            const weather_hourly_t *hr = &st->hourly[i];
            int ry = 490 + i * 29;
            char hb[10];
            snprintf(hb, sizeof(hb), "%02u:00", hr->hour);
            draw_text(fb, W, H, &font_noto_12, 18, ry + 7, hb, pal.text_sec, 240);
            bool hday = (hr->hour >= 6 && hr->hour < 19);
            draw_weather_icon(fb, W, H, 72.0f, (float)(ry + 13), 10.0f, hr->wmo_code, hday);
            char tb[10];
            snprintf(tb, sizeof(tb), "%d\xC2\xB0", conv_temp(hr->temp_c, st->use_fahrenheit));
            draw_text_centered(fb, W, H, &font_noto_14b, 108, ry + 5, tb, pal.text_pri, 255);
            char pb[8];
            snprintf(pb, sizeof(pb), "%u%%", hr->precip_prob);
            draw_text_right(fb, W, H, &font_noto_12, 154, ry + 7, pb, pal.accent2, 240);
        }
    }

    draw_text_centered(fb, W, H, &font_noto_12, W / 2, 620, "TAP: VIEW  |  IMU AUTO", pal.text_sec, 200);
}

void weather_ui_render(uint16_t *fb, const weather_state_t *st)
{
    if (!fb || !st) return;
    int w = weather_rot_width(st->rotation);
    int h = weather_rot_height(st->rotation);

    if (!st->has_weather) {
        render_status_screen(fb, w, h, st);
        return;
    }

    if (weather_rot_is_landscape(st->rotation)) {
        render_landscape(fb, st);
    } else {
        render_portrait(fb, st);
    }
}

static inline uint16_t maybe_swap16(uint16_t v, bool swap)
{
    return swap ? (uint16_t)((v >> 8) | (v << 8)) : v;
}

void weather_ui_blit_to_panel(const uint16_t *logical_fb,
                              uint16_t *panel_fb,
                              weather_rotation_t rot,
                              bool byte_swap)
{
    if (!logical_fb || !panel_fb) return;

    switch (rot) {
    case WEATHER_ROT_0:
        for (int y = 0; y < WEATHER_PANEL_H; y++) {
            for (int x = 0; x < WEATHER_PANEL_W; x++) {
                panel_fb[y * WEATHER_PANEL_W + x] =
                    maybe_swap16(logical_fb[y * WEATHER_PANEL_W + x], byte_swap);
            }
        }
        break;
    case WEATHER_ROT_180:
        for (int y = 0; y < WEATHER_PANEL_H; y++) {
            int dy = (WEATHER_PANEL_H - 1) - y;
            for (int x = 0; x < WEATHER_PANEL_W; x++) {
                int dx = (WEATHER_PANEL_W - 1) - x;
                panel_fb[dy * WEATHER_PANEL_W + dx] =
                    maybe_swap16(logical_fb[y * WEATHER_PANEL_W + x], byte_swap);
            }
        }
        break;
    case WEATHER_ROT_90:
        /* Logical 640x172 -> Physical 172x640: px = 171 - ly, py = lx */
        for (int ly = 0; ly < WEATHER_PANEL_W; ly++) {
            int px = (WEATHER_PANEL_W - 1) - ly;
            const uint16_t *src_row = logical_fb + ly * WEATHER_PANEL_H;
            for (int lx = 0; lx < WEATHER_PANEL_H; lx++) {
                panel_fb[lx * WEATHER_PANEL_W + px] = maybe_swap16(src_row[lx], byte_swap);
            }
        }
        break;
    case WEATHER_ROT_270:
        /* Logical 640x172 -> Physical 172x640: px = ly, py = 639 - lx */
        for (int ly = 0; ly < WEATHER_PANEL_W; ly++) {
            int px = ly;
            const uint16_t *src_row = logical_fb + ly * WEATHER_PANEL_H;
            for (int lx = 0; lx < WEATHER_PANEL_H; lx++) {
                int py = (WEATHER_PANEL_H - 1) - lx;
                panel_fb[py * WEATHER_PANEL_W + px] = maybe_swap16(src_row[lx], byte_swap);
            }
        }
        break;
    }
}

weather_action_t weather_ui_hit_test(const weather_state_t *st, int lx, int ly)
{
    if (!st) return WEATHER_ACT_NONE;

    if (weather_rot_is_landscape(st->rotation)) {
        if (lx >= 184 && lx <= 228 && ly >= 8 && ly <= 48) return WEATHER_ACT_TOGGLE_UNIT;
        if (lx >= 530 && lx <= 632 && ly >= 8 && ly <= 48) return WEATHER_ACT_CYCLE_ROT;
        if (lx >= 236 && lx <= 430 && ly >= 8 && ly <= 52) return WEATHER_ACT_REFRESH;
        return WEATHER_ACT_TOGGLE_VIEW;
    } else {
        if (lx >= 124 && lx <= 170 && ly >= 0 && ly <= 42) return WEATHER_ACT_TOGGLE_UNIT;
        if (lx >= 36 && lx <= 124 && ly >= 0 && ly <= 42) return WEATHER_ACT_CYCLE_ROT;
        if (lx >= 8 && lx <= 164 && ly >= 42 && ly <= 138) return WEATHER_ACT_REFRESH;
        return WEATHER_ACT_TOGGLE_VIEW;
    }
}
