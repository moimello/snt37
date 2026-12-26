/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 autores do SNT37 */
/* Ciclos por amostra de cada peca, estimados por testes/som_custo.py (ciclos do laco no codigo do chip mais o controle).
 * Conferencia no aparelho (0.2, dois timbres, todas as teclas + pedal + outro teclado): pico de 83 % com MT_ORCAMENTO 4000. */
#pragma once
#define CUSTO_PARCIAL 12
#define CUSTO_RODA 22
#define CUSTO_LESLIE 230
#define CUSTO_SERRA 150
#define CUSTO_SERRA4 190
#define CUSTO_PAD 190
#define CUSTO_MAGRA 82
#define CUSTO_CAIXA 125
#define CUSTO_FM 70
#define CUSTO_FMAGRA 72              /* depois do ataque; no primeiro meio segundo, uns 110: e a folga entre o orcamento e o teto */
#define CUSTO_FM2 112
#define CUSTO_GRAVADA 152
#define CUSTO_TAP 31
#define CUSTO_BIQ 26
#define CUSTO_CANAL 140
#define CUSTO_FIXO 650               /* reverb, EQ, limitador, ruido, controle */
