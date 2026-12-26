/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 autores do SNT37 */
/* Codificador das amostras: 4 bits por ponto, previsao linear fixa de ordem 4 por zona e passo adaptado pelo proprio codigo
 * (N. Jayant, 1973). Busca em feixe: guarda os melhores caminhos e escolhe o codigo que erra menos no conjunto.
 * A reconstrucao e a mesma conta de motor/amostras.h, em float, para nao haver deriva. Compilar com -ffp-contract=off. */
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#define FEIXE 24
static const float mult[8] = {0.90f, 0.90f, 0.92f, 0.98f, 1.12f, 1.35f, 1.70f, 2.20f};
typedef struct { float h[4], p; double e; int de; uint8_t c; } No;
static int cmp(const void *a, const void *b) { double x = ((const No *)a)->e - ((const No *)b)->e; return x < 0 ? -1 : x > 0; }
/* x: n pontos; a: previsor; laco: posicao do inicio do laco; estado: 5 floats do decodificador nesse ponto; r: reconstruido */
int codifica(const float *x, int n, const float *a, float passo0, int laco, uint8_t *cod, float *estado, float *r)
{
    static No at[FEIXE], nv[FEIXE * 16];
    int32_t *pai = malloc(sizeof(int32_t) * (size_t)n * FEIXE);
    uint8_t *cd = malloc((size_t)n * FEIXE);
    int na = 1, i, j, k, m;
    float h[4] = {0, 0, 0, 0}, p;
    memset(at, 0, sizeof at);
    at[0].p = passo0;
    for (i = 0; i < n; i++) {
        m = 0;
        for (j = 0; j < na; j++) {
            float v = a[0] * at[j].h[0] + a[1] * at[j].h[1] + a[2] * at[j].h[2] + a[3] * at[j].h[3];
            for (k = 0; k < 16; k++) {
                No *q = &nv[m];
                float d = ((float)(k & 7) + 0.5f) * at[j].p, y = v + (k & 8 ? -d : d), s = at[j].p * mult[k & 7];
                double e = (double)x[i] - y;
                q->h[0] = y; q->h[1] = at[j].h[0]; q->h[2] = at[j].h[1]; q->h[3] = at[j].h[2];
                q->p = s < 3e-5f ? 3e-5f : s > 0.4f ? 0.4f : s;
                q->e = at[j].e + e * e; q->de = j; q->c = (uint8_t)k;
                m++;
            }
        }
        qsort(nv, (size_t)m, sizeof(No), cmp);
        na = m < FEIXE ? m : FEIXE;
        for (j = 0; j < na; j++) { at[j] = nv[j]; pai[(size_t)i * FEIXE + j] = nv[j].de; cd[(size_t)i * FEIXE + j] = nv[j].c; }
    }
    for (i = n - 1, j = 0; i >= 0; i--) { cod[i] = cd[(size_t)i * FEIXE + j]; j = pai[(size_t)i * FEIXE + j]; }
    free(pai); free(cd);
    for (i = 0, p = passo0; i < n; i++) {
        float v = a[0] * h[0] + a[1] * h[1] + a[2] * h[2] + a[3] * h[3], d = ((float)(cod[i] & 7) + 0.5f) * p, y = v + (cod[i] & 8 ? -d : d);
        if (i == laco) { memcpy(estado, h, 16); estado[4] = p; }
        p *= mult[cod[i] & 7]; p = p < 3e-5f ? 3e-5f : p > 0.4f ? 0.4f : p;
        h[3] = h[2]; h[2] = h[1]; h[1] = h[0]; h[0] = y; r[i] = y;
    }
    return 0;
}
