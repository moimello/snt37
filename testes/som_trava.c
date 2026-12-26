/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 autores do SNT37 */
/* A trava do reverb em zero e a primeira nota. Para todos os timbres, em uma e duas partes:
 *  - conta trechos em que alguma conta de float leu ou gerou numero subnormal (sinais do SSE do computador): exige zero;
 *  - conta bytes zerados dentro de um bloco de 128 quadros: exige pouco (a trava era apagar 43 KB por trecho, sem parar);
 *  - confere que o som depois de minutos de silencio e tao forte quanto o do comeco.
 * Uso: som_trava BANCO [segundos de silencio] */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <xmmintrin.h>
#include "../motor/motor.h"
extern unsigned long mt_conta[];
int mt_conta_zera(void);
static unsigned long sub, pior, blocos;
static double soma;
static int32_t b[256];
static void anda(double seg)
{
    long i, n = (long)(seg * 44100 / 128);
    int k;
    for (i = 0; i < n; i++) {
        unsigned long a = mt_conta[mt_conta_zera()];
        _mm_setcsr(_mm_getcsr() & ~0x3Fu);
        mt_render(b, 128);
        if (_mm_getcsr() & 0x12u)                          /* DE: operando subnormal; UE: resultado abaixo do menor normal */
            sub++;
        a = mt_conta[mt_conta_zera()] - a;
        if (a > pior) pior = a;
        for (k = 0; k < 256; k++) soma += (double)b[k] * b[k];
        blocos++;
    }
}
static double toca(int base, double seg)
{
    static const int ac[4] = {0, 7, 16, 24};
    int i;
    soma = 0;
    for (i = 0; i < 4; i++) mt_nota(0, base + ac[i], 90);
    anda(seg);
    for (i = 0; i < 4; i++) mt_nota(0, base + ac[i], 0);
    return 10 * log10(soma / (seg * 88200) + 1) - 138.5;
}
int main(int c, char **v)
{
    FILE *f = fopen(v[1], "rb");
    static uint32_t bc[200000];
    size_t nb = f ? fread(bc, 1, sizeof bc, f) : 0;
    double sil = c > 2 ? atof(v[2]) : 60;
    int t, u, caso, ruins = 0;
    if (f) fclose(f);
    for (t = 0; t < MT_TIMBRES; t++)
        for (u = -1; u < MT_TIMBRES; u += u < 0 ? 1 : 3)
            for (caso = 0; caso < 3; caso++) {             /* 0: reverb 0 desde o inicio; 1: tocou com reverb e baixou a 0; 2: reverb no meio */
                double a, d;
                mt_inicia((const uint8_t *)bc, (uint32_t)nb);
                sub = pior = 0;
                mt_reverb(0, caso ? 0.5f : 0.0f);
                mt_reverb(1, caso ? 0.5f : 0.0f);
                mt_parte(0, t);
                mt_parte(1, u);
                if (u == 3) { mt_parte(2, 5); mt_parte(3, (t + 2) % 8); mt_reverb(2, caso ? 0.5f : 0.0f); mt_reverb(3, caso ? 0.5f : 0.0f); }   /* quatro camadas */
                mt_eq(3, 0, 3);
                a = toca(48, 1.0);
                if (caso == 1) { for (int q = 0; q < 4; q++) mt_reverb(q, 0.0f); }
                anda(3);
                if (caso == 1) a = toca(48, 1.0);
                anda(sil);
                mt_mod(0.3f); mt_mod(0.0f);
                d = toca(48, 1.0);
                anda(1);
                toca(50, 6);
                anda(2);
                if (sub || pior > 16384 || fabs(a - d) > 2.5) {
                    ruins++;
                    printf("RUIM timbre %d+%d caso %d: blocos com subnormal %lu, zerados por bloco ate %lu B, nivel %.1f -> %.1f dB\n", t, u, caso, sub, pior, a, d);
                }
            }
    printf("trava: %lu blocos, %.0f s de silencio por caso, %d casos ruins\n", blocos, sil, ruins);
    return ruins != 0;
}
