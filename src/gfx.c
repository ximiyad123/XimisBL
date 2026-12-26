/* Ximi's Bootloader - 2D software rasterizer */
#include "gfx.h"
#include "util.h"

static float fabsf_(float v) { return v < 0 ? -v : v; }
static float fminf_(float a, float b) { return a < b ? a : b; }
static float fmaxf_(float a, float b) { return a > b ? a : b; }
static float clampf_(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

void gfx_init(Gfx *g, int width, int height, uint32_t *pixels) {
    g->width = width;
    g->height = height;
    g->stride = width;
    g->px = pixels;
    g->clip_x0 = 0;
    g->clip_y0 = 0;
    g->clip_x1 = width;
    g->clip_y1 = height;
}

void gfx_clear(Gfx *g, uint32_t rgb) {
    if (!g->px) return;
    rgb &= 0xFFFFFFu;
    uint32_t *row = g->px;
    for (int y = 0; y < g->height; y++) {
        for (int x = 0; x < g->width; x++) row[x] = rgb;
        row += g->stride;
    }
}

XRect gfx_get_clip(const Gfx *g) {
    XRect r = {g->clip_x0, g->clip_y0, g->clip_x1 - g->clip_x0, g->clip_y1 - g->clip_y0};
    return r;
}

void gfx_set_clip(Gfx *g, int x, int y, int w, int h) {
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = x + w > g->width ? g->width : x + w;
    int y1 = y + h > g->height ? g->height : y + h;
    if (x1 < x0) x1 = x0;
    if (y1 < y0) y1 = y0;
    g->clip_x0 = x0;
    g->clip_y0 = y0;
    g->clip_x1 = x1;
    g->clip_y1 = y1;
}

void gfx_reset_clip(Gfx *g) {
    g->clip_x0 = 0;
    g->clip_y0 = 0;
    g->clip_x1 = g->width;
    g->clip_y1 = g->height;
}

static int iround(float v) {
    return (int)(v >= 0 ? v + 0.5f : v - 0.5f);
}

void gfx_fill(Gfx *g, float x, float y, float w, float h, uint32_t rgb, uint32_t alpha) {
    if (w <= 0 || h <= 0 || alpha == 0) return;
    int x0 = iround(x), y0 = iround(y), x1 = iround(x + w), y1 = iround(y + h);
    if (x0 < g->clip_x0) x0 = g->clip_x0;
    if (y0 < g->clip_y0) y0 = g->clip_y0;
    if (x1 > g->clip_x1) x1 = g->clip_x1;
    if (y1 > g->clip_y1) y1 = g->clip_y1;
    for (int py = y0; py < y1; py++) {
        uint32_t *p = &g->px[py * g->stride + x0];
        if (alpha >= 255) {
            for (int px = x0; px < x1; px++) *p++ = rgb & 0xFFFFFFu;
        } else {
            for (int px = x0; px < x1; px++, p++) {
                uint32_t d = *p, ia = 255 - alpha;
                uint32_t r = ((((rgb >> 16) & 255) * alpha + ((d >> 16) & 255) * ia + 127) / 255);
                uint32_t gg = ((((rgb >> 8) & 255) * alpha + ((d >> 8) & 255) * ia + 127) / 255);
                uint32_t b = (((rgb & 255) * alpha + (d & 255) * ia + 127) / 255);
                *p = (r << 16) | (gg << 8) | b;
            }
        }
    }
}

void gfx_fill_vgrad(Gfx *g, float x, float y, float w, float h,
                    uint32_t top, uint32_t bottom, uint32_t alpha) {
    if (w <= 0 || h <= 0 || alpha == 0) return;
    int iy = iround(y);
    int x0 = iround(x), y0 = iy, x1 = iround(x + w), y1 = iround(y + h);
    if (y0 < 0) y0 = 0;
    if (y1 > g->height) y1 = g->height;
    if (x0 < 0) x0 = 0;
    if (x1 > g->width) x1 = g->width;
    if (x0 >= x1) return;
    float denom = h > 1.0f ? h - 1.0f : 1.0f;
    if (alpha >= 255) {
        for (int py = y0; py < y1; py++) {
            uint32_t rgb = xlerp_rgb(top, bottom, (float)(py - iy) / denom) & 0xFFFFFFu;
            uint32_t *p = &g->px[py * g->stride + x0];
            for (int px = x0; px < x1; px++) *p++ = rgb;
        }
    } else {
        for (int py = y0; py < y1; py++) {
            uint32_t rgb = xlerp_rgb(top, bottom, (float)(py - iy) / denom);
            for (int px = x0; px < x1; px++) gfx_blend_px(g, px, py, rgb, alpha);
        }
    }
}

static float round_box_sdf(float px, float py, float x, float y, float w, float h, float r) {
    float hx = w * 0.5f, hy = h * 0.5f;
    if (r < 0) r = 0;
    if (r > hx) r = hx;
    if (r > hy) r = hy;
    float cx = x + hx, cy = y + hy;
    float qx = fabsf_(px - cx) - hx + r;
    float qy = fabsf_(py - cy) - hy + r;
    float ax = qx > 0 ? qx : 0, ay = qy > 0 ? qy : 0;
    float m = qx > qy ? qx : qy;
    if (m > 0) m = 0;
    return m + __builtin_sqrtf(ax * ax + ay * ay) - r;
}

/* Fast opaque/translated rectangle fill on integer pixel bounds. */
static void fill_ints(Gfx *g, int x0, int y0, int x1, int y1, uint32_t rgb, uint32_t alpha) {
    if (x0 < g->clip_x0) x0 = g->clip_x0;
    if (y0 < g->clip_y0) y0 = g->clip_y0;
    if (x1 > g->clip_x1) x1 = g->clip_x1;
    if (y1 > g->clip_y1) y1 = g->clip_y1;
    if (x0 >= x1 || y0 >= y1) return;
    if (alpha >= 255) {
        rgb &= 0xFFFFFFu;
        for (int py = y0; py < y1; py++) {
            uint32_t *p = &g->px[py * g->stride + x0];
            for (int px = x0; px < x1; px++) *p++ = rgb;
        }
        return;
    }
    for (int py = y0; py < y1; py++) {
        for (int px = x0; px < x1; px++) gfx_blend_px(g, px, py, rgb, alpha);
    }
}

void gfx_fill_round(Gfx *g, float x, float y, float w, float h, float radius,
                    uint32_t rgb, uint32_t alpha) {
    if (w <= 0 || h <= 0 || alpha == 0) return;
    if (radius <= 0.5f) { gfx_fill(g, x, y, w, h, rgb, alpha); return; }
    int ix0 = iround(x), iy0 = iround(y), ix1 = iround(x + w), iy1 = iround(y + h);
    int ri = (int)(radius);
    if ((float)ri < radius) ri++;
    if (ri > (ix1 - ix0) / 2) ri = (ix1 - ix0) / 2;
    if (ri > (iy1 - iy0) / 2) ri = (iy1 - iy0) / 2;
    if (ri <= 0 || (ix1 - ix0) < 2 * ri || (iy1 - iy0) < 2 * ri) {
        int x0 = ix0 - 1, y0 = iy0 - 1, x1 = ix1 + 1, y1 = iy1 + 1;
        if (x0 < g->clip_x0) x0 = g->clip_x0;
        if (y0 < g->clip_y0) y0 = g->clip_y0;
        if (x1 > g->clip_x1) x1 = g->clip_x1;
        if (y1 > g->clip_y1) y1 = g->clip_y1;
        for (int py = y0; py < y1; py++) {
            for (int px = x0; px < x1; px++) {
                float d = round_box_sdf(px + 0.5f, py + 0.5f, x, y, w, h, radius);
                float cov = clampf_(0.5f - d, 0.0f, 1.0f);
                if (cov <= 0.0f) continue;
                gfx_blend_px(g, px, py, rgb, (uint32_t)(cov * (float)alpha + 0.5f));
            }
        }
        return;
    }
    /* Solid interior strips (fully covered, no anti-aliasing needed). */
    fill_ints(g, ix0 + ri, iy0, ix1 - ri, iy0 + ri, rgb, alpha);
    fill_ints(g, ix0 + ri, iy1 - ri, ix1 - ri, iy1, rgb, alpha);
    fill_ints(g, ix0, iy0 + ri, ix1, iy1 - ri, rgb, alpha);

    /* Four corner squares evaluated with the signed-distance field. */
    static const int cx[4] = {0, 1, 0, 1};
    static const int cy[4] = {0, 0, 1, 1};
    for (int k = 0; k < 4; k++) {
        int bx0 = cx[k] ? ix1 - ri : ix0;
        int bx1 = bx0 + ri;
        int by0 = cy[k] ? iy1 - ri : iy0;
        int by1 = by0 + ri;
        if (bx0 < g->clip_x0) bx0 = g->clip_x0;
        if (by0 < g->clip_y0) by0 = g->clip_y0;
        if (bx1 > g->clip_x1) bx1 = g->clip_x1;
        if (by1 > g->clip_y1) by1 = g->clip_y1;
        for (int py = by0; py < by1; py++) {
            for (int px = bx0; px < bx1; px++) {
                float d = round_box_sdf(px + 0.5f, py + 0.5f, x, y, w, h, radius);
                float cov = clampf_(0.5f - d, 0.0f, 1.0f);
                if (cov <= 0.0f) continue;
                gfx_blend_px(g, px, py, rgb, (uint32_t)(cov * (float)alpha + 0.5f));
            }
        }
    }
}

void gfx_stroke_round(Gfx *g, float x, float y, float w, float h, float radius,
                      float thickness, uint32_t rgb, uint32_t alpha) {
    if (w <= 0 || h <= 0 || thickness <= 0 || alpha == 0) return;
    int ix0 = iround(x), iy0 = iround(y), ix1 = iround(x + w), iy1 = iround(y + h);
    float half = thickness * 0.5f;
    float eff_r = radius;
    if (eff_r < 0) eff_r = 0;
    if (eff_r > w * 0.5f) eff_r = w * 0.5f;
    if (eff_r > h * 0.5f) eff_r = h * 0.5f;
    int band = (int)(eff_r + thickness) + 2;
    /* Large radius / thick stroke: fall back to scanning the whole box. */
    if (band > 90 || band * 2 >= (ix1 - ix0) || band * 2 >= (iy1 - iy0)) {
        int bx0 = ix0 - 1, by0 = iy0 - 1, bx1 = ix1 + 2, by1 = iy1 + 2;
        if (bx0 < g->clip_x0) bx0 = g->clip_x0;
        if (by0 < g->clip_y0) by0 = g->clip_y0;
        if (bx1 > g->clip_x1) bx1 = g->clip_x1;
        if (by1 > g->clip_y1) by1 = g->clip_y1;
        for (int py = by0; py < by1; py++) {
            for (int px = bx0; px < bx1; px++) {
                float d = round_box_sdf(px + 0.5f, py + 0.5f, x, y, w, h, eff_r);
                float cov = clampf_(half + 0.5f - fabsf_(d + half), 0.0f, 1.0f);
                if (cov <= 0.0f) continue;
                gfx_blend_px(g, px, py, rgb, (uint32_t)(cov * (float)alpha + 0.5f));
            }
        }
        return;
    }
    /* Only the border bands plus corner squares can contain stroke pixels. */
    int tx0 = ix0 - 1, tx1 = ix1 + 2;
    int ty0 = iy0 - 1, ty1 = iy1 + 2;
    for (int pass = 0; pass < 4; pass++) {
        int bx0, by0, bx1, by1;
        if (pass == 0) { bx0 = tx0; bx1 = tx1; by0 = ty0; by1 = iy0 + band + 1; }
        else if (pass == 1) { bx0 = tx0; bx1 = tx1; by0 = iy1 - band - 1; by1 = ty1; }
        else if (pass == 2) { bx0 = tx0; bx1 = ix0 + band + 1; by0 = iy0 + band + 1; by1 = iy1 - band - 1; }
        else { bx0 = ix1 - band - 1; bx1 = tx1; by0 = iy0 + band + 1; by1 = iy1 - band - 1; }
        if (bx0 < g->clip_x0) bx0 = g->clip_x0;
        if (by0 < g->clip_y0) by0 = g->clip_y0;
        if (bx1 > g->clip_x1) bx1 = g->clip_x1;
        if (by1 > g->clip_y1) by1 = g->clip_y1;
        for (int py = by0; py < by1; py++) {
            for (int px = bx0; px < bx1; px++) {
                float d = round_box_sdf(px + 0.5f, py + 0.5f, x, y, w, h, eff_r);
                float cov = clampf_(half + 0.5f - fabsf_(d + half), 0.0f, 1.0f);
                if (cov <= 0.0f) continue;
                gfx_blend_px(g, px, py, rgb, (uint32_t)(cov * (float)alpha + 0.5f));
            }
        }
    }
}

void gfx_circle(Gfx *g, float cx, float cy, float radius, uint32_t rgb, uint32_t alpha) {
    if (radius <= 0 || alpha == 0) return;
    int x0 = (int)(cx - radius) - 1, y0 = (int)(cy - radius) - 1;
    int x1 = (int)(cx + radius) + 2, y1 = (int)(cy + radius) + 2;
    if (x0 < g->clip_x0) x0 = g->clip_x0;
    if (y0 < g->clip_y0) y0 = g->clip_y0;
    if (x1 > g->clip_x1) x1 = g->clip_x1;
    if (y1 > g->clip_y1) y1 = g->clip_y1;
    for (int py = y0; py < y1; py++) {
        for (int px = x0; px < x1; px++) {
            float dx = px + 0.5f - cx, dy = py + 0.5f - cy;
            float d = __builtin_sqrtf(dx * dx + dy * dy) - radius;
            float cov = clampf_(0.5f - d, 0.0f, 1.0f);
            if (cov <= 0.0f) continue;
            gfx_blend_px(g, px, py, rgb, (uint32_t)(cov * (float)alpha + 0.5f));
        }
    }
}

void gfx_ring(Gfx *g, float cx, float cy, float radius, float thickness,
              uint32_t rgb, uint32_t alpha) {
    if (radius <= 0 || thickness <= 0 || alpha == 0) return;
    float outer = radius + thickness * 0.5f;
    int x0 = (int)(cx - outer) - 1, y0 = (int)(cy - outer) - 1;
    int x1 = (int)(cx + outer) + 2, y1 = (int)(cy + outer) + 2;
    if (x0 < g->clip_x0) x0 = g->clip_x0;
    if (y0 < g->clip_y0) y0 = g->clip_y0;
    if (x1 > g->clip_x1) x1 = g->clip_x1;
    if (y1 > g->clip_y1) y1 = g->clip_y1;
    float half = thickness * 0.5f;
    for (int py = y0; py < y1; py++) {
        for (int px = x0; px < x1; px++) {
            float dx = px + 0.5f - cx, dy = py + 0.5f - cy;
            float d = fabsf_(__builtin_sqrtf(dx * dx + dy * dy) - radius) - half;
            float cov = clampf_(0.5f - d, 0.0f, 1.0f);
            if (cov <= 0.0f) continue;
            gfx_blend_px(g, px, py, rgb, (uint32_t)(cov * (float)alpha + 0.5f));
        }
    }
}

void gfx_capsule(Gfx *g, float x0, float y0, float x1, float y1, float thickness,
                 uint32_t rgb, uint32_t alpha) {
    if (thickness <= 0 || alpha == 0) return;
    float r = thickness * 0.5f;
    float minx = (x0 < x1 ? x0 : x1) - r - 1, maxx = (x0 > x1 ? x0 : x1) + r + 2;
    float miny = (y0 < y1 ? y0 : y1) - r - 1, maxy = (y0 > y1 ? y0 : y1) + r + 2;
    int ix0 = (int)minx, iy0 = (int)miny, ix1 = (int)maxx + 1, iy1 = (int)maxy + 1;
    if (ix0 < g->clip_x0) ix0 = g->clip_x0;
    if (iy0 < g->clip_y0) iy0 = g->clip_y0;
    if (ix1 > g->clip_x1) ix1 = g->clip_x1;
    if (iy1 > g->clip_y1) iy1 = g->clip_y1;
    float vx = x1 - x0, vy = y1 - y0;
    float len2 = vx * vx + vy * vy;
    for (int py = iy0; py < iy1; py++) {
        for (int px = ix0; px < ix1; px++) {
            float wx = px + 0.5f - x0, wy = py + 0.5f - y0;
            float t = len2 > 0.0001f ? clampf_((wx * vx + wy * vy) / len2, 0.0f, 1.0f) : 0.0f;
            float dx = wx - t * vx, dy = wy - t * vy;
            float d = __builtin_sqrtf(dx * dx + dy * dy) - r;
            float cov = clampf_(0.5f - d, 0.0f, 1.0f);
            if (cov <= 0.0f) continue;
            gfx_blend_px(g, px, py, rgb, (uint32_t)(cov * (float)alpha + 0.5f));
        }
    }
}
