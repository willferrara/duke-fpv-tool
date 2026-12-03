#ifndef DUKE_FPV_GFX_H
#define DUKE_FPV_GFX_H

#include <stdint.h>
#include <stdbool.h>
#include "../hal/hal.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint8_t fb[HAL_FB_SIZE];
} gfx_t;

#define GFX_WAVE_CAP 96

typedef struct {
    int32_t samples[GFX_WAVE_CAP];
    uint16_t head;
    uint16_t count;
} gfx_wave_t;

void gfx_clear(gfx_t *g);
void gfx_set_pixel(gfx_t *g, int x, int y, bool on);
bool gfx_get_pixel(const gfx_t *g, int x, int y);
void gfx_hline(gfx_t *g, int x, int y, int w, bool on);
void gfx_vline(gfx_t *g, int x, int y, int h, bool on);
void gfx_line(gfx_t *g, int x0, int y0, int x1, int y1, bool on);
void gfx_rect(gfx_t *g, int x, int y, int w, int h, bool on);
void gfx_fill_rect(gfx_t *g, int x, int y, int w, int h, bool on);
void gfx_round_rect(gfx_t *g, int x, int y, int w, int h, bool on);
void gfx_fill_round_rect(gfx_t *g, int x, int y, int w, int h, bool on);
void gfx_circle(gfx_t *g, int cx, int cy, int r, bool on);
void gfx_fill_circle(gfx_t *g, int cx, int cy, int r, bool on);
void gfx_progress_bar(gfx_t *g, int x, int y, int w, int h, int pct);
void gfx_progress_bar_ticks(gfx_t *g, int x, int y, int w, int h, int pct, int ticks);
void gfx_bar_graph(gfx_t *g, int x, int y, int w, int h, int val, int min_v, int max_v);

/* Commercial FPV UI primitives (v0.4) */
void gfx_draw_badge(gfx_t *g, int x, int y, const char *text, bool inverted);
void gfx_draw_context_strip(gfx_t *g, const char *left, const char *right);
void gfx_stick_box(gfx_t *g, int x, int y, int size, int ch_x_us, int ch_y_us, const char *label);
void gfx_horizon(gfx_t *g, int x, int y, int w, int h, int16_t roll_ddeg, int16_t pitch_ddeg);

void gfx_wave_init(gfx_wave_t *w);
void gfx_wave_push(gfx_wave_t *w, int32_t val);
bool gfx_wave_stats(const gfx_wave_t *w, int32_t *out_min, int32_t *out_max);
void gfx_wave_draw(gfx_t *g, const gfx_wave_t *w, int x, int y, int width, int height,
                   int32_t min_v, int32_t max_v, bool auto_scale, const char *unit);

void gfx_draw_modal(gfx_t *g, const char *title, const char *msg, bool yes_selected);
void gfx_draw_toast(gfx_t *g, const char *msg);

/* 5x7 standard typography */
void gfx_draw_char(gfx_t *g, int x, int y, char c, bool fg, bool bg_fill);
void gfx_draw_str(gfx_t *g, int x, int y, const char *s);
void gfx_draw_str_inv(gfx_t *g, int x, int y, const char *s);
void gfx_printf(gfx_t *g, int x, int y, const char *fmt, ...);
void gfx_printf_inv(gfx_t *g, int x, int y, const char *fmt, ...);

/* 7x9 crisp numeric typography for hero readouts (0-9, ., +, -, %, V, S, :, space) */
int  gfx_draw_char_lg(gfx_t *g, int x, int y, char c, bool fg);
void gfx_draw_num_lg(gfx_t *g, int x, int y, const char *s);

#ifdef __cplusplus
}
#endif

#endif /* DUKE_FPV_GFX_H */
