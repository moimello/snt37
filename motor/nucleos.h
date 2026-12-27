/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 autores do SNT37 */
/* Os lacos por amostra. Um laco principal por funcao, para que testes/som_custo.py conte as instrucoes de cada um no
 * codigo do chip. Todos trabalham em trechos de QN quadros. */
#pragma once

/* No aparelho o motor inteiro roda da RAM (ram_units em app/fm1.toml): a primeira nota nao espera codigo vir da flash. */
#define NUCLEO static __attribute__((noinline))
#define EMBUTE static inline __attribute__((always_inline))

#ifdef MT_CONTA                      /* so no computador: quantas vezes cada nucleo roda */
enum { C_PAR2, C_PARG, C_RODA, C_SERRA, C_SVF, C_SVFS, C_FM, C_FM2, C_SOMA, C_MISTURA, C_RUIDO, C_BIQ, C_TAP, C_LESLIE,
       C_ANEL, C_FDN, C_LIMITE, C_POLO, C_REVERB, C_DECOD, C_DECOD_N, C_INTERP, C_CORPO, C_ZERA, C_ZERA_N, C_COPIA_N, C_SVFD, C_RETO, C_POE, C_MEIO, C_FMJ, C_N };
unsigned long mt_conta[C_N];
#ifdef MT_FIOS                       /* dois fios no teste: contagem atomica */
#define CONTA(x) ((void)__atomic_fetch_add(&mt_conta[x], 1, __ATOMIC_RELAXED))
#define CONTAN(x, n) ((void)__atomic_fetch_add(&mt_conta[x], (unsigned long)(n), __ATOMIC_RELAXED))
#else
#define CONTA(x) (mt_conta[x]++)
#define CONTAN(x, n) (mt_conta[x] += (unsigned long)(n))
#endif
#else
#define CONTA(x) ((void)0)
#define CONTAN(x, n) ((void)0)
#endif

/* zera e copia por palavra; bytes: multiplo de 4 */
typedef uint32_t __attribute__((may_alias)) palavra;
NUCLEO void n_zera(void *p, uint32_t bytes)
{
    palavra *o = (palavra *)p;
    CONTA(C_ZERA);
    CONTAN(C_ZERA_N, bytes);
    for (; bytes >= 32u; bytes -= 32u, o += 8)
        o[0] = o[1] = o[2] = o[3] = o[4] = o[5] = o[6] = o[7] = 0u;
    for (; bytes >= 4u; bytes -= 4u)
        *o++ = 0u;
}
/* comeca um trecho em -300 dB em vez de zero: continua + metade da taxa, que passam por filtro grave e agudo. Com zero exato os
 * filtros decaem ate numeros subnormais em milissegundos; com este piso, nunca */
NUCLEO void n_piso(float *restrict o)
{
    int i;
    CONTA(C_ZERA);
    for (i = QN / 8; i > 0; i--, o += 8) {
        o[0] = o[2] = o[4] = o[6] = 2e-15f;
        o[1] = o[3] = o[5] = o[7] = 0.0f;
    }
}
NUCLEO void n_copia(void *restrict d, const void *restrict s, uint32_t bytes)
{
    palavra *o = (palavra *)d;
    const palavra *p = (const palavra *)s;
    CONTAN(C_COPIA_N, bytes);
    for (; bytes >= 16u; bytes -= 16u, o += 4, p += 4) {
        o[0] = p[0];
        o[1] = p[1];
        o[2] = p[2];
        o[3] = p[3];
    }
    for (; bytes >= 4u; bytes -= 4u)
        *o++ = *p++;
}

/* Parcial: ressonador de dois polos sem perda; o decaimento entra uma vez por trecho (g).
 * Forma direta y[n] = 2cos(w) y[n-1] - y[n-2]; ver J. O. Smith, "Physical Audio Signal Processing" (osciladores digitais). */
typedef struct {
    float y1, y2, c, g;
    float amp, w;                    /* amplitude estimada; frequencia em rad/amostra sem bend */
    float sig;                       /* perda natural, 1/s */
    int16_t voz;                     /* -1: livre */
    uint8_t via, grave;              /* 0/1: esquerda/direita; grave: forma de rotacao (precisa abaixo de ~300 Hz) */
} Parcial;

NUCLEO void n_par2(float *restrict o, Parcial *restrict p, Parcial *restrict q)
{
    float a = p->y1, b = p->y2, c = p->c, d = q->y1, e = q->y2, f = q->c;
    int i;
    CONTA(C_PAR2);
    for (i = QN / 4; i > 0; i--) {
        b = c * a - b;  e = f * d - e;  o[0] += b + e;
        a = c * b - a;  d = f * e - d;  o[1] += a + d;
        b = c * a - b;  e = f * d - e;  o[2] += b + e;
        a = c * b - a;  d = f * e - d;  o[3] += a + d;
        o += 4;
    }
    p->y1 = a * p->g;  p->y2 = b * p->g;
    q->y1 = d * q->g;  q->y2 = e * q->g;
}

/* rotacao "circulo magico": s += e c; c -= e s, com e = 2 sen(w/2) */
NUCLEO void n_parg(float *restrict o, Parcial *restrict p)
{
    float s = p->y1, k = p->y2, e = p->c;
    int i;
    CONTA(C_PARG);
    for (i = QN / 4; i > 0; i--) {
        s += e * k;  k -= e * s;  o[0] += s;
        s += e * k;  k -= e * s;  o[1] += s;
        s += e * k;  k -= e * s;  o[2] += s;
        s += e * k;  k -= e * s;  o[3] += s;
        o += 4;
    }
    p->y1 = s * p->g;
    p->y2 = k * p->g;
}

/* roda tonal: seno de fase exata no comeco do trecho, ganho em rampa */
NUCLEO void n_roda(float *restrict o, uint32_t fase, uint32_t inc, float c, float g, float dg)
{
    float a = m_sen_aqui(fase - inc), b = m_sen_aqui(fase - 2u * inc);
    int i;
    CONTA(C_RODA);
    for (i = QN / 2; i > 0; i--) {
        b = c * a - b;  o[0] += b * g;  g += dg;
        a = c * b - a;  o[1] += a * g;  g += dg;
        o += 2;
    }
}

/* Duas serras no mesmo laco, escritas em t. A serra ingenua sai em inteiros; o salto e corrigido depois, so nas duas
 * amostras vizinhas de cada volta (polyBLEP: Valimaki e Huovilainen, 2007), achadas por divisao: quase de graca. */
EMBUTE void serra_salto(float *t, uint32_t p, uint32_t inc, float g)
{
    float r = 1.0f / (float)inc, x;
    uint32_t u = p + 0x80000000u, resta = 0u - u, n;
    int k = 0;
    for (;;) {
        if (resta > (uint32_t)(QN + 1) * inc && inc < 0x07000000u)
            return;
        n = resta ? (resta - 1u) / inc : 0u;               /* a amostra k + n e a primeira depois do salto */
        if (n > (uint32_t)(QN - k))
            return;
        k += (int)n;
        u = (n + 1u) * inc - resta;                        /* quanto passou do salto */
        x = 1.0f - (float)u * r;
        if (k < QN)
            t[k] += x * x * g;
        x = (float)u * r;
        if (k > 0)
            t[k - 1] -= x * x * g;
        if (++k > QN)
            return;
        resta = 0u - u;
    }
}

NUCLEO void n_serra2(float *restrict t, uint32_t *restrict f, const uint32_t *restrict inc, float g)
{
    uint32_t p = f[0], q = f[1], ip = inc[0], iq = inc[1];
    float h = g * (1.0f / 1073741824.0f);
    int i;
    CONTA(C_SERRA);
    for (i = QN / 4; i > 0; i--) {
        p += ip;  q += iq;  t[0] = (float)(((int32_t)p >> 1) + ((int32_t)q >> 1)) * h;
        p += ip;  q += iq;  t[1] = (float)(((int32_t)p >> 1) + ((int32_t)q >> 1)) * h;
        p += ip;  q += iq;  t[2] = (float)(((int32_t)p >> 1) + ((int32_t)q >> 1)) * h;
        p += ip;  q += iq;  t[3] = (float)(((int32_t)p >> 1) + ((int32_t)q >> 1)) * h;
        t += 4;
    }
    serra_salto(t - QN, f[0], ip, g);
    serra_salto(t - QN, f[1], iq, g);
    f[0] = p;
    f[1] = q;
}

/* passa-baixas de estado variavel, integracao trapezoidal (A. Simper, 2013; Zavalishin, "The Art of VA Filter Design") */
NUCLEO void n_svf(float *restrict t, float *restrict s, float a1, float a2, float g)
{
    float x = s[0], y = s[1], v1, v2;
    int i;
    CONTA(C_SVF);
    for (i = QN / 2; i > 0; i--) {
        v1 = a1 * x + a2 * (t[0] - y);  v2 = y + g * v1;  x = v1 + v1 - x;  y = v2 + v2 - y;  t[0] = v2;
        v1 = a1 * x + a2 * (t[1] - y);  v2 = y + g * v1;  x = v1 + v1 - x;  y = v2 + v2 - y;  t[1] = v2;
        t += 2;
    }
    s[0] = x;
    s[1] = y;
}

/* o mesmo, ja somando ao canal com ganho em rampa */
NUCLEO void n_svfsoma(float *restrict o, const float *restrict t, float *restrict s, const float *restrict k)
{
    float x = s[0], y = s[1], a1 = k[0], a2 = k[1], g = k[2], m = k[3], dm = k[4], v1, v2;
    int i;
    CONTA(C_SVFS);
    for (i = QN / 2; i > 0; i--) {
        v1 = a1 * x + a2 * (t[0] - y);  v2 = y + g * v1;  x = v1 + v1 - x;  y = v2 + v2 - y;  o[0] += v2 * m;  m += dm;
        v1 = a1 * x + a2 * (t[1] - y);  v2 = y + g * v1;  x = v1 + v1 - x;  y = v2 + v2 - y;  o[1] += v2 * m;  m += dm;
        t += 2;
        o += 2;
    }
    s[0] = x;
    s[1] = y;
}

/* um filtro, dois lados: a voz magra */
NUCLEO void n_svfdois(float *restrict l, float *restrict r, const float *restrict t, float *restrict s, const float *restrict k)
{
    float x = s[0], y = s[1], a1 = k[0], a2 = k[1], g = k[2], m = k[3], dm = k[4], q = k[5], dq = k[6], v1, v2;
    int i;
    CONTA(C_SVFD);
    for (i = QN / 2; i > 0; i--) {
        v1 = a1 * x + a2 * (t[0] - y);  v2 = y + g * v1;  x = v1 + v1 - x;  y = v2 + v2 - y;
        l[0] += v2 * m;  m += dm;  r[0] += v2 * q;  q += dq;
        v1 = a1 * x + a2 * (t[1] - y);  v2 = y + g * v1;  x = v1 + v1 - x;  y = v2 + v2 - y;
        l[1] += v2 * m;  m += dm;  r[1] += v2 * q;  q += dq;
        t += 2;
        l += 2;
        r += 2;
    }
    s[0] = x;
    s[1] = y;
}

/* FM (J. Chowning, 1973): um modulador para duas portadoras. A primeira soma nos dois lados; a segunda, um pouco acima
 * e so na diferenca (esquerda +, direita -): em mono o chorus some e a nota nao fica cancelada. */
#define SENO_B 12                    /* 4096 pontos: a portadora interpola, a moduladora nao precisa (erro abaixo de -70 dB nela) */
MT_GRANDE static float senos[(1 << SENO_B) + 1];
typedef struct { uint32_t c, m, l, ic, im, il; float x, dx, g, dg, h; } Fm;
EMBUTE float le_seno(uint32_t p)
{
    const float *h = senos + (p >> (32 - SENO_B));
    return h[0] + (h[1] - h[0]) * ((float)(int32_t)(p & 0xFFFFFu) * (1.0f / 1048576.0f));
}
EMBUTE float le_perto(uint32_t p) { return senos[(p + 0x80000u) >> (32 - SENO_B)]; }
NUCLEO void n_fm2(float *restrict l, float *restrict r, Fm *restrict f)
{
    uint32_t c = f->c, m = f->m, q = f->l, d;
    float x = f->x, g = f->g, a, b;
    int i;
    CONTA(C_FM2);
    for (i = QN; i > 0; i--) {
        d = (uint32_t)(int32_t)(le_perto(m) * x) << 8;      /* x: desvio em voltas * 2^24 */
        a = le_seno(c + d) * g;
        b = le_seno(q + d) * g * f->h;
        *l++ += a + b;
        *r++ += a - b;
        x += f->dx;
        g += f->dg;
        c += f->ic;
        m += f->im;
        q += f->il;
    }
    f->c = c;
    f->m = m;
    f->l = q;
}
/* par simples, ao centro: a lamina, e o corpo da voz magra */
NUCLEO void n_fm(float *restrict l, float *restrict r, Fm *restrict f)
{
    uint32_t c = f->c, m = f->m, ic = f->ic, im = f->im;
    float x = f->x, g = f->g, dx = f->dx, dg = f->dg, a;
    int i;
    CONTA(C_FM);
#define PASSO(k) a = le_seno(c + ((uint32_t)(int32_t)(le_perto(m) * x) << 8)) * g;  l[k] += a;  r[k] += a;  g += dg;  c += ic;  m += im;
    for (i = QN / 2; i > 0; i--) {
        PASSO(0) PASSO(1)                                  /* o indice anda a cada dois pontos */
        x += dx + dx;
        l += 2;
        r += 2;
    }
#undef PASSO
    f->c = c;
    f->m = m;
}

/* corpo e lamina da voz magra no mesmo laco: a portadora e a mesma, mudam o modulador, o indice e o ganho */
NUCLEO void n_fmjunta(float *restrict l, float *restrict r, Fm *restrict f, Fm *restrict e)
{
    uint32_t c = f->c, m = f->m, q = e->m, ic = f->ic, im = f->im, iq = e->im;
    float x = f->x, g = f->g, y = e->x, h = e->g, a;
    int i;
    CONTA(C_FMJ);
#define PASSO(k) a = le_seno(c + ((uint32_t)(int32_t)(le_perto(m) * x) << 8)) * g + le_seno(c + ((uint32_t)(int32_t)(le_perto(q) * y) << 8)) * h; \
    l[k] += a;  r[k] += a;  c += ic;  m += im;  q += iq;
    for (i = QN / 2; i > 0; i--) {
        PASSO(0) PASSO(1)
        x += f->dx + f->dx;
        y += e->dx + e->dx;
        g += f->dg + f->dg;
        h += e->dg + e->dg;
        l += 2;
        r += 2;
    }
#undef PASSO
    f->c = e->c = c;
    f->m = m;
    e->m = q;
}

/* o += t * rampa */
NUCLEO void n_soma(float *restrict o, const float *restrict t, float g, float dg)
{
    int i;
    CONTA(C_SOMA);
    for (i = QN / 2; i > 0; i--) {
        o[0] += t[0] * g;  g += dg;
        o[1] += t[1] * g;  g += dg;
        o += 2;
        t += 2;
    }
}

/* canal para a soma e para o reverb */
NUCLEO void n_mistura(float *restrict o, float *restrict r, const float *restrict t, float g, float dg, float e, float de)
{
    int i;
    float x;
    CONTA(C_MISTURA);
    for (i = QN / 2; i > 0; i--) {
        x = t[0] * g;  o[0] += x;  r[0] += x * e;  g += dg;
        x = t[1] * g;  o[1] += x;  r[1] += x * e;  g += dg;
        e += de + de;
        o += 2;
        r += 2;
        t += 2;
    }
}

NUCLEO void n_ruido(float *restrict o)
{
    uint32_t s = m_semente;
    int i;
    CONTA(C_RUIDO);
    for (i = QN; i > 0; i--) {
        s = s * 1664525u + 1013904223u;
        *o++ = (float)(int32_t)s * (1.0f / 2147483648.0f);
    }
    m_semente = s;
}

/* biquad, forma direta II transposta */
typedef struct { float b0, b1, b2, a1, a2; } Biq;
NUCLEO void n_biq(float *restrict t, const Biq *restrict k, float *restrict s)
{
    float x, y, u = s[0], v = s[1], b0 = k->b0, b1 = k->b1, b2 = k->b2, a1 = k->a1, a2 = k->a2;
    int i;
    CONTA(C_BIQ);
    for (i = QN / 2; i > 0; i--) {
        x = t[0];  y = b0 * x + u;  u = b1 * x - a1 * y + v;  v = b2 * x - a2 * y;  t[0] = y;
        x = t[1];  y = b0 * x + u;  u = b1 * x - a1 * y + v;  v = b2 * x - a2 * y;  t[1] = y;
        t += 2;
    }
    s[0] = u;
    s[1] = v;
}

/* prateleira de um polo: o = x + (g - 1) * agudos(x) */
NUCLEO void n_polo(float *restrict t, float *restrict s, float a, float g)
{
    float y = *s, x;
    int i;
    CONTA(C_POLO);
    for (i = QN; i > 0; i--) {
        x = *t;
        y += a * (x - y);
        *t++ = y + (x - y) * g;
    }
    *s = y;
}

/* entrada do conjunto: o meio vai para a linha, e o som direto recua */
NUCLEO void n_meio(float *restrict d, float *restrict l, float *restrict r, float seco)
{
    float a, b;
    int i;
    CONTA(C_MEIO);
    for (i = QN / 2; i > 0; i--) {
        a = l[0];  b = r[0];  d[0] = 0.5f * (a + b);  l[0] = a * seco;  r[0] = b * seco;
        a = l[1];  b = r[1];  d[1] = 0.5f * (a + b);  l[1] = a * seco;  r[1] = b * seco;
        d += 2;
        l += 2;
        r += 2;
    }
}

/* leitura de linha de atraso com interpolacao linear; pos em 16.16, soma a o. A linha tem QN + 4 amostras repetidas
 * depois do fim, e assim o laco nao precisa dar a volta */
NUCLEO void n_tap(float *restrict o, const float *restrict d, uint32_t pos, uint32_t inc, float g)
{
    const float *h;
    float a;
    int n;
    CONTA(C_TAP);
    d += (pos >> 16) & (ATRASO - 1);
    pos &= 0xFFFFu;
    g *= 1.0f / 65536.0f;
#define TAP(k) h = d + (pos >> 16);  a = h[0];  o[k] += (a * 65536.0f + (h[1] - a) * (float)(int32_t)(pos & 0xFFFFu)) * g;  pos += inc;
    for (n = QN / 4; n > 0; n--) {
        TAP(0) TAP(1) TAP(2) TAP(3)
        o += 4;
    }
#undef TAP
}
