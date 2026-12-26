/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 autores do SNT37 */
/* Amostrador: le o banco feito por ferramentas/gera_banco_som.py direto da flash, em ordem, 4 bits por ponto.
 * Banco: "SNT1", n; por instrumento {primeira zona, zonas}; zonas; dados. 0 = piano, 1 = metais. */
#pragma once

typedef struct {
    uint32_t dado, n, laco;          /* deslocamento no banco; pontos; inicio do laco */
    float nota, taxa, ganho, queda, passo0;
    float lpc[4];                    /* previsor da zona */
    float estado[5];                 /* 4 ultimos pontos e o passo, na entrada do laco */
    uint8_t ate, r0;
    uint16_t r1;
    uint32_t r2;
} Zona;
typedef char zona_tem_76_bytes[sizeof(Zona) == 76 ? 1 : -1];

typedef struct {
    const uint8_t *d;
    const Zona *z;
    uint32_t i;                      /* proximo ponto a decodificar */
    float h[4], p;                   /* ultimos pontos e passo */
} Leitor;

/* a mesma conta de ferramentas/codifica.c (N. Jayant, "Adaptive quantization with a one-word memory", 1973).
 * Cada codigo: quanto soma, em passos, e por quanto multiplica o passo */
static float am_cod[16][2];
#define AM_UM(k, h0, h1, h2, h3) \
    w = am_cod[q];  h3 = k0 * h0 + k1 * h1 + k2 * h2 + k3 * h3 + w[0] * p;  p *= w[1]; \
    if (p < 3e-5f) p = 3e-5f; \
    if (p > 0.4f) p = 0.4f; \
    o[k] = h3;

NUCLEO void n_decod(float *restrict o, Leitor *restrict v, int n)
{
    const Zona *z = v->z;
    const uint8_t *d = v->d;
    const float *w;
    float a = v->h[0], b = v->h[1], c = v->h[2], e = v->h[3], p = v->p, k0 = z->lpc[0], k1 = z->lpc[1], k2 = z->lpc[2], k3 = z->lpc[3], y;
    uint32_t i = v->i, q, r;
    CONTA(C_DECOD);
    CONTAN(C_DECOD_N, n);
    while (n > 0) {
        if (i >= z->n) {                                   /* volta ao laco com o decodificador como estava la */
            i = z->laco;
            a = z->estado[0]; b = z->estado[1]; c = z->estado[2]; e = z->estado[3]; p = z->estado[4];
        }
        if (n >= 4 && !(i & 1u) && z->n - i >= 4u) {       /* quatro por volta: o historico gira em vez de ser copiado */
            r = d[i >> 1];
            q = r & 15u;
            AM_UM(0, a, b, c, e)
            q = r >> 4;
            AM_UM(1, e, a, b, c)
            r = d[(i >> 1) + 1u];
            q = r & 15u;
            AM_UM(2, c, e, a, b)
            q = r >> 4;
            AM_UM(3, b, c, e, a)
            i += 4u;
            n -= 4;
            o += 4;
            continue;
        }
        q = (uint32_t)(d[i >> 1] >> ((i & 1u) << 2)) & 15u;
        i++;
        n--;
        AM_UM(0, a, b, c, e)
        o++;
        y = e; e = c; c = b; b = a; a = y;
    }
    v->i = i;
    v->h[0] = a; v->h[1] = b; v->h[2] = c; v->h[3] = e;
    v->p = p;
}
#undef AM_UM

/* interpolacao cubica de Catmull-Rom, com os quatro pesos numa tabela de 512 fracoes; pos e inc em 16.16; t[0] fica entre
 * d[1] e d[2] */
static float am_peso[512][4];
static void am_inicia(void)
{
    static const float mult[8] = {0.90f, 0.90f, 0.92f, 0.98f, 1.12f, 1.35f, 1.70f, 2.20f};
    int i;
    for (i = 0; i < 16; i++) {
        am_cod[i][0] = ((float)(i & 7) + 0.5f) * (i & 8 ? -1.0f : 1.0f);
        am_cod[i][1] = mult[i & 7];
    }
    for (i = 0; i < 512; i++) {
        float r = ((float)i + 0.5f) * (1.0f / 512.0f);
        am_peso[i][0] = 0.5f * r * (r * (2.0f - r) - 1.0f);
        am_peso[i][1] = 0.5f * (r * r * (3.0f * r - 5.0f) + 2.0f);
        am_peso[i][2] = 0.5f * r * (r * (4.0f - 3.0f * r) + 1.0f);
        am_peso[i][3] = 0.5f * r * r * (r - 1.0f);
    }
}
NUCLEO void n_interp(float *restrict t, const float *restrict d, uint32_t pos, uint32_t inc)
{
    const float *h, *w;
    int n;
    CONTA(C_INTERP);
#define PONTO(k) h = d + (pos >> 16);  w = am_peso[(pos >> 7) & 511u];  pos += inc;  t[k] = h[0] * w[0] + h[1] * w[1] + h[2] * w[2] + h[3] * w[3];
    for (n = QN / 4; n > 0; n--) {
        PONTO(0) PONTO(1) PONTO(2) PONTO(3)
        t += 4;
    }
#undef PONTO
}

/* prateleira (grave + (agudo) * g), um polo a mais, e soma aos dois lados com ganho em rampa */
typedef struct { float a, g, b, l, dl, r, dr; } Corpo;
NUCLEO void n_corpo(float *restrict l, float *restrict r, const float *restrict t, float *restrict s, const Corpo *restrict k)
{
    float x, y = s[0], w = s[1], a = k->a, g = k->g, b = k->b, gl = k->l, gr = k->r, dl = k->dl, dr = k->dr;
    int n;
    CONTA(C_CORPO);
    for (n = QN / 2; n > 0; n--) {
        x = t[0];  y += a * (x - y);  x = y + (x - y) * g;  w += b * (x - w);  l[0] += w * gl;  r[0] += w * gr;  gl += dl;  gr += dr;
        x = t[1];  y += a * (x - y);  x = y + (x - y) * g;  w += b * (x - w);  l[1] += w * gl;  r[1] += w * gr;  gl += dl;  gr += dr;
        t += 2;
        l += 2;
        r += 2;
    }
    s[0] = y;
    s[1] = w;
}
