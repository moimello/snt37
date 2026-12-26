/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments
 * Changed for SNT37 (2026-12-26): memset and memcpy a word at a time, memmove (the app; the update loader's as before) */
/* The few libc routines the compiler may call implicitly (struct copies,
 * zeroing). Freestanding: no other libc. */
#ifdef FELUCCA_LOADER
void *memset(void *d, int c, unsigned n)
{
    unsigned char *p = d;
    while (n--)
        *p++ = (unsigned char)c;
    return d;
}

void *memcpy(void *d, const void *s, unsigned n)
{
    unsigned char *p = d;
    const unsigned char *q = s;
    while (n--)
        *p++ = *q++;
    return d;
}
#else
typedef uint32_t __attribute__((may_alias)) lc_word;
void *memset(void *d, int c, unsigned n)
{
    unsigned char *p = d;
    lc_word *w;
    uint32_t v = (uint32_t)(c & 0xFF) * 0x01010101u;
    for (; n && ((uintptr_t)p & 3u); n--)
        *p++ = (unsigned char)c;
    for (w = (lc_word *)p; n >= 16u; n -= 16u, w += 4) {
        w[0] = v;
        w[1] = v;
        w[2] = v;
        w[3] = v;
    }
    for (p = (unsigned char *)w; n; n--)
        *p++ = (unsigned char)c;
    return d;
}

void *memcpy(void *d, const void *s, unsigned n)
{
    unsigned char *p = d;
    const unsigned char *q = s;
    if (!(((uintptr_t)p | (uintptr_t)q) & 3u)) {
        lc_word *w = (lc_word *)p;
        const lc_word *r = (const lc_word *)q;
        for (; n >= 16u; n -= 16u, w += 4, r += 4) {
            uint32_t a = r[0], b = r[1], e = r[2], f = r[3];
            w[0] = a;
            w[1] = b;
            w[2] = e;
            w[3] = f;
        }
        p = (unsigned char *)w;
        q = (const unsigned char *)r;
    }
    while (n--)
        *p++ = *q++;
    return d;
}

void *memmove(void *d, const void *s, unsigned n)
{
    unsigned char *p = d;
    const unsigned char *q = s;
    if (p < q)
        while (n--)
            *p++ = *q++;
    else
        while (n--)
            p[n] = q[n];
    return d;
}
#endif

int memcmp(const void *a, const void *b, unsigned n)
{
    const unsigned char *p = a, *q = b;
    for (; n; n--, p++, q++)
        if (*p != *q)
            return *p - *q;
    return 0;
}

static int str_eq(const char *a, const char *b)
{
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
}

static unsigned str_len(const char *s)
{
    unsigned n = 0;
    while (s[n])
        n++;
    return n;
}

static void str_cpy(char *d, const char *s, unsigned max)
{
    unsigned i = 0;
    while (s[i] && i + 1 < max) {
        d[i] = s[i];
        i++;
    }
    d[i] = 0;
}

/* decimal with an optional fixed point: fmt_fix(buf, -63, 1) -> "-6.3" */
static void fmt_fix(char *b, int32_t v, int decimals)
{
    char t[12];
    int n = 0, neg = v < 0, i;
    uint32_t u = (uint32_t)(neg ? -v : v);
    do {
        t[n++] = (char)('0' + u % 10u);
        u /= 10u;
        if (n == decimals)
            t[n++] = '.';
    } while (u || n <= decimals);
    if (neg)
        t[n++] = '-';
    for (i = 0; i < n; i++)
        b[i] = t[n - 1 - i];
    b[n] = 0;
}

static void fmt_int(char *b, int32_t v) { fmt_fix(b, v, 0); }

static uint32_t rng_state = 0x1234567u;
static uint32_t rng(void)
{
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 17;
    rng_state ^= rng_state << 5;
    return rng_state;
}
