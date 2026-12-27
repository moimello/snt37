/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 autores do SNT37 */
/* Uso ao acaso do contrato inteiro, com ASan/UBSan: nada fora do lugar, nada preso no fim, saida sempre dentro do teto. */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "../motor/motor.h"
static uint32_t s;
/* o segundo nucleo: um fio de verdade (compile com -DMT_FIOS -pthread; TSan acusa qualquer dado dividido), ou falso */
#ifdef MT_FIOS
#include <pthread.h>
#include <semaphore.h>
static sem_t vai, veio;
static void (*volatile trab)(uint32_t);
static uint32_t targ;
static void *fio(void *x) { for (;;) { sem_wait(&vai); trab(targ); sem_post(&veio); } return x; }
static int roda(void (*f)(uint32_t), uint32_t a) { trab = f; targ = a; sem_post(&vai); return 1; }
static int espera(void) { sem_wait(&veio); return 0; }
#else
static unsigned cont;
static int fez;
static int roda(void (*f)(uint32_t), uint32_t a) { fez = cont++ % 7 != 3; if (!fez && cont % 2) return 0; if (fez) f(a); return 1; }     /* as vezes recusa, as vezes perde */
static int espera(void) { return fez ? 0 : -1; }
#endif
static uint32_t ac(uint32_t n) { s = s * 1103515245u + 12345u; return (s >> 12) % n; }
int main(int argc, char **argv)
{
    int rodadas = argc > 1 ? atoi(argv[1]) : 60, r, i, ruins = 0;
    static int32_t b[2 * 512];
    static uint32_t bc[200000];
    FILE *arq = argc > 2 ? fopen(argv[2], "rb") : 0;
    uint32_t nb = arq ? (uint32_t)fread(bc, 1, sizeof bc, arq) : 0;
#ifdef MT_FIOS
    { pthread_t t; sem_init(&vai, 0, 0); sem_init(&veio, 0, 0); pthread_create(&t, 0, fio, 0); }
#endif
    for (r = 0; r < rodadas; r++) {
        uint8_t presa[2][128] = {{0}};
        int pior = 0, resto = 0, pico = 0;
        s = 777u + (uint32_t)r * 7919u;
        mt_inicia((const uint8_t *)(r % 4 == 3 ? 0 : bc), nb);   /* uma rodada em quatro sem banco */
        if (r & 1) mt_dupla(roda, espera);
        for (i = 0; i < 3000; i++) {
            int o = (int)ac(2), n = 36 + (int)ac(61), q, k, f = 1 + (int)ac(300);
            switch (ac(29)) {
            case 0: case 1: mt_parte((int)ac(4), (int)ac(9) - 1); break;
            case 2: mt_oitava((int)ac(4), (int)ac(5) - 2); break;
            case 3: mt_tom((int)ac(13) - 6); break;
            case 4: case 5: mt_pedal(o, (int)ac(2)); break;
            case 6: mt_nivel((int)ac(4), (float)ac(101) / 100.0f); break;
            case 7: mt_brilho((int)ac(4), (float)ac(101) / 100.0f); break;
            case 8: mt_reverb((int)ac(4), (float)ac(101) / 100.0f); break;
            case 9: mt_eq((float)ac(25) - 12, (float)ac(25) - 12, (float)ac(25) - 12); break;
            case 10: mt_bend((float)ac(401) / 100.0f - 2); break;
            case 11: mt_mod((float)ac(101) / 100.0f); break;
            case 13: if (!ac(20)) mt_alivia(); break;
            case 12: if (!ac(40)) { mt_silencio(); } break;
            case 25: mt_ataque((int)ac(4), (float)ac(101) / 100.0f); break;
            case 26: mt_solta((int)ac(4), (float)ac(101) / 100.0f); break;
            case 27: mt_origem((int)ac(4), 1 + (int)ac(3)); break;
            case 28: mt_curva((int)ac(4), (int)ac(MT_CURVAS)); break;
            default:
                if (presa[o][n] && ac(3)) { mt_nota(o, n, 0); presa[o][n] = 0; }
                else { mt_nota(o, n, 1 + (int)ac(127)); presa[o][n] = 1; }
            }
            mt_render(b, f);
            for (k = 0; k < 2 * f; k++) { q = abs(b[k]); if (q > pico) pico = q; }
        }
        for (i = 0; i < 256; i++) mt_nota(i >> 7, i & 127, 0);
        mt_pedal(0, 0); mt_pedal(1, 0);
        for (i = 0; i < 60 * 44100 / 512; i++) mt_render(b, 512);        /* a soltura vai ate oito vezes a do timbre */
        for (i = 0; i < 1024; i++) if (abs(b[i]) > resto) resto = abs(b[i]);
        if (mt_vozes() || resto > 900 || pico > 7500000) { ruins++; printf("rodada %d: vozes %d resto %d pico %.3f\n", r, mt_vozes(), resto, pico / 8388607.0); }
        (void)pior;
    }
    printf("fuzz: %d rodadas de 3000 eventos, %d ruins\n", rodadas, ruins);
    return ruins != 0;
}
