/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 autores do SNT37 */
/* Cenarios de ataque para testes/som_ataque.py. Imprime, por bloco de 128 quadros, as contagens dos nucleos; e, num filho por bloco,
 * larga em PASTA/k quantas vezes cada linha do motor rodou (gcov). O resultado nao depende do compilador do computador.
 * Uso: BANCO PASTA cenario blocos notas velhas timbres... ; cenario 0 acorde, 1 rajada. PASTA "-": so as contagens */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include "motor.h"
#define N 31
extern unsigned long mt_conta[];
extern unsigned mt_atraso[2] __attribute__((weak));
int mt_fila(void) __attribute__((weak));
void __gcov_reset(void);
void __gcov_dump(void);
static int32_t b[256];
static const int ac[] = {48, 52, 55, 60, 64, 67, 72, 76, 79, 84};
static int cen, n, presa[37];
static unsigned s = 7;

static void passo(int k)                                   /* as notas de um bloco, e o bloco */
{
    int i;
    if (cen == 0) {
        for (i = 0; i < n && k == 0; i++) mt_nota(0, ac[i], 100);
    } else {                                               /* 3 a 8 teclas novas por bloco, soltas 6 blocos depois, e as 37 de uma vez a cada 0,4 s; o outro teclado junto */
        int novas = k % 140 == 70 ? 37 : k % 140 > 74 && k % 140 < 90 ? 0 : 3 + (int)((s = s * 1103515245u + 12345u) >> 16) % 6;
        for (i = 0; i < 37; i++) if (presa[i] && --presa[i] == 0) mt_nota(0, 48 + i, 0);
        for (i = 0; i < novas; i++) {
            int t = novas == 37 ? i : (int)((s = s * 1103515245u + 12345u) >> 16) % 37;
            if (!presa[t]) { mt_nota(0, 48 + t, 60 + (int)(s >> 20) % 60); presa[t] = 6; }
        }
        if (k % 25 == 0) for (i = 0; i < 5; i++) mt_nota(1, 36 + ac[i] - 48 + k % 12, 90);
        if (k % 25 == 20) for (i = 0; i < 5; i++) mt_nota(1, 36 + ac[i] - 48 + (k - 20) % 12, 0);
        if (k % 300 == 299) mt_pedal(0, 0);
        if (k % 300 == 10) mt_pedal(0, 1);
    }
    mt_render(b, 128);
}

int main(int c, char **v)
{
    static uint32_t bc[200000];
    FILE *f = fopen(v[1], "rb");
    unsigned nb = f ? (unsigned)fread(bc, 1, sizeof bc, f) : 0;
    int blocos = atoi(v[4]), velhas = atoi(v[6]), i, k, mede = strcmp(v[2], "-") != 0;
    unsigned long ant[N];
    char d[600];
    cen = atoi(v[3]);
    n = atoi(v[5]);
    mt_inicia((const uint8_t *)bc, nb);
    mt_eq(2, -1, 2);
    for (i = 7; i < c; i++) { mt_parte(i - 7, atoi(v[i])); mt_nivel(i - 7, 0.6f); }
    for (i = 0; i < 200; i++) mt_render(b, 128);
    if (velhas) {                                          /* tres acordes de oito notas no pedal */
        mt_pedal(0, 1);
        for (k = 0; k < 3; k++) {
            for (i = 0; i < 8; i++) mt_nota(0, ac[i] + 2 * k - 3, 100);
            for (i = 0; i < 90; i++) mt_render(b, 128);
            for (i = 0; i < 8; i++) mt_nota(0, ac[i] + 2 * k - 3, 0);
        }
    }
    for (k = 0; k < blocos; k++) {
        if (mede) {
            pid_t p;
            fflush(stdout);
            if ((p = fork()) == 0) {
                snprintf(d, sizeof d, "%s/%d", v[2], k);
                setenv("GCOV_PREFIX", d, 1);
                setenv("GCOV_PREFIX_STRIP", "99", 1);
                __gcov_reset();
                passo(k);
                __gcov_dump();
                _exit(0);
            }
            waitpid(p, 0, 0);
        }
        for (i = 0; i < N; i++) ant[i] = mt_conta[i];
        passo(k);
        printf("B");
        for (i = 0; i < N; i++) printf(" %lu", mt_conta[i] - ant[i]);
        printf(" %d %d\n", mt_vozes(), mt_fila ? mt_fila() : 0);
    }
    for (i = 0; i < 128; i++) { mt_nota(0, i, 0); mt_nota(1, i, 0); }
    mt_pedal(0, 0);
    for (i = 0; i < 3500; i++) mt_render(b, 128);
    printf("F %d %u %u\n", mt_vozes(), mt_atraso ? mt_atraso[0] : 0, mt_atraso ? mt_atraso[1] : 0);
    fflush(stdout);
    _exit(0);
}
