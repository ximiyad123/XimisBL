/* Ximi's Bootloader - 2D software rasterizer (canonical 0x00RRGGBB pixels) */
#ifndef XIMI_GFX_H
#define XIMI_GFX_H

#include <stdint.h>

typedef struct {
    int x, y, w, h;
} XRect;

typedef struct {
    float x, y;
} XPoint;

typedef struct {
    int width;
    int height;
    int stride;
    uint32_t *px;
    int clip_x0, clip_y0, clip_x1, clip_y1;
} Gfx;

#define XRGB(r, g, b) (((uint32_t)(r) << 16) | ((uint32_t)(g) << 8) | (uint32_t)(b))

void gfx_init(Gfx *g, int width, int height, uint32_t *pixels);
void gfx_clear(Gfx *g, uint32_t rgb);
XRect gfx_get_clip(const Gfx *g);
void gfx_set_clip(Gfx *g, int x, int y, int w, int h);
void gfx_reset_clip(Gfx *g);

static inline void gfx_blend_px(Gfx *g, int x, int y, uint32_t rgb, uint32_t alpha) {
    if (alpha == 0 || x < g->clip_x0 || x >= g->clip_x1 ||
        y < g->clip_y0 || y >= g->clip_y1) return;
    uint32_t *p = &g->px[y * g->stride + x];
    if (alpha >= 255) {
        *p = rgb & 0xFFFFFFu;
        return;
    }
    uint32_t d = *p;
    uint32_t ia = 255 - alpha;
    uint32_t r = ((((rgb >> 16) & 255) * alpha + ((d >> 16) & 255) * ia + 127) / 255);
    uint32_t gg = ((((rgb >> 8) & 255) * alpha + ((d >> 8) & 255) * ia + 127) / 255);
    uint32_t b = (((rgb & 255) * alpha + (d & 255) * ia + 127) / 255);
    *p = (r << 16) | (gg << 8) | b;
}

void gfx_fill(Gfx *g, float x, float y, float w, float h, uint32_t rgb, uint32_t alpha);
void gfx_fill_vgrad(Gfx *g, float x, float y, float w, float h,
                    uint32_t top, uint32_t bottom, uint32_t alpha);
void gfx_fill_round(Gfx *g, float x, float y, float w, float h, float radius,
                    uint32_t rgb, uint32_t alpha);
void gfx_stroke_round(Gfx *g, float x, float y, float w, float h, float radius,
                      float thickness, uint32_t rgb, uint32_t alpha);
void gfx_circle(Gfx *g, float cx, float cy, float radius, uint32_t rgb, uint32_t alpha);
void gfx_ring(Gfx *g, float cx, float cy, float radius, float thickness,
              uint32_t rgb, uint32_t alpha);
void gfx_capsule(Gfx *g, float x0, float y0, float x1, float y1, float thickness,
                 uint32_t rgb, uint32_t alpha);

static inline uint32_t xlerp_rgb(uint32_t a, uint32_t b, float t) {
    if (t <= 0.0f) return a;
    if (t >= 1.0f) return b;
    uint32_t ar = (a >> 16) & 255, ag = (a >> 8) & 255, ab = a & 255;
    uint32_t br = (b >> 16) & 255, bg = (b >> 8) & 255, bb = b & 255;
    uint32_t r = (uint32_t)((float)ar + ((float)br - (float)ar) * t + 0.5f);
    uint32_t g = (uint32_t)((float)ag + ((float)bg - (float)ag) * t + 0.5f);
    uint32_t bl = (uint32_t)((float)ab + ((float)bb - (float)ab) * t + 0.5f);
    return (r << 16) | (g << 8) | bl;
}

#endif /* XIMI_GFX_H */
