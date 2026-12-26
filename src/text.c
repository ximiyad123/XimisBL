/* Ximi's Bootloader - bitmap text rendering helpers */
#include "text.h"
#include "util.h"

void text_normalize(const char *in, char *out, int cap) {
    if (cap <= 0) return;
    int o = 0;
    if (!in) { out[0] = '\0'; return; }
    while (*in && o < cap - 1) {
        uint32_t cp;
        size_t n = xutf8_decode(in, &cp);
        in += n;
        if (cp >= 32 && cp <= 126) {
            out[o++] = (char)cp;
            continue;
        }
        const char *rep = "?";
        char one[2] = {0, 0};
        if (cp == '\n' || cp == '\r' || cp == '\t') rep = " ";
        else if (cp == 0x00A0) rep = " ";
        else if (cp == 0x2018 || cp == 0x2019) rep = "'";
        else if (cp == 0x201C || cp == 0x201D) rep = "\"";
        else if (cp == 0x2013 || cp == 0x2014) rep = "-";
        else if (cp == 0x2022 || cp == 0x00B7) rep = "*";
        else if (cp == 0x2026) rep = "...";
        else if (cp == 0x00D7) rep = "x";
        else if (cp >= 0x00C0 && cp <= 0x00FF) {
            /* Latin-1 letters: keep the base letter where possible. */
            static const char *map = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";
            uint32_t idx = cp - 0x00C0;
            if (idx < xstrlen(map)) {
                one[0] = map[idx];
                rep = (one[0] == 'x' || one[0] == '/') ? "?" : one;
                if (one[0] == 'x' || one[0] == '/') {
                    /* keep as-is: multiplication/division signs map to x and ? */
                    if (idx == 0x38) rep = "x";
                }
            }
        }
        for (const char *r = rep; *r && o < cap - 1; r++) out[o++] = *r;
    }
    out[o] = '\0';
}

static float glyph_alpha(const BitmapFont *font, const Glyph *gl, float tx, float ty, float scale) {
    /* Bilinear sample of the coverage mask at target pixel centre (tx, ty). */
    float sx = (tx + 0.5f) / scale - 0.5f;
    float sy = (ty + 0.5f) / scale - 0.5f;
    int x0 = (int)(sx >= 0 ? sx : sx - 1.0f);
    int y0 = (int)(sy >= 0 ? sy : sy - 1.0f);
    float fx = sx - (float)x0, fy = sy - (float)y0;
    int x1 = x0 + 1, y1 = y0 + 1;
    int w = gl->w, h = gl->h;
    float a00 = 0, a10 = 0, a01 = 0, a11 = 0;
    const uint8_t *bits = font->bitmap + gl->offset;
    if (x0 >= 0 && x0 < w && y0 >= 0 && y0 < h) a00 = bits[y0 * w + x0];
    if (x1 >= 0 && x1 < w && y0 >= 0 && y0 < h) a10 = bits[y0 * w + x1];
    if (x0 >= 0 && x0 < w && y1 >= 0 && y1 < h) a01 = bits[y1 * w + x0];
    if (x1 >= 0 && x1 < w && y1 >= 0 && y1 < h) a11 = bits[y1 * w + x1];
    float a = a00 * (1 - fx) * (1 - fy) + a10 * fx * (1 - fy) +
              a01 * (1 - fx) * fy + a11 * fx * fy;
    return a;
}

static void draw_glyph(Gfx *g, const BitmapFont *font, const Glyph *gl, float px, float py,
                       float scale, uint32_t rgb, uint32_t alpha) {
    if (gl->w == 0 || gl->h == 0 || alpha == 0) return;
    const uint8_t *bits = font->bitmap + gl->offset;
    if (scale > 0.985f && scale < 1.015f) {
        int ox = (int)(px + 0.5f), oy = (int)(py + 0.5f);
        for (int y = 0; y < (int)gl->h; y++) {
            for (int x = 0; x < (int)gl->w; x++) {
                uint8_t cov = bits[y * gl->w + x];
                if (!cov) continue;
                uint32_t a = ((uint32_t)cov * alpha + 127) / 255;
                gfx_blend_px(g, ox + x, oy + y, rgb, a);
            }
        }
        return;
    }
    int tw = (int)((float)gl->w * scale + 0.999f);
    int th = (int)((float)gl->h * scale + 0.999f);
    int ox = (int)(px >= 0 ? px + 0.5f : px - 0.5f);
    int oy = (int)(py >= 0 ? py + 0.5f : py - 0.5f);
    for (int y = 0; y < th; y++) {
        int pyi = oy + y;
        if (pyi < g->clip_y0 || pyi >= g->clip_y1) continue;
        for (int x = 0; x < tw; x++) {
            int pxi = ox + x;
            if (pxi < g->clip_x0 || pxi >= g->clip_x1) continue;
            float cov = glyph_alpha(font, gl, (float)x, (float)y, scale);
            if (cov <= 0.01f) continue;
            uint32_t a = (uint32_t)(cov * ((float)alpha / 255.0f) + 0.5f);
            if (a == 0) continue;
            gfx_blend_px(g, pxi, pyi, rgb, a);
        }
    }
}

static float norm_width_ascii(const BitmapFont *font, const char *ascii, float scale, float tracking) {
    float w = 0;
    int count = 0;
    for (const char *p = ascii; *p; p++) {
        int cp = (unsigned char)*p;
        if (cp < font->first || cp > font->last) continue;
        const Glyph *gl = &font->glyphs[cp - font->first];
        w += (float)gl->advance * scale;
        count++;
    }
    if (count > 1) w += tracking * scale * (float)(count - 1);
    return w;
}

float text_width(const BitmapFont *font, const char *text, float scale, float tracking) {
    char norm[768];
    text_normalize(text, norm, (int)sizeof(norm));
    return norm_width_ascii(font, norm, scale, tracking);
}

static float draw_ascii(Gfx *g, const BitmapFont *font, float x, float y, const char *ascii,
                        float scale, uint32_t rgb, uint32_t alpha, float tracking, int *count_out) {
    float pen = x;
    int count = 0;
    for (const char *p = ascii; *p; p++) {
        int cp = (unsigned char)*p;
        if (cp < font->first || cp > font->last) continue;
        const Glyph *gl = &font->glyphs[cp - font->first];
        float px = pen + (float)gl->x * scale;
        float py = y + (float)gl->y * scale;
        draw_glyph(g, font, gl, px, py, scale, rgb, alpha);
        pen += ((float)gl->advance + tracking) * scale;
        count++;
    }
    if (count_out) *count_out = count;
    return pen - x;
}

float text_draw(Gfx *g, const BitmapFont *font, float x, float y, const char *text,
                float scale, uint32_t rgb, uint32_t alpha, float tracking) {
    char norm[768];
    text_normalize(text, norm, (int)sizeof(norm));
    return draw_ascii(g, font, x, y, norm, scale, rgb, alpha, tracking, 0);
}

float text_draw_centered(Gfx *g, const BitmapFont *font, float cx, float y, const char *text,
                         float scale, uint32_t rgb, uint32_t alpha, float tracking) {
    float w = text_width(font, text, scale, tracking);
    return text_draw(g, font, cx - w * 0.5f, y, text, scale, rgb, alpha, tracking);
}

float text_draw_right(Gfx *g, const BitmapFont *font, float right_x, float y, const char *text,
                      float scale, uint32_t rgb, uint32_t alpha, float tracking) {
    float w = text_width(font, text, scale, tracking);
    return text_draw(g, font, right_x - w, y, text, scale, rgb, alpha, tracking);
}

static float draw_ascii_truncated(Gfx *g, const BitmapFont *font, float x, float y, float max_w,
                                  const char *ascii, float scale, uint32_t rgb, uint32_t alpha,
                                  float tracking) {
    if (norm_width_ascii(font, ascii, scale, tracking) <= max_w + 0.01f) {
        return draw_ascii(g, font, x, y, ascii, scale, rgb, alpha, tracking, 0);
    }
    const float ell_w = norm_width_ascii(font, "...", scale, tracking);
    if (max_w <= ell_w) {
        return draw_ascii(g, font, x, y, "...", scale, rgb, alpha, tracking, 0);
    }
    float budget = max_w - ell_w;
    float pen = x, used = 0;
    int count = 0;
    for (const char *p = ascii; *p; p++) {
        int cp = (unsigned char)*p;
        if (cp < font->first || cp > font->last) continue;
        const Glyph *gl = &font->glyphs[cp - font->first];
        float adv = ((float)gl->advance + tracking) * scale;
        float need = adv + tracking * scale; /* conservative (tracking before dots) */
        if (used + adv > budget + 0.01f) break;
        (void)need;
        draw_glyph(g, font, gl, pen + (float)gl->x * scale, y + (float)gl->y * scale, scale, rgb, alpha);
        pen += adv;
        used += adv;
        count++;
    }
    (void)count;
    /* Draw ellipsis without trailing tracking before the first dot. */
    float ew = draw_ascii(g, font, pen, y, "...", scale, rgb, alpha, tracking, 0);
    return (pen - x) + ew;
}

float text_draw_truncated(Gfx *g, const BitmapFont *font, float x, float y, float max_width,
                          const char *text, float scale, uint32_t rgb, uint32_t alpha,
                          float tracking) {
    char norm[768];
    text_normalize(text, norm, (int)sizeof(norm));
    return draw_ascii_truncated(g, font, x, y, max_width, norm, scale, rgb, alpha, tracking);
}

/* ---- word wrapping ----------------------------------------------------- */

static int wrap_ascii(const BitmapFont *font, const char *ascii, float scale, float max_w,
                      float tracking, int *break_idx, int max_breaks, float *line_widths) {
    int lines = 0;
    int len = (int)xstrlen(ascii);
    int start = 0;
    if (len == 0) {
        if (break_idx && max_breaks > 0) break_idx[0] = 0;
        if (line_widths) line_widths[0] = 0;
        return 1;
    }
    while (start < len) {
        float w = 0;
        int last_space = -1;
        int end = start;
        int count = 0;
        while (end < len) {
            int cp = (unsigned char)ascii[end];
            if (cp < font->first || cp > font->last) { end++; continue; }
            const Glyph *gl = &font->glyphs[cp - font->first];
            float adv = (float)gl->advance * scale + (count > 0 ? tracking * scale : 0.0f);
            if (w + adv > max_w + 0.01f && end > start) break;
            w += adv;
            if (ascii[end] == ' ') last_space = end;
            end++;
            count++;
        }
        if (end < len && last_space > start) {
            end = last_space;
        }
        if (break_idx && lines < max_breaks) break_idx[lines] = end;
        if (line_widths && lines < max_breaks) line_widths[lines] = w;
        lines++;
        start = end;
        while (start < len && ascii[start] == ' ') start++;
        if (break_idx && lines >= max_breaks) break;
    }
    return lines;
}

int text_wrap_count(const BitmapFont *font, const char *text, float scale, float max_width,
                    float tracking) {
    char norm[1024];
    text_normalize(text, norm, (int)sizeof(norm));
    float lw[256];
    int breaks[256];
    return wrap_ascii(font, norm, scale, max_width, tracking, breaks, 256, lw);
}

float text_draw_wrapped(Gfx *g, const BitmapFont *font, float x, float y, float max_width,
                        const char *text, float scale, uint32_t rgb, uint32_t alpha,
                        float tracking, float line_advance, int max_lines) {
    char norm[1024];
    text_normalize(text, norm, (int)sizeof(norm));
    int breaks[256];
    float lw[256];
    int all = wrap_ascii(font, norm, scale, max_width, tracking, breaks, 256, lw);
    int total = max_lines > 0 && all > max_lines ? max_lines : all;
    int text_len = (int)xstrlen(norm);
    int start = 0;
    for (int i = 0; i < total; i++) {
        int end = breaks[i];
        char line[1024];
        int n = end - start;
        if (n > (int)sizeof(line) - 4) n = (int)sizeof(line) - 4;
        xmemcpy(line, norm + start, (size_t)n);
        line[n] = '\0';
        while (n > 0 && line[n - 1] == ' ') line[--n] = '\0';
        if (i == total - 1 && all > total) {
            draw_ascii_truncated(g, font, x, y + (float)i * line_advance, max_width, line, scale,
                                 rgb, alpha, tracking);
        } else {
            draw_ascii(g, font, x, y + (float)i * line_advance, line, scale, rgb, alpha, tracking, 0);
        }
        start = end;
        while (start < text_len && norm[start] == ' ') start++;
    }
    return (float)total * line_advance;
}
