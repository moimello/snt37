/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 autores do SNT37 */
/* O motor com uma janela para os testes: inclui a unidade inteira, para olhar o que e static sem mexer nela. */
#include "motor.c"
int olho_soando(int p, uint8_t *notas);
int olho_canal(int p);
int olho_soando(int p, uint8_t *notas)
{
    int i, n = 0;
    for (i = 0; i < VOZES; i++)
        if (pt[p].canal >= 0 && vz[i].canal == pt[p].canal && (vz[i].estado == V_PRESA || vz[i].estado == V_PEDAL))
            notas[n++] = (uint8_t)vz[i].nota;
    return n;
}
int olho_canal(int p) { return pt[p].canal; }
