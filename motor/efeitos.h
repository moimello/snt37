/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 autores do SNT37 */
/* Efeitos da soma: reverb, equalizador e limitador. */
#pragma once

/* ---- Reverb a meia taxa: atraso inicial, dois passa-tudo por lado (Schroeder, 1962) e rede de oito atrasos com matriz
 * de Hadamard (Jot e Chaigne, 1991), quatro linhas moduladas. Meia taxa: metade da RAM e da CPU; a cauda ja e escura. */
#define RM (QN / 2)
#define RV_LINHAS 8
static const uint16_t rv_tam[RV_LINHAS] = {743, 1777, 877, 1601, 1009, 1453, 1151, 1297};
#define RV_SOMA (743 + 1777 + 877 + 1601 + 1009 + 1453 + 1151 + 1297)
static const uint16_t rv_ptam[4] = {113, 241, 131, 223};
#define RV_PRE 512
#define RV_TUDO ((RV_SOMA + RV_LINHAS * 16 + 113 + 241 + 131 + 223 + 511) / 512 * 512)
MT_GRANDE static struct {
    float mem[RV_TUDO];              /* as oito linhas e os quatro passa-tudo */
    float pre[2][RV_PRE];
    float bax[RV_LINHAS], ganho[RV_LINHAS], ent[2], corte[2], ult[2], mod[RV_LINHAS];
    int16_t pos[RV_LINHAS], ppos[4], prep;
    uint32_t lfo;
    float energia;
    int limpa;                       /* quanto da memoria ja foi apagado, dormindo */
    uint8_t parado;
} rv;

NUCLEO void n_rvle(float *restrict t, const float *restrict b, uint32_t pos, uint32_t inc, uint32_t tam, float *restrict lp,
                   float a, float g)
{
    float y = *lp, u, r;
    uint32_t i, j;
    int n;
    CONTA(C_FDN);
    for (n = RM; n > 0; n--) {
        i = pos >> 16;
        j = i + 1;
        if (j >= tam)
            j = 0;
        r = (float)(pos & 0xFFFFu) * (1.0f / 65536.0f);
        u = b[i] + (b[j] - b[i]) * r;
        y += a * (u - y);
        *t++ = y * g;
        pos += inc;
        if (pos >= tam << 16)
            pos -= tam << 16;
    }
    *lp = y;
}

/* o mesmo quando o trecho nao da a volta na linha, que e quase sempre */
NUCLEO void n_rvreto(float *restrict t, const float *restrict b, uint32_t pos, uint32_t inc, float *restrict lp, float a, float g)
{
    const float *h;
    float y = *lp, u;
    int n;
    CONTA(C_RETO);
    b += pos >> 16;
    pos &= 0xFFFFu;
#define UM(k) h = b + (pos >> 16);  u = h[0];  u += (h[1] - u) * ((float)(int32_t)(pos & 0xFFFFu) * (1.0f / 65536.0f));  pos += inc;  y += a * (u - y);  t[k] = y * g;
    for (n = RM / 4; n > 0; n--) {
        UM(0) UM(1) UM(2) UM(3)
        t += 4;
    }
#undef UM
    *lp = y;
}

/* escreve n pontos seguidos na linha: o que voltou da matriz mais a entrada */
NUCLEO void n_rvpoe(float *restrict b, const float *restrict p, const float *restrict en, float s, int n)
{
    CONTA(C_POE);
    for (; n >= 4; n -= 4) {
        b[0] = p[0] + en[0] * s;
        b[1] = p[1] + en[1] * s;
        b[2] = p[2] + en[2] * s;
        b[3] = p[3] + en[3] * s;
        b += 4;
        p += 4;
        en += 4;
    }
    for (; n > 0; n--)
        *b++ = *p++ + *en++ * s;
}

NUCLEO void n_borboleta(float *restrict a, float *restrict b)
{
    float x, y;
    int n;
    CONTA(C_ANEL);
    for (n = RM / 2; n > 0; n--) {
        x = a[0]; y = b[0]; a[0] = x + y; b[0] = x - y;
        x = a[1]; y = b[1]; a[1] = x + y; b[1] = x - y;
        a += 2;
        b += 2;
    }
}

NUCLEO int n_passa(float *restrict t, float *restrict b, int p, int tam)
{
    float d, y;
    int n;
    CONTA(C_FDN);
    for (n = RM; n > 0; n--) {
        d = b[p];
        y = d - 0.62f * *t;
        b[p] = *t + 0.62f * y;
        *t++ = y;
        if (++p >= tam)
            p = 0;
    }
    return p;
}

static void rv_inicia(void)
{
    int i;
    for (i = 0; i < RV_LINHAS; i++)
        rv.ganho[i] = 0.35355339f * m_exp2(-9.9657843f * (float)rv_tam[i] / (0.5f * FS * 3.1f));    /* RT60 de 3,1 s */
}

/* entrada el/er (QN), soma em ol/or */
static void rv_quadro(const float *el, const float *er, float *ol, float *or)
{
    static float x[2][RM], t[RV_LINHAS][RM];
    float *b, *m = rv.mem, *pa = rv.mem + RV_SOMA + RV_LINHAS * 16, a, c, d0, d1, e = 0.0f;
    uint32_t pos, inc;
    int i, l, k, tam;
    CONTA(C_REVERB);
    if (rv.parado) {                                       /* dormindo e sem entrada: nada a fazer */
        for (i = 0; i < QN && el[i] == 0.0f && er[i] == 0.0f; i++)
            ;
        if (i == QN && rv.limpa >= RV_TUDO)
            return;
    }
    for (l = 0; l < 2; l++) {
        const float *en = l ? er : el;
        a = rv.ent[l];
        c = rv.corte[l];
        for (i = 0; i < RM; i++) {                         /* dizima, corta agudos (6,5 kHz) e graves (170 Hz) */
            float s = 0.5f * (en[2 * i] + en[2 * i + 1]) + 1e-15f;     /* piso: ver n_piso */
            a += 0.84f * (s - a);
            c += 0.047f * (a - c);
            rv.pre[l][(rv.prep + i) & (RV_PRE - 1)] = a - c;
            x[l][i] = rv.pre[l][(rv.prep + i - 400) & (RV_PRE - 1)];   /* 18 ms */
            e += m_abs(x[l][i]);
        }
        rv.ent[l] = a;
        rv.corte[l] = c;
    }
    rv.prep = (int16_t)((rv.prep + RM) & (RV_PRE - 1));
    rv.energia = 0.999f * rv.energia + e;
    /* Dormir e acordar. Antes, com um resto minusculo na entrada, a memoria toda (43 KB) era apagada a cada trecho, dentro
     * do audio: era a trava do reverb em zero. Agora apaga uma vez so, aos poucos, e so acorda com entrada que se ouca */
    if (rv.parado) {
        if (e < 1e-6f) {
            if (rv.limpa < RV_TUDO) {
                memset(rv.mem + rv.limpa, 0, 512u * sizeof(float));
                rv.limpa += 512;
            }
            return;
        }
        rv.parado = 0;
        rv.energia = 1.0f;
    } else if (rv.energia < 1e-5f) {
        rv.parado = 1;
        rv.limpa = 0;
        memset(rv.bax, 0, sizeof rv.bax);
        memset(rv.ent, 0, sizeof rv.ent);
        memset(rv.corte, 0, sizeof rv.corte);
        memset(rv.pre, 0, sizeof rv.pre);
        rv.ult[0] = rv.ult[1] = rv.energia = 0.0f;
        return;
    }
    for (l = 0; l < 4; l++) {
        rv.ppos[l] = (int16_t)n_passa(x[l >> 1], pa, rv.ppos[l], rv_ptam[l]);
        pa += rv_ptam[l];
    }
    rv.lfo += 3400000u;                                    /* ~0,55 Hz */
    for (l = 0, b = m; l < RV_LINHAS; b += tam, l++) {
        tam = rv_tam[l] + 16;
        d0 = rv.mod[l];
        d1 = l & 1 ? 6.0f + 5.0f * m_sen(rv.lfo * (uint32_t)(l >> 1 ? 1 + (l >> 2) : 1) + (uint32_t)l * 0x31000000u) : 0.0f;
        rv.mod[l] = d1;
        /* a leitura mais nova fica rv_tam atras da escrita; d em amostras a menos de atraso */
        k = rv.pos[l] - rv_tam[l];
        if (k < 0)
            k += tam;
        pos = ((uint32_t)k << 16) + (uint32_t)(d0 * 65536.0f);
        if (pos >= (uint32_t)tam << 16)
            pos -= (uint32_t)tam << 16;
        inc = (uint32_t)(65536 + (int32_t)((d1 - d0) * (65536.0f / (float)RM)));
        if ((pos >> 16) + RM + 2u < (uint32_t)tam)
            n_rvreto(t[l], b, pos, inc, &rv.bax[l], 0.62f, rv.ganho[l]);
        else
            n_rvle(t[l], b, pos, inc, (uint32_t)tam, &rv.bax[l], 0.62f, rv.ganho[l]);
    }
    for (l = 0; l < 2; l++) {                              /* saida: meia taxa -> cheia, interpolada */
        float *o = l ? or : ol, u = rv.ult[l], v;
        const float *p = t[l], *q = t[l + 2], *r = t[l + 4], *s = t[l + 6];
        for (i = 0; i < RM; i++) {
            v = (p[i] - q[i] + r[i] - s[i]) * 1.6f;
            o[2 * i] += 0.5f * (u + v);
            o[2 * i + 1] += v;
            u = v;
        }
        rv.ult[l] = u;
    }
    for (i = 0; i < 4; i++) {
        n_borboleta(t[i], t[i + 4]);
    }
    for (i = 0; i < 8; i += (i & 1) ? 3 : 1)
        n_borboleta(t[i], t[i + 2]);
    for (i = 0; i < 8; i += 2)
        n_borboleta(t[i], t[i + 1]);
    for (l = 0, b = m; l < RV_LINHAS; b += tam, l++) {
        const float *en = x[l & 1], *p = t[l];
        float s = l & 2 ? -0.5f : 0.5f;
        tam = rv_tam[l] + 16;
        k = rv.pos[l];
        i = tam - k < RM ? tam - k : RM;
        n_rvpoe(b + k, p, en, s, i);
        k += i;
        if (k >= tam)
            k = 0;
        if (i < RM) {
            n_rvpoe(b, p + i, en + i, s, RM - i);
            k = RM - i;
        }
        rv.pos[l] = (int16_t)k;
    }
}

/* ---- EQ: formulas do "Audio EQ Cookbook" de R. Bristow-Johnson */
enum { EQ_GRAVE, EQ_SINO, EQ_AGUDO, EQ_PA };
static void biq_faz(Biq *k, int tipo, float hz, float q, float db)
{
    float A = m_db(0.5f * db), w = PI2 * hz / FS, c = 0.5f * m_2cos(w), s = m_sen((uint32_t)(hz / FS * 4294967296.0f));
    float al = s / (2.0f * q), r = 2.0f * m_raiz(A) * al, a0, n;
    if (tipo == EQ_SINO) {
        a0 = 1.0f + al / A;
        k->b0 = 1.0f + al * A;  k->b1 = -2.0f * c;  k->b2 = 1.0f - al * A;
        k->a1 = -2.0f * c;      k->a2 = 1.0f - al / A;
    } else if (tipo == EQ_PA) {
        a0 = 1.0f + al;
        k->b0 = 0.5f * (1.0f + c);  k->b1 = -(1.0f + c);  k->b2 = k->b0;
        k->a1 = -2.0f * c;          k->a2 = 1.0f - al;
    } else {
        float z = tipo == EQ_GRAVE ? 1.0f : -1.0f;
        a0 = (A + 1.0f) + z * (A - 1.0f) * c + r;
        k->b0 = A * ((A + 1.0f) - z * (A - 1.0f) * c + r);
        k->b1 = z * 2.0f * A * ((A - 1.0f) - z * (A + 1.0f) * c);
        k->b2 = A * ((A + 1.0f) - z * (A - 1.0f) * c - r);
        k->a1 = z * -2.0f * ((A - 1.0f) + z * (A + 1.0f) * c);
        k->a2 = (A + 1.0f) + z * (A - 1.0f) * c - r;
    }
    n = 1.0f / a0;
    k->b0 *= n;  k->b1 *= n;  k->b2 *= n;  k->a1 *= n;  k->a2 *= n;
}

/* ---- Limitador: um trecho de antecipacao (0,7 ms), joelho em 0,5 e teto 0,85; volta em ~200 ms */
static struct { float l[QN], r[QN], g, precisa; } lm;

NUCLEO float n_pico(const float *restrict a, const float *restrict b)
{
    float p = 0.0f, x, y;
    int i;
    CONTA(C_LIMITE);
    for (i = QN; i > 0; i--) {
        x = *a++;
        y = *b++;
        if (x < 0.0f) x = -x;
        if (y < 0.0f) y = -y;
        if (x > p) p = x;
        if (y > p) p = y;
    }
    return p;
}

NUCLEO void n_saida(int32_t *restrict o, const float *restrict a, const float *restrict b, float g, float dg)
{
    int i;
    CONTA(C_LIMITE);
    for (i = QN; i > 0; i--) {
        g += dg;
        o[0] = (int32_t)(*a++ * g);
        o[1] = (int32_t)(*b++ * g);
        o += 2;
    }
}

static void lm_quadro(int32_t *o, const float *l, const float *r)
{
    float p = n_pico(l, r), n = 1.0f, g;
    if (p > 0.5f)
        n = (0.5f + 0.35f * (1.0f - m_exp((0.5f - p) * (1.0f / 0.35f)))) / p;
    g = lm.g + (1.0f - lm.g) * 0.0036f;
    if (g > n) g = n;
    if (g > lm.precisa) g = lm.precisa;
    n_saida(o, lm.l, lm.r, lm.g * 8388607.0f, (g - lm.g) * (8388607.0f / (float)QN));
    lm.g = g;
    lm.precisa = n;
    memcpy(lm.l, l, sizeof lm.l);
    memcpy(lm.r, r, sizeof lm.r);
}
