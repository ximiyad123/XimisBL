/* Ximi's Bootloader - bitmap text rendering helpers */
#ifndef XIMI_TEXT_H
#define XIMI_TEXT_H

#include "font.h"
#include "gfx.h"

/* Convert arbitrary UTF-8 into the ASCII subset covered by the embedded fonts.
 * Common typographic punctuation is mapped to sensible ASCII equivalents. */
void text_normalize(const char *in, char *out, int cap);

float text_width(const BitmapFont *font, const char *text, float scale, float tracking);
float text_draw(Gfx *g, const BitmapFont *font, float x, float y, const char *text,
                float scale, uint32_t rgb, uint32_t alpha, float tracking);
float text_draw_centered(Gfx *g, const BitmapFont *font, float cx, float y, const char *text,
                         float scale, uint32_t rgb, uint32_t alpha, float tracking);
float text_draw_right(Gfx *g, const BitmapFont *font, float right_x, float y, const char *text,
                      float scale, uint32_t rgb, uint32_t alpha, float tracking);
/* Draws at most max_width pixels; appends "..." when truncated. */
float text_draw_truncated(Gfx *g, const BitmapFont *font, float x, float y, float max_width,
                          const char *text, float scale, uint32_t rgb, uint32_t alpha,
                          float tracking);
/* Word wrapping. Returns height consumed in pixels. */
int text_wrap_count(const BitmapFont *font, const char *text, float scale, float max_width,
                    float tracking);
float text_draw_wrapped(Gfx *g, const BitmapFont *font, float x, float y, float max_width,
                        const char *text, float scale, uint32_t rgb, uint32_t alpha,
                        float tracking, float line_advance, int max_lines);

#endif /* XIMI_TEXT_H */
