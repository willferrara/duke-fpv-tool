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

void gfx_clear(gfx_t *g);
void gfx_set_pixel(gfx_t *g, int x, int y, bool on);
bool gfx_get_pixel(const gfx_t *g, int x, int y);
void gfx_hline(gfx_t *g, int x, int y, int w, bool on);
void gfx_vline(gfx_t *g, int x, int y, int h, bool on);
void gfx_line(gfx_t *g, int x0, int y0, int x1, int y1, bool on);
void gfx_rect(gfx_t *g, int x, int y, int w, int h, bool on);
void gfx_fill_rect(gfx_t *g, int x, int y, int w, int h, bool on);
void gfx_progress_bar(gfx_t *g, int x, int y, int w, int h, int pct);
void gfx_bar_graph(gfx_t *g, int x, int y, int w, int h, int val, int min_v, int max_v);

void gfx_draw_char(gfx_t *g, int x, int y, char c, bool fg, bool bg_fill);
void gfx_draw_str(gfx_t *g, int x, int y, const char *s);
void gfx_draw_str_inv(gfx_t *g, int x, int y, const char *s);
void gfx_printf(gfx_t *g, int x, int y, const char *fmt, ...);
void gfx_printf_inv(gfx_t *g, int x, int y, const char *fmt, ...);

#ifdef __cplusplus
}
#endif

#endif /* DUKE_FPV_GFX_H */
