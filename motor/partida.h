/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 autores do SNT37 */
/* O que partida.c preenche: enderecos das tabelas de motor.c */
#pragma once
#include <stdint.h>
typedef struct {
    float *senos, *barra, *roda_w, *nota_hz, (*cod)[2], (*peso)[4];
    uint32_t *roda_fase;
    const int8_t *registro;
    int rodas;
} Tabelas;
void mt_tabelas(const Tabelas *t);
