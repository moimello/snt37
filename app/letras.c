/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 autores do SNT37 */
/* Texto e formas. As coordenadas sao da tela inteira (240 x 240); so o que cai na faixa sendo desenhada e pintado. */
typedef struct {
    uint8_t c;                           /* Latin-1 */
    int8_t x, y;                         /* o retangulo com tinta, a partir da pena e do topo da linha */
    uint8_t w, h, avanco;
    uint16_t pos;
} letra_t;
typedef struct {
    uint8_t n, espaco, topo, alt;        /* letras; largura do espaco; topo e altura de uma maiuscula */
    const letra_t *t;                    /* em ordem de codigo */
    const uint8_t *d;
} letras_t;
#include "letras_dados.h"

static const letra_t *letra(const letras_t *f, uint32_t c)
{
    uint32_t a = 0, b = f->n;
    while (a < b) {
        uint32_t m = (a + b) / 2u;
        if (f->t[m].c == c)
            return &f->t[m];
        if (f->t[m].c < c)
            a = m + 1u;
        else
            b = m;
    }
    return 0;                            /* sem desenho: ocupa um espaco */
}

static int32_t txt_larg(const letras_t *f, const char *s)
{
    int32_t w = 0;
    while (*s) {
        const letra_t *l = letra(f, cv_char(&s));
        w += l ? l->avanco : f->espaco;
    }
    return w;
}

#ifdef PLAT_HOST
static uint32_t letras_faltaram;         /* os testes: um caractere pedido que a letra nao tem */
#endif

/* y e o topo das maiusculas */
static int32_t txt(int32_t x, int32_t y, const letras_t *f, const char *s, uint16_t cor)
{
    uint32_t r = cor >> 11, g = (cor >> 5) & 63u, b = cor & 31u;
    y += cv_oy - f->topo;
    while (*s) {
        uint32_t c = cv_char(&s);
        const letra_t *l = letra(f, c);
        int32_t i, j, passo;
        if (!l) {
#ifdef PLAT_HOST
            letras_faltaram += c != ' ';
#endif
            x += f->espaco;
            continue;
        }
        passo = (l->w + 1) / 2;
        for (j = 0; j < l->h; j++) {
            int32_t py = y + l->y + j;
            const uint8_t *d = f->d + l->pos + j * passo;
            uint16_t *o = cv_px + py * (int32_t)cv_w;
            if (py < cv_y0 || py >= cv_y1)
                continue;
            for (i = 0; i < l->w; i++) {
                uint32_t a = i & 1 ? d[i >> 1] & 15u : d[i >> 1] >> 4, f0;
                int32_t px = x + l->x + i;
                if (!a || (uint32_t)px >= cv_w)
                    continue;
                f0 = swap16(o[px]);
                o[px] = swap16(((r * a + (f0 >> 11) * (15u - a)) / 15u) << 11 |
                               ((g * a + ((f0 >> 5) & 63u) * (15u - a)) / 15u) << 5 |
                               (b * a + (f0 & 31u) * (15u - a)) / 15u);
            }
        }
        x += l->avanco;
    }
    return x;
}
static void txt_dir(int32_t x, int32_t y, const letras_t *f, const char *s, uint16_t c) { txt(x - txt_larg(f, s), y, f, s, c); }
static void txt_meio(int32_t x, int32_t y, const letras_t *f, const char *s, uint16_t c) { txt(x - txt_larg(f, s) / 2, y, f, s, c); }

/* a maior letra em que o texto cabe e que tem todos os caracteres dele */
static int txt_tem(const letras_t *f, const char *s)
{
    while (*s) {
        uint32_t c = cv_char(&s);
        if (c != ' ' && !letra(f, c))
            return 0;
    }
    return 1;
}
static const letras_t *txt_cabe(const char *s, int32_t larg)
{
    return txt_larg(&LT_GRANDE, s) <= larg && txt_tem(&LT_GRANDE, s) ? &LT_GRANDE
         : txt_larg(&LT_MEDIA, s) <= larg && txt_tem(&LT_MEDIA, s) ? &LT_MEDIA : &LT_PEQUENA;
}

/* retangulo de cantos redondos */
static void caixa(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c)
{
    static const uint8_t R[4] = {4, 2, 1, 1};
    int32_t i;
    for (i = 0; i < 4 && 2 * i < h; i++) {
        cv_rect(x + R[i], y + i, w - 2 * R[i], 1, c);
        cv_rect(x + R[i], y + h - 1 - i, w - 2 * R[i], 1, c);
    }
    cv_rect(x, y + 4, w, h - 8, c);
}
static void contorno(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c, uint16_t dentro)
{
    caixa(x, y, w, h, c);
    caixa(x + 2, y + 2, w - 4, h - 4, dentro);
}

/* cordas curtas, sem libc */
static void junta(char *d, uint32_t max, const char *s)
{
    uint32_t n = 0;
    while (d[n])
        n++;
    while (*s && n + 1u < max)
        d[n++] = *s++;
    d[n] = 0;
}
static void junta_num(char *d, uint32_t max, int32_t v, int sinal)
{
    char t[12];
    uint32_t i = sizeof t - 1u, u = (uint32_t)(v < 0 ? -v : v);
    t[i] = 0;
    do
        t[--i] = (char)('0' + u % 10u);
    while (u /= 10u);
    if (v < 0 || (sinal && v > 0))
        t[--i] = v < 0 ? '-' : '+';
    junta(d, max, t + i);
}
