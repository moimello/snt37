/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 autores do SNT37 */
/* Matematica do motor em precisao simples, sem libm: o chip so tem FPU de float. Series de Taylor/minimax curtas. */
#pragma once
#include <stdint.h>

#define PI2 6.283185307f
#define FS ((float)MT_TAXA)

typedef union { float f; uint32_t u; } m_bits;

/* fora de linha: estas contas sao de controle, e copia-las em cada uso gasta a RAM de codigo do aparelho */
#define UMA_COPIA static __attribute__((noinline, unused))

static inline float m_abs(float x) { return x < 0.0f ? -x : x; }
static inline __attribute__((always_inline)) float m_lim(float x, float a, float b) { return x < a ? a : x > b ? b : x; }

/* 2^x, erro relativo ~1e-6, x em [-120, 120] */
UMA_COPIA float m_exp2(float x)
{
    m_bits b;
    int32_t n;
    float f;
    if (x < -120.0f)
        return 0.0f;
    if (x > 120.0f)
        x = 120.0f;
    n = (int32_t)(x + (x < 0.0f ? -0.5f : 0.5f));
    f = (x - (float)n) * 0.69314718f;
    f = 1.0f + f * (1.0f + f * (0.5f + f * (0.16666667f + f * (0.041666667f + f * (0.0083333333f + f * 0.0013888889f)))));
    b.u = (uint32_t)(n + 127) << 23;
    return f * b.f;
}
static inline float m_exp(float x) { return m_exp2(x * 1.44269504f); }
static inline float m_db(float db) { return m_exp2(db * 0.16609640f); }
static inline float m_razao(float semitons) { return m_exp2(semitons * 0.083333333f); }

/* log2 para x > 0, erro ~2e-5: so para curvas */
UMA_COPIA float m_log2(float x)
{
    m_bits b;
    float e, y;
    b.f = x;
    e = (float)((int32_t)(b.u >> 23) - 127);
    b.u = (b.u & 0x7FFFFFu) | 0x3F800000u;
    if (b.f > 1.41421356f) {
        b.f *= 0.5f;
        e += 1.0f;
    }
    y = (b.f - 1.0f) / (b.f + 1.0f);
    b.f = y * y;
    return e + y * (2.88539008f + b.f * (0.96179669f + b.f * (0.57707802f + b.f * 0.41219858f)));
}
static inline float m_pot(float x, float p) { return x <= 0.0f ? 0.0f : m_exp2(p * m_log2(x)); }

/* seno de uma fase em voltas de 32 bits, erro ~2e-7 */
static inline __attribute__((always_inline)) float m_sen_aqui(uint32_t fase)     /* nos nucleos */
{
    int32_t p = (int32_t)fase;
    float x, q;
    if (p > 0x40000000)
        p = (int32_t)(0x80000000u - (uint32_t)p);
    else if (p < -0x40000000)
        p = (int32_t)(0x80000000u - (uint32_t)p);
    x = (float)p * (PI2 / 4294967296.0f);
    q = x * x;
    return x * (1.0f + q * (-0.16666667f + q * (0.0083333333f + q * (-1.9841270e-4f + q * (2.7557319e-6f - q * 2.5052108e-8f)))));
}
UMA_COPIA float m_sen(uint32_t fase) { return m_sen_aqui(fase); }
static inline float m_cos(uint32_t fase) { return m_sen(fase + 0x40000000u); }

/* 2 cos(w), preciso para w pequeno (a afinacao dos ressonadores graves depende disso); w em [0, pi] */
UMA_COPIA float m_2cos(float w)
{
    float q = w * w * 0.25f, c;
    c = 2.0f - q * (1.0f - q * (0.083333333f - q * (0.0027777778f - q * (4.9603175e-5f - q * 5.5114638e-7f))));
    return c * c - 2.0f;             /* 2cos(w) = (2cos(w/2))^2 - 2 */
}

/* tangente para filtros, x em [0, 1.3] */
static inline float m_tan(float x)
{
    float q = x * x;
    return x * (15.0f - q) / (15.0f - 6.0f * q);
}
static float m_raiz(float x) { return x <= 0.0f ? 0.0f : m_exp2(0.5f * m_log2(x)); }

static uint32_t m_semente = 0x37534E54u;
static inline uint32_t m_acaso(void)
{
    m_semente = m_semente * 1664525u + 1013904223u;
    return m_semente;
}
static inline float m_acasof(void) { return (float)(int32_t)m_acaso() * (1.0f / 2147483648.0f); }   /* -1..1 */
