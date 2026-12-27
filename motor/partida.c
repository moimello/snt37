/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 autores do SNT37 */
/* As tabelas do motor, calculadas uma vez ao ligar. Unidade a parte porque no aparelho o motor inteiro e copiado para a RAM, e isto,
 * que so roda na partida, fica na flash. No computador motor.c inclui este arquivo, e sozinho ele nao gera nada. */
#if defined(__PI32V2__) || defined(MT_DENTRO)
#include "motor.h"
#include "mat.h"
#include "partida.h"

void mt_tabelas(const Tabelas *t)
{
    static const float mult[8] = {0.90f, 0.90f, 0.92f, 0.98f, 1.12f, 1.35f, 1.70f, 2.20f};
    int i;
    for (i = 0; i <= 4096; i++)                            /* um seno inteiro; ver SENO_B */
        t->senos[i] = m_sen((uint32_t)i << 20);
    for (i = 0; i < 9; i++)                                /* registros do orgao, 3 dB por passo */
        t->barra[i] = t->registro[i] ? 0.040f * m_db(-3.0f * (float)(8 - t->registro[i])) : 0.0f;
    for (i = 0; i < t->rodas; i++) {
        t->roda_w[i] = 440.0f * m_razao((float)(i + 24 - 69)) / (float)MT_TAXA;
        t->roda_fase[i] = (uint32_t)i * 0x9E3779B9u;
    }
    for (i = 0; i < 128; i++)
        t->nota_hz[i] = 440.0f * m_razao((float)(i - 69));
    for (i = 0; i < 16; i++) {                             /* codigos das amostras: quanto soma, em passos, e o proximo passo */
        t->cod[i][0] = ((float)(i & 7) + 0.5f) * (i & 8 ? -1.0f : 1.0f);
        t->cod[i][1] = mult[i & 7];
    }
    for (i = 0; i < 512; i++) {                            /* Catmull-Rom */
        float r = ((float)i + 0.5f) * (1.0f / 512.0f);
        t->peso[i][0] = 0.5f * r * (r * (2.0f - r) - 1.0f);
        t->peso[i][1] = 0.5f * (r * r * (3.0f * r - 5.0f) + 2.0f);
        t->peso[i][2] = 0.5f * r * (r * (4.0f - 3.0f * r) + 1.0f);
        t->peso[i][3] = 0.5f * r * r * (r - 1.0f);
    }
}
#endif
