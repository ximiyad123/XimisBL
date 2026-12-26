/* Ximi's Bootloader - small freestanding utility library */
#include "util.h"

void *xmemcpy(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    /* Whole words when possible: framebuffer writes are slow byte by byte. */
    if ((((uintptr_t)d | (uintptr_t)s) & 7) == 0) {
        for (; n >= 8; n -= 8, d += 8, s += 8) *(uint64_t *)d = *(const uint64_t *)s;
    }
    while (n--) *d++ = *s++;
    return dst;
}

void *xmemset(void *dst, int c, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    while (n--) *d++ = (uint8_t)c;
    return dst;
}

void *xmemmove(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    if (d == s || n == 0) return dst;
    if (d < s) {
        while (n--) *d++ = *s++;
    } else {
        d += n;
        s += n;
        while (n--) *--d = *--s;
    }
    return dst;
}

int xmemcmp(const void *a, const void *b, size_t n) {
    const uint8_t *x = (const uint8_t *)a, *y = (const uint8_t *)b;
    for (size_t i = 0; i < n; i++) {
        if (x[i] != y[i]) return (int)x[i] - (int)y[i];
    }
    return 0;
}

size_t xstrlen(const char *s) {
    size_t n = 0;
    while (s[n]) n++;
    return n;
}

int xstrcmp(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return (int)(uint8_t)*a - (int)(uint8_t)*b;
}

int xstrncmp(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; i++) {
        int d = (int)(uint8_t)a[i] - (int)(uint8_t)b[i];
        if (d || !a[i]) return d;
    }
    return 0;
}

int xstrcasecmp(const char *a, const char *b) {
    while (*a && *b) {
        int ca = (uint8_t)*a++, cb = (uint8_t)*b++;
        if (ca >= 'A' && ca <= 'Z') ca += 32;
        if (cb >= 'A' && cb <= 'Z') cb += 32;
        if (ca != cb) return ca - cb;
    }
    int ca = (uint8_t)*a, cb = (uint8_t)*b;
    if (ca >= 'A' && ca <= 'Z') ca += 32;
    if (cb >= 'A' && cb <= 'Z') cb += 32;
    return ca - cb;
}

size_t xstrlcpy(char *dst, const char *src, size_t cap) {
    size_t n = xstrlen(src);
    if (cap) {
        size_t c = n < cap - 1 ? n : cap - 1;
        xmemcpy(dst, src, c);
        dst[c] = '\0';
    }
    return n;
}

size_t xstrlcat(char *dst, const char *src, size_t cap) {
    size_t dl = xstrlen(dst);
    size_t sl = xstrlen(src);
    if (dl < cap) {
        size_t room = cap - dl - 1;
        size_t c = sl < room ? sl : room;
        xmemcpy(dst + dl, src, c);
        dst[dl + c] = '\0';
    }
    return dl + sl;
}

static int is_space(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

char *xtrim(char *s) {
    while (is_space(*s)) s++;
    size_t n = xstrlen(s);
    while (n > 0 && is_space(s[n - 1])) s[--n] = '\0';
    return s;
}

void xstrlower(char *s) {
    for (; *s; s++) if (*s >= 'A' && *s <= 'Z') *s = (char)(*s + 32);
}

void xstrupper(char *s) {
    for (; *s; s++) if (*s >= 'a' && *s <= 'z') *s = (char)(*s - 32);
}

int xstartswith(const char *s, const char *prefix) {
    size_t n = xstrlen(prefix);
    return xstrncmp(s, prefix, n) == 0;
}

int xendswith_ci(const char *s, const char *suffix) {
    size_t n = xstrlen(s), m = xstrlen(suffix);
    if (m > n) return 0;
    return xstrcasecmp(s + n - m, suffix) == 0;
}

const char *xstrstr(const char *haystack, const char *needle) {
    if (!haystack || !needle) return 0;
    if (!*needle) return haystack;
    for (; *haystack; haystack++) {
        const char *h = haystack, *n = needle;
        while (*h && *n && *h == *n) { h++; n++; }
        if (!*n) return haystack;
    }
    return 0;
}

#ifdef XIMI_FREESTANDING
/* The compiler may emit calls to these even with -fno-builtin (for example
 * when copying or zeroing structs), so provide the standard symbols. */
void *memcpy(void *dst, const void *src, size_t n) { return xmemcpy(dst, src, n); }
void *memset(void *dst, int c, size_t n) { return xmemset(dst, c, n); }
void *memmove(void *dst, const void *src, size_t n) { return xmemmove(dst, src, n); }
int memcmp(const void *a, const void *b, size_t n) { return xmemcmp(a, b, n); }
#endif

int xparse_int(const char *s, int *out) {
    if (!s) return 0;
    while (is_space(*s)) s++;
    int neg = 0;
    if (*s == '-' || *s == '+') { neg = (*s == '-'); s++; }
    if (*s < '0' || *s > '9') return 0;
    long long v = 0;
    while (*s >= '0' && *s <= '9') {
        v = v * 10 + (*s - '0');
        if (v > 2147483647LL) return 0;
        s++;
    }
    while (is_space(*s)) s++;
    if (*s) return 0;
    *out = (int)(neg ? -v : v);
    return 1;
}

/* ---- tiny printf ------------------------------------------------------- */

static void fmt_putc(char *buf, size_t cap, size_t *pos, char c) {
    if (*pos + 1 < cap) buf[*pos] = c;
    (*pos)++;
}

static void fmt_pad(char *buf, size_t cap, size_t *pos, char c, int n) {
    while (n-- > 0) fmt_putc(buf, cap, pos, c);
}

static int fmt_uint(char *buf, size_t cap, size_t *pos, uint64_t v,
                    unsigned base, int upper, int width, int zero_pad, int neg) {
    char tmp[32];
    const char *digits = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    int n = 0;
    if (v == 0) tmp[n++] = '0';
    while (v) { tmp[n++] = digits[v % base]; v /= base; }
    int total = n + (neg ? 1 : 0);
    int pad = width > total ? width - total : 0;
    if (pad > 0 && !zero_pad) fmt_pad(buf, cap, pos, ' ', pad);
    if (neg) fmt_putc(buf, cap, pos, '-');
    if (pad > 0 && zero_pad) fmt_pad(buf, cap, pos, '0', pad);
    while (n > 0) fmt_putc(buf, cap, pos, tmp[--n]);
    return total + (zero_pad ? pad : 0);
}

int xvsnprintf(char *buf, size_t cap, const char *fmt, va_list ap) {
    size_t pos = 0;
    if (cap == 0) return 0;
    for (; *fmt; fmt++) {
        if (*fmt != '%') { fmt_putc(buf, cap, &pos, *fmt); continue; }
        fmt++;
        int zero = 0, width = 0, lcount = 0;
        if (*fmt == '0') { zero = 1; fmt++; }
        while (*fmt >= '0' && *fmt <= '9') { width = width * 10 + (*fmt - '0'); fmt++; }
        while (*fmt == 'l' || *fmt == 'z') { lcount++; fmt++; }
        switch (*fmt) {
        case '%':
            fmt_putc(buf, cap, &pos, '%');
            break;
        case 'c': {
            char c = (char)va_arg(ap, int);
            fmt_putc(buf, cap, &pos, c);
            break;
        }
        case 's': {
            const char *s = va_arg(ap, const char *);
            if (!s) s = "(null)";
            int len = (int)xstrlen(s);
            if (width > len) fmt_pad(buf, cap, &pos, ' ', width - len);
            while (*s) fmt_putc(buf, cap, &pos, *s++);
            break;
        }
        case 'd':
        case 'i': {
            int64_t v = (lcount >= 2) ? va_arg(ap, int64_t) : (int64_t)va_arg(ap, int);
            int neg = v < 0;
            uint64_t uv = neg ? (uint64_t)(-v) : (uint64_t)v;
            fmt_uint(buf, cap, &pos, uv, 10, 0, width, zero, neg);
            break;
        }
        case 'u':
        case 'x':
        case 'X': {
            uint64_t v = (lcount >= 2) ? va_arg(ap, uint64_t) : (uint64_t)va_arg(ap, unsigned int);
            unsigned base = (*fmt == 'u') ? 10 : 16;
            fmt_uint(buf, cap, &pos, v, base, *fmt == 'X', width, zero, 0);
            break;
        }
        case 'p': {
            uint64_t v = (uint64_t)(uintptr_t)va_arg(ap, void *);
            fmt_putc(buf, cap, &pos, '0');
            fmt_putc(buf, cap, &pos, 'x');
            fmt_uint(buf, cap, &pos, v, 16, 0, width, zero, 0);
            break;
        }
        default:
            fmt_putc(buf, cap, &pos, '%');
            if (*fmt) fmt_putc(buf, cap, &pos, *fmt);
            break;
        }
    }
    size_t end = pos < cap - 1 ? pos : cap - 1;
    buf[end] = '\0';
    return (int)pos;
}

int xsnprintf(char *buf, size_t cap, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = xvsnprintf(buf, cap, fmt, ap);
    va_end(ap);
    return n;
}

/* ---- UTF-8 / UTF-16 ---------------------------------------------------- */

size_t xutf8_decode(const char *s, uint32_t *cp) {
    const uint8_t *p = (const uint8_t *)s;
    uint8_t c = p[0];
    if (c < 0x80) { *cp = c; return 1; }
    if ((c & 0xE0) == 0xC0 && (p[1] & 0xC0) == 0x80) {
        uint32_t v = ((uint32_t)(c & 0x1F) << 6) | (p[1] & 0x3F);
        if (v >= 0x80) { *cp = v; return 2; }
    } else if ((c & 0xF0) == 0xE0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80) {
        uint32_t v = ((uint32_t)(c & 0x0F) << 12) | ((uint32_t)(p[1] & 0x3F) << 6) | (p[2] & 0x3F);
        if (v >= 0x800) { *cp = v; return 3; }
    } else if ((c & 0xF8) == 0xF0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80 && (p[3] & 0xC0) == 0x80) {
        uint32_t v = ((uint32_t)(c & 0x07) << 18) | ((uint32_t)(p[1] & 0x3F) << 12) |
                     ((uint32_t)(p[2] & 0x3F) << 6) | (p[3] & 0x3F);
        if (v >= 0x10000 && v <= 0x10FFFF) { *cp = v; return 4; }
    }
    *cp = 0xFFFD;
    return 1;
}

size_t xutf8_encode(uint32_t cp, char out[4]) {
    if (cp < 0x80) { out[0] = (char)cp; return 1; }
    if (cp < 0x800) {
        out[0] = (char)(0xC0 | (cp >> 6));
        out[1] = (char)(0x80 | (cp & 0x3F));
        return 2;
    }
    if (cp < 0x10000) {
        out[0] = (char)(0xE0 | (cp >> 12));
        out[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        out[2] = (char)(0x80 | (cp & 0x3F));
        return 3;
    }
    if (cp <= 0x10FFFF) {
        out[0] = (char)(0xF0 | (cp >> 18));
        out[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
        out[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
        out[3] = (char)(0x80 | (cp & 0x3F));
        return 4;
    }
    return 0;
}

void xutf16_to_ascii(char *dst, size_t cap, const uint16_t *src) {
    if (!cap) return;
    size_t i = 0;
    if (src) {
        for (; src[i] && i + 1 < cap; i++) {
            uint16_t c = src[i];
            dst[i] = (c >= 32 && c < 127) ? (char)c : (c == 0x2019 ? '\'' : '?');
        }
    }
    dst[i] = '\0';
}
