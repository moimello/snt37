/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 autores do SNT37 */
/* A roda de pitch chega a todos os timbres? Mede a altura do que sai do motor: nota soando, roda +2, de volta, e nota
 * nova com a roda ja em -2. Argumento: o banco de timbres, se houver. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "motor.h"
#define N 44100
#define PASSO_A 0.02
static int32_t o[256];
static float x[N + 128];
static double alt0;
/* a altura, em semitons acima de 'alt0', pela correlacao: procura perto do periodo esperado (de -3 a +3) */
static double mede(double esperado)
{
    int i, k, n = 24000;
    double melhor = -9, quem = 0, st;
    for (i = 0; i < N / 128; i++) {
        mt_render(o, 128);
        for (k = 0; k < 128; k++)
            x[i * 128 + k] = (float)o[2 * k] + (float)o[2 * k + 1];
    }
    for (st = -3; st <= 3; st += PASSO_A) {
        double p = 44100.0 / (130.8128 * pow(2, st / 12)), s = 0, a = 0, b = 0, f;
        int ip = (int)p;
        f = p - ip;
        for (i = 6000; i < 6000 + n; i += 2) {
            double u = x[i], v = x[i + ip] * (1 - f) + x[i + ip + 1] * f;
            s += u * v, a += u * u, b += v * v;
        }
        s /= sqrt(a * b) + 1;
        if (s > melhor)
            melhor = s, quem = st;
    }
    (void)esperado;
    return quem;
}
int main(int argc, char **argv)
{
    int t, i, ruins = 0;
    static uint8_t *banco;
    long n = 0;
    if (argc > 1) {
        FILE *f = fopen(argv[1], "rb");
        if (f) {
            banco = aligned_alloc(4, 1 << 20);
            n = (long)fread(banco, 1, 1 << 20, f);
            fclose(f);
        }
    }
    for (t = 0; t < mt_timbres(); t++) {
        double a, b, c, d;
        int ok;
        mt_inicia(banco, (uint32_t)n);
        mt_parte(0, t);
        mt_parte(1, -1);
        mt_nivel(0, 0.8f);
        mt_brilho(0, 0.5f);
        mt_reverb(0, 0.0f);
        for (i = 0; i < 40; i++)
            mt_render(o, 128);
        mt_nota(0, 60, 100);
        a = mede(0);
        mt_bend(2);
        b = mede(2) - a;
        mt_bend(0);
        c = mede(0) - a;
        mt_nota(0, 60, 0);
        mt_silencio();
        for (i = 0; i < 40; i++)
            mt_render(o, 128);
        mt_bend(-2);
        mt_nota(0, 60, 100);
        d = mede(-2) - a;
        mt_bend(0);
        ok = fabs(b - 2) < 0.15 && fabs(c) < 0.15 && fabs(d + 2) < 0.15;
        printf("timbre %d: %+.2f, de volta %+.2f, nota nova %+.2f%s\n", t + 1, b, c, d, ok ? "" : "  <- nao acompanha a roda");
        ruins += !ok;
    }
    return ruins;
}
