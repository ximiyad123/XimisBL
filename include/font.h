/* Ximi's Bootloader - bitmap font descriptors */
#ifndef XIMI_FONT_H
#define XIMI_FONT_H

#include <stdint.h>

typedef struct {
    int16_t x;        /* left bearing from pen position, in design pixels */
    int16_t y;        /* top of glyph relative to top of line box */
    uint16_t w;       /* glyph width in pixels */
    uint16_t h;       /* glyph height in pixels */
    uint16_t advance; /* pen advance in pixels */
    uint32_t offset;  /* offset of 8-bit coverage mask in bitmap[] */
} Glyph;

typedef struct {
    const Glyph *glyphs;
    const uint8_t *bitmap;
    int first;        /* first codepoint (32) */
    int last;         /* last codepoint (126) */
    int ascent;
    int descent;
    int line_height;
} BitmapFont;

#endif /* XIMI_FONT_H */
