#include "gfx.h"
#include <string.h>
#include <stdarg.h>
#include <stdio.h>
#include <math.h>

#define GFX_PI 3.14159265358979323846

/* Classic 5x7 ASCII bitmap font (0x20..0x7E), column-major, LSB = top row */
static const uint8_t s_font5x7[95][5] = {
    {0x00,0x00,0x00,0x00,0x00}, /* ' ' */
    {0x00,0x00,0x5F,0x00,0x00}, /* '!' */
    {0x00,0x07,0x00,0x07,0x00}, /* '"' */
    {0x14,0x7F,0x14,0x7F,0x14}, /* '#' */
    {0x24,0x2A,0x7F,0x2A,0x12}, /* '$' */
    {0x23,0x13,0x08,0x64,0x62}, /* '%' */
    {0x36,0x49,0x55,0x22,0x50}, /* '&' */
    {0x00,0x05,0x03,0x00,0x00}, /* '\'' */
    {0x00,0x1C,0x22,0x41,0x00}, /* '(' */
    {0x00,0x41,0x22,0x1C,0x00}, /* ')' */
    {0x14,0x08,0x3E,0x08,0x14}, /* '*' */
    {0x08,0x08,0x3E,0x08,0x08}, /* '+' */
    {0x00,0x50,0x30,0x00,0x00}, /* ',' */
    {0x08,0x08,0x08,0x08,0x08}, /* '-' */
    {0x00,0x60,0x60,0x00,0x00}, /* '.' */
    {0x20,0x10,0x08,0x04,0x02}, /* '/' */
    {0x3E,0x51,0x49,0x45,0x3E}, /* '0' */
    {0x00,0x42,0x7F,0x40,0x00}, /* '1' */
    {0x42,0x61,0x51,0x49,0x46}, /* '2' */
    {0x21,0x41,0x45,0x4B,0x31}, /* '3' */
    {0x18,0x14,0x12,0x7F,0x10}, /* '4' */
    {0x27,0x45,0x45,0x45,0x39}, /* '5' */
    {0x3C,0x4A,0x49,0x49,0x30}, /* '6' */
    {0x01,0x71,0x09,0x05,0x03}, /* '7' */
    {0x36,0x49,0x49,0x49,0x36}, /* '8' */
    {0x06,0x49,0x49,0x29,0x1E}, /* '9' */
    {0x00,0x36,0x36,0x00,0x00}, /* ':' */
    {0x00,0x56,0x36,0x00,0x00}, /* ';' */
    {0x08,0x14,0x22,0x41,0x00}, /* '<' */
    {0x14,0x14,0x14,0x14,0x14}, /* '=' */
    {0x00,0x41,0x22,0x14,0x08}, /* '>' */
    {0x02,0x01,0x51,0x09,0x06}, /* '?' */
    {0x32,0x49,0x79,0x41,0x3E}, /* '@' */
    {0x7E,0x11,0x11,0x11,0x7E}, /* 'A' */
    {0x7F,0x49,0x49,0x49,0x36}, /* 'B' */
    {0x3E,0x41,0x41,0x41,0x22}, /* 'C' */
    {0x7F,0x41,0x41,0x22,0x1C}, /* 'D' */
    {0x7F,0x49,0x49,0x49,0x41}, /* 'E' */
    {0x7F,0x09,0x09,0x09,0x01}, /* 'F' */
    {0x3E,0x41,0x49,0x49,0x7A}, /* 'G' */
    {0x7F,0x08,0x08,0x08,0x7F}, /* 'H' */
    {0x00,0x41,0x7F,0x41,0x00}, /* 'I' */
    {0x20,0x40,0x41,0x3F,0x01}, /* 'J' */
    {0x7F,0x08,0x14,0x22,0x41}, /* 'K' */
    {0x7F,0x40,0x40,0x40,0x40}, /* 'L' */
    {0x7F,0x02,0x0C,0x02,0x7F}, /* 'M' */
    {0x7F,0x04,0x08,0x10,0x7F}, /* 'N' */
    {0x3E,0x41,0x41,0x41,0x3E}, /* 'O' */
    {0x7F,0x09,0x09,0x09,0x06}, /* 'P' */
    {0x3E,0x41,0x51,0x21,0x5E}, /* 'Q' */
    {0x7F,0x09,0x19,0x29,0x46}, /* 'R' */
    {0x46,0x49,0x49,0x49,0x31}, /* 'S' */
    {0x01,0x01,0x7F,0x01,0x01}, /* 'T' */
    {0x3F,0x40,0x40,0x40,0x3F}, /* 'U' */
    {0x1F,0x20,0x40,0x20,0x1F}, /* 'V' */
    {0x3F,0x40,0x38,0x40,0x3F}, /* 'W' */
    {0x63,0x14,0x08,0x14,0x63}, /* 'X' */
    {0x07,0x08,0x70,0x08,0x07}, /* 'Y' */
    {0x61,0x51,0x49,0x45,0x43}, /* 'Z' */
    {0x00,0x7F,0x41,0x41,0x00}, /* '[' */
    {0x02,0x04,0x08,0x10,0x20}, /* '\\' */
    {0x00,0x41,0x41,0x7F,0x00}, /* ']' */
    {0x04,0x02,0x01,0x02,0x04}, /* '^' */
    {0x40,0x40,0x40,0x40,0x40}, /* '_' */
    {0x00,0x01,0x02,0x04,0x00}, /* '`' */
    {0x20,0x54,0x54,0x54,0x78}, /* 'a' */
    {0x7F,0x48,0x44,0x44,0x38}, /* 'b' */
    {0x38,0x44,0x44,0x44,0x20}, /* 'c' */
    {0x38,0x44,0x44,0x48,0x7F}, /* 'd' */
    {0x38,0x54,0x54,0x54,0x18}, /* 'e' */
    {0x08,0x7E,0x09,0x01,0x02}, /* 'f' */
    {0x0C,0x52,0x52,0x52,0x3E}, /* 'g' */
    {0x7F,0x08,0x04,0x04,0x78}, /* 'h' */
    {0x00,0x44,0x7D,0x40,0x00}, /* 'i' */
    {0x20,0x40,0x44,0x3D,0x00}, /* 'j' */
    {0x7F,0x10,0x28,0x44,0x00}, /* 'k' */
    {0x00,0x41,0x7F,0x40,0x00}, /* 'l' */
    {0x7C,0x04,0x18,0x04,0x78}, /* 'm' */
    {0x7C,0x08,0x04,0x04,0x78}, /* 'n' */
    {0x38,0x44,0x44,0x44,0x38}, /* 'o' */
    {0x7C,0x14,0x14,0x14,0x08}, /* 'p' */
    {0x08,0x14,0x14,0x18,0x7C}, /* 'q' */
    {0x7C,0x08,0x04,0x04,0x08}, /* 'r' */
    {0x48,0x54,0x54,0x54,0x20}, /* 's' */
    {0x04,0x3F,0x44,0x40,0x20}, /* 't' */
    {0x3C,0x40,0x40,0x20,0x7C}, /* 'u' */
    {0x1C,0x20,0x40,0x20,0x1C}, /* 'v' */
    {0x3C,0x40,0x30,0x40,0x3C}, /* 'w' */
    {0x44,0x28,0x10,0x28,0x44}, /* 'x' */
    {0x0C,0x50,0x50,0x50,0x3C}, /* 'y' */
    {0x44,0x64,0x54,0x4C,0x44}, /* 'z' */
    {0x00,0x08,0x36,0x41,0x00}, /* '{' */
    {0x00,0x00,0x7F,0x00,0x00}, /* '|' */
    {0x00,0x41,0x36,0x08,0x00}, /* '}' */
    {0x10,0x08,0x08,0x10,0x08}  /* '~' */
};

void gfx_clear(gfx_t *g) {
    memset(g->fb, 0, sizeof(g->fb));
}

void gfx_set_pixel(gfx_t *g, int x, int y, bool on) {
    if (x < 0 || x >= HAL_DISPLAY_W || y < 0 || y >= HAL_DISPLAY_H) {
        return;
    }
    int idx = (y >> 3) * HAL_DISPLAY_W + x;
    uint8_t mask = (uint8_t)(1U << (y & 7));
    if (on) {
        g->fb[idx] |= mask;
    } else {
        g->fb[idx] &= (uint8_t)(~mask);
    }
}

bool gfx_get_pixel(const gfx_t *g, int x, int y) {
    if (x < 0 || x >= HAL_DISPLAY_W || y < 0 || y >= HAL_DISPLAY_H) {
        return false;
    }
    int idx = (y >> 3) * HAL_DISPLAY_W + x;
    return (g->fb[idx] & (uint8_t)(1U << (y & 7))) != 0;
}

void gfx_hline(gfx_t *g, int x, int y, int w, bool on) {
    int i;
    for (i = 0; i < w; i++) {
        gfx_set_pixel(g, x + i, y, on);
    }
}

void gfx_vline(gfx_t *g, int x, int y, int h, bool on) {
    int i;
    for (i = 0; i < h; i++) {
        gfx_set_pixel(g, x, y + i, on);
    }
}

void gfx_line(gfx_t *g, int x0, int y0, int x1, int y1, bool on) {
    int dx = (x1 > x0) ? (x1 - x0) : (x0 - x1);
    int sx = (x0 < x1) ? 1 : -1;
    int dy = -((y1 > y0) ? (y1 - y0) : (y0 - y1));
    int sy = (y0 < y1) ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        gfx_set_pixel(g, x0, y0, on);
        if (x0 == x1 && y0 == y1) {
            break;
        }
        int e2 = 2 * err;
        if (e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}

void gfx_rect(gfx_t *g, int x, int y, int w, int h, bool on) {
    if (w <= 0 || h <= 0) {
        return;
    }
    gfx_hline(g, x, y, w, on);
    gfx_hline(g, x, y + h - 1, w, on);
    gfx_vline(g, x, y, h, on);
    gfx_vline(g, x + w - 1, y, h, on);
}

void gfx_fill_rect(gfx_t *g, int x, int y, int w, int h, bool on) {
    int r;
    for (r = 0; r < h; r++) {
        gfx_hline(g, x, y + r, w, on);
    }
}

void gfx_round_rect(gfx_t *g, int x, int y, int w, int h, bool on) {
    if (w <= 0 || h <= 0) {
        return;
    }
    if (w < 4 || h < 4) {
        gfx_rect(g, x, y, w, h, on);
        return;
    }
    gfx_hline(g, x + 1, y, w - 2, on);
    gfx_hline(g, x + 1, y + h - 1, w - 2, on);
    gfx_vline(g, x, y + 1, h - 2, on);
    gfx_vline(g, x + w - 1, y + 1, h - 2, on);
}

void gfx_fill_round_rect(gfx_t *g, int x, int y, int w, int h, bool on) {
    int r;
    if (w <= 0 || h <= 0) {
        return;
    }
    if (w < 4 || h < 4) {
        gfx_fill_rect(g, x, y, w, h, on);
        return;
    }
    gfx_hline(g, x + 1, y, w - 2, on);
    for (r = 1; r < h - 1; r++) {
        gfx_hline(g, x, y + r, w, on);
    }
    gfx_hline(g, x + 1, y + h - 1, w - 2, on);
}

void gfx_circle(gfx_t *g, int cx, int cy, int r, bool on) {
    int x = r;
    int y = 0;
    int err = 1 - r;
    if (r < 0) return;
    if (r == 0) {
        gfx_set_pixel(g, cx, cy, on);
        return;
    }
    while (x >= y) {
        gfx_set_pixel(g, cx + x, cy + y, on);
        gfx_set_pixel(g, cx + y, cy + x, on);
        gfx_set_pixel(g, cx - y, cy + x, on);
        gfx_set_pixel(g, cx - x, cy + y, on);
        gfx_set_pixel(g, cx - x, cy - y, on);
        gfx_set_pixel(g, cx - y, cy - x, on);
        gfx_set_pixel(g, cx + y, cy - x, on);
        gfx_set_pixel(g, cx + x, cy - y, on);
        y++;
        if (err < 0) {
            err += 2 * y + 1;
        } else {
            x--;
            err += 2 * (y - x) + 1;
        }
    }
}

void gfx_fill_circle(gfx_t *g, int cx, int cy, int r, bool on) {
    int x = r;
    int y = 0;
    int err = 1 - r;
    if (r < 0) return;
    if (r == 0) {
        gfx_set_pixel(g, cx, cy, on);
        return;
    }
    while (x >= y) {
        gfx_hline(g, cx - x, cy + y, 2 * x + 1, on);
        gfx_hline(g, cx - x, cy - y, 2 * x + 1, on);
        gfx_hline(g, cx - y, cy + x, 2 * y + 1, on);
        gfx_hline(g, cx - y, cy - x, 2 * y + 1, on);
        y++;
        if (err < 0) {
            err += 2 * y + 1;
        } else {
            x--;
            err += 2 * (y - x) + 1;
        }
    }
}

static void gfx_line_clipped(gfx_t *g, int x0, int y0, int x1, int y1,
                             int clip_x, int clip_y, int clip_w, int clip_h, bool on) {
    int dx = (x1 > x0) ? (x1 - x0) : (x0 - x1);
    int sx = (x0 < x1) ? 1 : -1;
    int dy = -((y1 > y0) ? (y1 - y0) : (y0 - y1));
    int sy = (y0 < y1) ? 1 : -1;
    int err = dx + dy;
    int x_max = clip_x + clip_w - 1;
    int y_max = clip_y + clip_h - 1;
    for (;;) {
        if (x0 >= clip_x && x0 <= x_max && y0 >= clip_y && y0 <= y_max) {
            gfx_set_pixel(g, x0, y0, on);
        }
        if (x0 == x1 && y0 == y1) {
            break;
        }
        {
            int e2 = 2 * err;
            if (e2 >= dy) {
                err += dy;
                x0 += sx;
            }
            if (e2 <= dx) {
                err += dx;
                y0 += sy;
            }
        }
    }
}

void gfx_stick_box(gfx_t *g, int x, int y, int size, int ch_x_us, int ch_y_us, const char *label) {
    int inner = size - 6;
    int cx = x + size / 2;
    int cy = y + size / 2;
    int dx, dy, px, py;

    if (size < 12) return;
    if (ch_x_us < 1000) ch_x_us = 1000;
    if (ch_x_us > 2000) ch_x_us = 2000;
    if (ch_y_us < 1000) ch_y_us = 1000;
    if (ch_y_us > 2000) ch_y_us = 2000;

    gfx_rect(g, x, y, size, size, true);
    /* Dotted center crosshairs */
    for (dx = x + 2; dx < x + size - 2; dx += 3) {
        gfx_set_pixel(g, dx, cy, true);
    }
    for (dy = y + 2; dy < y + size - 2; dy += 3) {
        gfx_set_pixel(g, cx, dy, true);
    }

    /* Map 1000..2000us to inner box; Y is inverted (2000us = top) */
    px = x + 3 + ((ch_x_us - 1000) * inner) / 1000;
    py = y + 3 + ((2000 - ch_y_us) * inner) / 1000;
    gfx_fill_circle(g, px, py, 2, true);

    if (label && label[0] != '\0') {
        int lw = (int)strlen(label) * 6;
        int lx = x + (size - lw) / 2;
        gfx_draw_str(g, lx, y + size + 2, label);
    }
}

void gfx_horizon(gfx_t *g, int x, int y, int w, int h, int16_t roll_ddeg, int16_t pitch_ddeg) {
    int cx = x + w / 2;
    int cy = y + h / 2;
    double roll_rad = ((double)roll_ddeg / 10.0) * (GFX_PI / 180.0);
    double cos_r = cos(roll_rad);
    double sin_r = sin(roll_rad);
    double pitch_px = ((double)pitch_ddeg / 10.0) * ((double)h / 70.0);
    int half_len = (w > h ? w : h) / 2 + 4;
    int ix0, iy0, ix1, iy1;
    int ladder;

    if (w < 16 || h < 16) return;

    /* Frame */
    gfx_fill_rect(g, x, y, w, h, false);
    gfx_rect(g, x, y, w, h, true);

    /* Main artificial horizon line */
    {
        double ox = (double)cx + sin_r * pitch_px;
        double oy = (double)cy + cos_r * pitch_px;
        ix0 = (int)(ox - cos_r * (double)half_len);
        iy0 = (int)(oy + sin_r * (double)half_len);
        ix1 = (int)(ox + cos_r * (double)half_len);
        iy1 = (int)(oy - sin_r * (double)half_len);
        gfx_line_clipped(g, ix0, iy0, ix1, iy1, x + 1, y + 1, w - 2, h - 2, true);
    }

    /* Pitch ladder rungs at +/- 15 deg */
    for (ladder = -1; ladder <= 1; ladder += 2) {
        double p_off = pitch_px + (double)ladder * 15.0 * ((double)h / 70.0);
        double ox = (double)cx + sin_r * p_off;
        double oy = (double)cy + cos_r * p_off;
        int rlen = 7;
        ix0 = (int)(ox - cos_r * (double)rlen);
        iy0 = (int)(oy + sin_r * (double)rlen);
        ix1 = (int)(ox + cos_r * (double)rlen);
        iy1 = (int)(oy - sin_r * (double)rlen);
        gfx_line_clipped(g, ix0, iy0, ix1, iy1, x + 1, y + 1, w - 2, h - 2, true);
    }

    /* Fixed center aircraft reticle (- v -) */
    gfx_hline(g, cx - 8, cy, 5, true);
    gfx_hline(g, cx + 4, cy, 5, true);
    gfx_line(g, cx - 2, cy, cx, cy + 2, true);
    gfx_line(g, cx, cy + 2, cx + 2, cy, true);

    /* Side bank reference ticks */
    gfx_hline(g, x + 1, cy, 3, true);
    gfx_hline(g, x + w - 4, cy, 3, true);
    gfx_vline(g, cx, y + 1, 3, true);
}

void gfx_wave_init(gfx_wave_t *w) {
    if (!w) return;
    memset(w, 0, sizeof(*w));
}

void gfx_wave_push(gfx_wave_t *w, int32_t val) {
    if (!w) return;
    w->samples[w->head] = val;
    w->head = (uint16_t)((w->head + 1U) % GFX_WAVE_CAP);
    if (w->count < GFX_WAVE_CAP) {
        w->count++;
    }
}

bool gfx_wave_stats(const gfx_wave_t *w, int32_t *out_min, int32_t *out_max) {
    int n, start_idx, i;
    int32_t lo, hi;
    if (!w || w->count == 0U) {
        return false;
    }
    n = (int)w->count;
    start_idx = ((int)w->head - n + GFX_WAVE_CAP) % GFX_WAVE_CAP;
    lo = w->samples[start_idx];
    hi = lo;
    for (i = 1; i < n; i++) {
        int32_t v = w->samples[(start_idx + i) % GFX_WAVE_CAP];
        if (v < lo) lo = v;
        if (v > hi) hi = v;
    }
    if (out_min) *out_min = lo;
    if (out_max) *out_max = hi;
    return true;
}

void gfx_wave_draw(gfx_t *g, const gfx_wave_t *w, int x, int y, int width, int height,
                   int32_t min_v, int32_t max_v, bool auto_scale, const char *unit) {
    int plot_x = x;
    int plot_y = y;
    int plot_w = width;
    int plot_h = height;
    int32_t lo = min_v;
    int32_t hi = max_v;
    int i, n, start_idx;
    int prev_px = 0, prev_py = 0;

    if (!w || plot_w < 16 || plot_h < 12) return;

    gfx_rect(g, plot_x, plot_y, plot_w, plot_h, true);

    /* Horizontal dotted midline */
    for (i = plot_x + 2; i < plot_x + plot_w - 2; i += 4) {
        gfx_set_pixel(g, i, plot_y + plot_h / 2, true);
    }

    n = (int)w->count;
    if (n > plot_w - 4) {
        n = plot_w - 4;
    }
    if (n <= 0) {
        return;
    }

    start_idx = ((int)w->head - n + GFX_WAVE_CAP) % GFX_WAVE_CAP;

    if (auto_scale) {
        lo = w->samples[start_idx];
        hi = lo;
        for (i = 1; i < n; i++) {
            int32_t v = w->samples[(start_idx + i) % GFX_WAVE_CAP];
            if (v < lo) lo = v;
            if (v > hi) hi = v;
        }
        if (hi - lo < 10) {
            lo -= 5;
            hi += 5;
        }
    }
    if (hi <= lo) {
        hi = lo + 1;
    }

    for (i = 0; i < n; i++) {
        int32_t v = w->samples[(start_idx + i) % GFX_WAVE_CAP];
        int32_t clamped = v;
        int px, py;
        if (clamped < lo) clamped = lo;
        if (clamped > hi) clamped = hi;
        px = plot_x + 2 + ((n > 1) ? (i * (plot_w - 5)) / (n - 1) : 0);
        py = plot_y + plot_h - 2 - (int)(((int64_t)(clamped - lo) * (int64_t)(plot_h - 4)) / (int64_t)(hi - lo));
        if (i == 0) {
            gfx_set_pixel(g, px, py, true);
        } else {
            gfx_line_clipped(g, prev_px, prev_py, px, py,
                             plot_x + 1, plot_y + 1, plot_w - 2, plot_h - 2, true);
        }
        prev_px = px;
        prev_py = py;
    }

    /* Compact min/max labels inside top-right / bottom-right corner */
    {
        char hi_buf[16];
        char lo_buf[16];
        const char *u = unit ? unit : "";
        int hi_w, lo_w;
        snprintf(hi_buf, sizeof(hi_buf), "%ld%s", (long)hi, u);
        snprintf(lo_buf, sizeof(lo_buf), "%ld%s", (long)lo, u);
        hi_w = (int)strlen(hi_buf) * 6;
        lo_w = (int)strlen(lo_buf) * 6;
        gfx_fill_rect(g, plot_x + plot_w - hi_w - 2, plot_y + 1, hi_w + 1, 8, false);
        gfx_draw_str(g, plot_x + plot_w - hi_w - 1, plot_y + 2, hi_buf);
        gfx_fill_rect(g, plot_x + plot_w - lo_w - 2, plot_y + plot_h - 9, lo_w + 1, 8, false);
        gfx_draw_str(g, plot_x + plot_w - lo_w - 1, plot_y + plot_h - 8, lo_buf);
    }
}

void gfx_draw_modal(gfx_t *g, const char *title, const char *msg, bool yes_selected) {
    int bx = 10, by = 14, bw = 108, bh = 40;
    gfx_fill_rect(g, bx, by, bw, bh, false);
    gfx_rect(g, bx, by, bw, bh, true);
    gfx_fill_rect(g, bx + 1, by + 1, bw - 2, 9, true);
    if (title) {
        int tw = (int)strlen(title) * 6;
        int tx = bx + (bw - tw) / 2;
        if (tx < bx + 3) tx = bx + 3;
        gfx_draw_str_inv(g, tx, by + 2, title);
    }
    if (msg) {
        int mw = (int)strlen(msg) * 6;
        int mx = bx + (bw - mw) / 2;
        if (mx < bx + 3) mx = bx + 3;
        gfx_draw_str(g, mx, by + 14, msg);
    }
    if (!yes_selected) {
        gfx_fill_rect(g, bx + 12, by + 26, 36, 10, true);
        gfx_draw_str_inv(g, bx + 18, by + 28, "[NO]");
        gfx_rect(g, bx + 60, by + 26, 36, 10, true);
        gfx_draw_str(g, bx + 63, by + 28, "[YES]");
    } else {
        gfx_rect(g, bx + 12, by + 26, 36, 10, true);
        gfx_draw_str(g, bx + 18, by + 28, "[NO]");
        gfx_fill_rect(g, bx + 60, by + 26, 36, 10, true);
        gfx_draw_str_inv(g, bx + 63, by + 28, "[YES]");
    }
}

void gfx_draw_toast(gfx_t *g, const char *msg) {
    int len, w, x;
    if (!msg || msg[0] == '\0') return;
    len = (int)strlen(msg);
    w = len * 6 + 12;
    if (w > 124) w = 124;
    x = (HAL_DISPLAY_W - w) / 2;
    gfx_fill_rect(g, x - 1, 22, w + 2, 17, false);
    gfx_rect(g, x, 23, w, 15, true);
    gfx_fill_rect(g, x + 2, 25, w - 4, 11, true);
    gfx_draw_str_inv(g, x + 6, 27, msg);
}

void gfx_progress_bar(gfx_t *g, int x, int y, int w, int h, int pct) {
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    gfx_round_rect(g, x, y, w, h, true);
    if (w > 2 && h > 2) {
        int inner_w = w - 2;
        int fill_w = (inner_w * pct) / 100;
        gfx_fill_rect(g, x + 1, y + 1, inner_w, h - 2, false);
        if (fill_w > 0) {
            gfx_fill_rect(g, x + 1, y + 1, fill_w, h - 2, true);
        }
    }
}

void gfx_progress_bar_ticks(gfx_t *g, int x, int y, int w, int h, int pct, int ticks) {
    int t;
    gfx_progress_bar(g, x, y, w, h, pct);
    if (ticks <= 1 || w < 12 || h < 5) {
        return;
    }
    for (t = 1; t < ticks; t++) {
        int tx = x + 1 + ((w - 2) * t) / ticks;
        bool filled = gfx_get_pixel(g, tx, y + h / 2);
        gfx_set_pixel(g, tx, y + 1, !filled);
        gfx_set_pixel(g, tx, y + h - 2, !filled);
    }
}

void gfx_draw_badge(gfx_t *g, int x, int y, const char *text, bool inverted) {
    int len, bw;
    if (!text || text[0] == '\0') return;
    len = (int)strlen(text);
    bw = len * 6 + 5;
    if (inverted) {
        gfx_fill_round_rect(g, x, y, bw, 9, true);
        gfx_draw_str_inv(g, x + 3, y + 1, text);
    } else {
        gfx_fill_round_rect(g, x, y, bw, 9, false);
        gfx_round_rect(g, x, y, bw, 9, true);
        gfx_draw_str(g, x + 3, y + 1, text);
    }
}

void gfx_draw_context_strip(gfx_t *g, const char *left, const char *right) {
    gfx_hline(g, 0, 55, HAL_DISPLAY_W, true);
    gfx_fill_rect(g, 0, 56, HAL_DISPLAY_W, 8, false);
    if (left && left[0] != '\0') {
        gfx_draw_str(g, 2, 57, left);
    }
    if (right && right[0] != '\0') {
        int rw = (int)strlen(right) * 6;
        int rx = HAL_DISPLAY_W - rw - 1;
        if (rx < 2) rx = 2;
        gfx_draw_str(g, rx, 57, right);
    }
}

void gfx_bar_graph(gfx_t *g, int x, int y, int w, int h, int val, int min_v, int max_v) {
    int pct = 0;
    if (max_v > min_v) {
        if (val < min_v) val = min_v;
        if (val > max_v) val = max_v;
        pct = ((val - min_v) * 100) / (max_v - min_v);
    }
    gfx_progress_bar(g, x, y, w, h, pct);
}

void gfx_draw_char(gfx_t *g, int x, int y, char c, bool fg, bool bg_fill) {
    int idx = (int)((unsigned char)c) - 32;
    int col, row;
    if (idx < 0 || idx >= 95) {
        idx = 0;
    }
    for (col = 0; col < 5; col++) {
        uint8_t bits = s_font5x7[idx][col];
        for (row = 0; row < 7; row++) {
            bool lit = ((bits >> row) & 1U) != 0;
            if (lit) {
                gfx_set_pixel(g, x + col, y + row, fg);
            } else if (bg_fill) {
                gfx_set_pixel(g, x + col, y + row, !fg);
            }
        }
    }
    if (bg_fill) {
        for (row = 0; row < 7; row++) {
            gfx_set_pixel(g, x + 5, y + row, !fg);
        }
    }
}

void gfx_draw_str(gfx_t *g, int x, int y, const char *s) {
    int cx = x;
    while (*s) {
        gfx_draw_char(g, cx, y, *s++, true, false);
        cx += 6;
    }
}

void gfx_draw_str_inv(gfx_t *g, int x, int y, const char *s) {
    int cx = x;
    while (*s) {
        gfx_draw_char(g, cx, y, *s++, false, true);
        cx += 6;
    }
}

void gfx_printf(gfx_t *g, int x, int y, const char *fmt, ...) {
    char buf[64];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    gfx_draw_str(g, x, y, buf);
}

void gfx_printf_inv(gfx_t *g, int x, int y, const char *fmt, ...) {
    char buf[64];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    gfx_draw_str_inv(g, x, y, buf);
}

/* Crisp 7x9 large numeric/symbol font (row-major, 7 bits wide, bit 6 = left) */
static const uint8_t s_digits7x9[10][9] = {
    { 0x3E, 0x63, 0x67, 0x6F, 0x7B, 0x73, 0x63, 0x63, 0x3E }, /* 0 */
    { 0x18, 0x38, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x7E }, /* 1 */
    { 0x3E, 0x63, 0x03, 0x06, 0x1C, 0x30, 0x60, 0x63, 0x7F }, /* 2 */
    { 0x3E, 0x63, 0x03, 0x06, 0x1C, 0x06, 0x03, 0x63, 0x3E }, /* 3 */
    { 0x06, 0x0E, 0x1E, 0x36, 0x66, 0x7F, 0x06, 0x06, 0x06 }, /* 4 */
    { 0x7F, 0x60, 0x60, 0x7E, 0x03, 0x03, 0x03, 0x63, 0x3E }, /* 5 */
    { 0x3E, 0x63, 0x60, 0x7E, 0x63, 0x63, 0x63, 0x63, 0x3E }, /* 6 */
    { 0x7F, 0x63, 0x06, 0x0C, 0x18, 0x18, 0x18, 0x18, 0x18 }, /* 7 */
    { 0x3E, 0x63, 0x63, 0x3E, 0x63, 0x63, 0x63, 0x63, 0x3E }, /* 8 */
    { 0x3E, 0x63, 0x63, 0x63, 0x3F, 0x03, 0x03, 0x63, 0x3E }  /* 9 */
};

static void draw_glyph7x9(gfx_t *g, int x, int y, const uint8_t rows[9], bool fg) {
    int r, c;
    for (r = 0; r < 9; r++) {
        uint8_t bits = rows[r];
        for (c = 0; c < 7; c++) {
            if (((bits >> (6 - c)) & 1U) != 0U) {
                gfx_set_pixel(g, x + c, y + r, fg);
            }
        }
    }
}

int gfx_draw_char_lg(gfx_t *g, int x, int y, char c, bool fg) {
    static const uint8_t kPct[9]   = { 0x62, 0x64, 0x08, 0x10, 0x10, 0x20, 0x46, 0x06, 0x00 };
    static const uint8_t kVolt[9]  = { 0x63, 0x63, 0x63, 0x63, 0x36, 0x36, 0x1C, 0x1C, 0x08 };
    static const uint8_t kPlus[9]  = { 0x00, 0x00, 0x18, 0x18, 0x7E, 0x18, 0x18, 0x00, 0x00 };
    static const uint8_t kMinus[9] = { 0x00, 0x00, 0x00, 0x00, 0x7E, 0x00, 0x00, 0x00, 0x00 };
    static const uint8_t kS[9]     = { 0x3E, 0x63, 0x60, 0x3E, 0x07, 0x03, 0x03, 0x63, 0x3E };

    if (c >= '0' && c <= '9') {
        draw_glyph7x9(g, x, y, s_digits7x9[c - '0'], fg);
        return 8;
    }
    if (c == '.') {
        gfx_fill_rect(g, x, y + 7, 2, 2, fg);
        return 4;
    }
    if (c == ':') {
        gfx_fill_rect(g, x, y + 2, 2, 2, fg);
        gfx_fill_rect(g, x, y + 6, 2, 2, fg);
        return 4;
    }
    if (c == '%') {
        draw_glyph7x9(g, x, y, kPct, fg);
        return 8;
    }
    if (c == 'V' || c == 'v') {
        draw_glyph7x9(g, x, y, kVolt, fg);
        return 8;
    }
    if (c == 'S' || c == 's') {
        draw_glyph7x9(g, x, y, kS, fg);
        return 8;
    }
    if (c == '+') {
        draw_glyph7x9(g, x, y, kPlus, fg);
        return 8;
    }
    if (c == '-') {
        draw_glyph7x9(g, x, y, kMinus, fg);
        return 8;
    }
    if (c == ' ') {
        return 4;
    }
    /* Fallback to 5x7 vertically aligned */
    gfx_draw_char(g, x, y + 2, c, fg, false);
    return 6;
}

void gfx_draw_num_lg(gfx_t *g, int x, int y, const char *s) {
    int cx = x;
    if (!s) return;
    while (*s) {
        cx += gfx_draw_char_lg(g, cx, y, *s++, true);
    }
}
