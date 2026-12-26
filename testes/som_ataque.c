/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 autores do SNT37 */
/* Cenarios de ataque para testes/som_ataque.py: imprime, por bloco de 128 quadros, as contagens dos nucleos; sob o callgrind, larga
 * tambem um perfil por bloco. Uso: BANCO cenario notas velhas timbres... ; cenario 0 acorde (8 blocos), 1 rajada (quantos blocos: notas) */
#include <stdio.h>
#include <stdlib.h>
#include <valgrind/callgrind.h>
#include "motor.h"
#define N 31
extern unsigned long mt_conta[];
extern unsigned mt_atraso[2] __attribute__((weak));
int mt_fila(void) __attribute__((weak));
static unsigned long ant[N];
static int32_t b[256];
static void bloco(void)
{
    int i;
    mt_render(b, 128);
    CALLGRIND_DUMP_STATS;
    printf("B");
    for (i = 0; i < N; i++) { printf(" %lu", mt_conta[i] - ant[i]); ant[i] = mt_conta[i]; }
    printf(" %d %d\n", mt_vozes(), mt_fila ? mt_fila() : 0);
}
int main(int c, char **v)
{
    static const int ac[] = {48, 52, 55, 60, 64, 67, 72, 76, 79, 84};
    static uint32_t bc[200000];
    FILE *f = fopen(v[1], "rb");
    unsigned nb = f ? (unsigned)fread(bc, 1, sizeof bc, f) : 0, s = 7;
    int cen = atoi(v[2]), n = atoi(v[3]), velhas = atoi(v[4]), i, k, presa[37] = {0};
    mt_inicia((const uint8_t *)bc, nb);
    mt_eq(2, -1, 2);
    for (i = 5; i < c; i++) { mt_parte(i - 5, atoi(v[i])); mt_nivel(i - 5, 0.6f); }
    for (i = 0; i < 200; i++) mt_render(b, 128);
    if (velhas) {                                          /* tres acordes de oito notas no pedal */
        mt_pedal(0, 1);
        for (k = 0; k < 3; k++) {
            for (i = 0; i < 8; i++) mt_nota(0, ac[i] + 2 * k - 3, 100);
            for (i = 0; i < 90; i++) mt_render(b, 128);
            for (i = 0; i < 8; i++) mt_nota(0, ac[i] + 2 * k - 3, 0);
        }
    }
    for (i = 0; i < N; i++) ant[i] = mt_conta[i];
    CALLGRIND_START_INSTRUMENTATION;
    bloco();                                               /* o primeiro perfil sai sem os nomes: descartado */
    if (cen == 0) {
        for (i = 0; i < n; i++) mt_nota(0, ac[i], 100);
        for (k = 0; k < 8; k++) bloco();
    } else {                                               /* rajada: 3 a 8 teclas novas por bloco, soltas 6 blocos depois, e as 37 de uma vez a cada 0,4 s; o outro teclado junto */
        for (k = 0; k < n; k++) {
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
            bloco();
        }
        for (i = 0; i < 128; i++) { mt_nota(0, i, 0); mt_nota(1, i, 0); }
        mt_pedal(0, 0);
        CALLGRIND_STOP_INSTRUMENTATION;
        for (i = 0; i < 3500; i++) mt_render(b, 128);
    }
    printf("F %d %u %u\n", mt_vozes(), mt_atraso ? mt_atraso[0] : 0, mt_atraso ? mt_atraso[1] : 0);
    return 0;
}
