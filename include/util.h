/* Ximi's Bootloader - small freestanding utility library */
#ifndef XIMI_UTIL_H
#define XIMI_UTIL_H

#include <stddef.h>
#include <stdint.h>
#include <stdarg.h>

void *xmemcpy(void *dst, const void *src, size_t n);
void *xmemset(void *dst, int c, size_t n);
void *xmemmove(void *dst, const void *src, size_t n);
int xmemcmp(const void *a, const void *b, size_t n);

size_t xstrlen(const char *s);
int xstrcmp(const char *a, const char *b);
int xstrcasecmp(const char *a, const char *b);
int xstrncmp(const char *a, const char *b, size_t n);
size_t xstrlcpy(char *dst, const char *src, size_t cap);
size_t xstrlcat(char *dst, const char *src, size_t cap);
char *xtrim(char *s);
void xstrlower(char *s);
void xstrupper(char *s);
int xstartswith(const char *s, const char *prefix);
int xendswith_ci(const char *s, const char *suffix);
const char *xstrstr(const char *haystack, const char *needle);
int xparse_int(const char *s, int *out);

int xvsnprintf(char *buf, size_t cap, const char *fmt, va_list ap);
int xsnprintf(char *buf, size_t cap, const char *fmt, ...);

/* Decode one UTF-8 code point. Returns bytes consumed (>= 1). */
size_t xutf8_decode(const char *s, uint32_t *cp);
/* Encode a code point as UTF-8. Returns bytes written (0 if invalid). */
size_t xutf8_encode(uint32_t cp, char out[4]);
/* Convert UTF-16 (UCS-2) firmware string to printable ASCII. */
void xutf16_to_ascii(char *dst, size_t cap, const uint16_t *src);

#endif /* XIMI_UTIL_H */
