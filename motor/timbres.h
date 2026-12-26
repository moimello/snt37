/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 autores do SNT37 */
/* Os oito timbres, em numeros. Nomes em CP1252 (\xe9 = e agudo, \xed = i agudo, \xd3 = O agudo). */
#pragma once

enum { T_PIANO, T_ELETRICO, T_ORGAO, T_METAIS, T_ARCOS, T_PAD, T_SINO, T_SOLO };
static const char *const nomes[MT_TIMBRES] = {
    "Piano Nave", "El\xe9trico FM", "\xd3rg\xe3o Rodas", "Metais Sol", "Arcos", "Pad Vig\xedlia", "Sino Aurora", "Solo Vento",
};
/* ganho de cada timbre (calibrado por testes/som_medidas.py) e quanto manda ao reverb com mt_reverb = 1 */
static const float t_ganho[MT_TIMBRES] = {1.328f, 0.933f, 0.426f, 0.805f, 1.474f, 1.833f, 1.623f, 2.528f};
static const float t_envio[MT_TIMBRES] = {0.40f, 0.50f, 0.34f, 0.40f, 0.60f, 0.90f, 0.75f, 0.50f};

/* vozes de serra: quatro serras (duas a esquerda, duas a direita), filtro por lado, envelopes, deriva por serra */
typedef struct {
    float des[4];                    /* desafinacao, cents */
    float oit;                       /* nivel do par uma oitava acima, que entra devagar */
    float ata, dec, sus, sol;        /* s, s, 0..1, s */
    float hz, trilho, env;           /* corte com env 0 na nota 60; acompanha a nota (0..1); abertura, oitavas */
    float fata, fdec, fsus;
    float k;                         /* 1/Q do filtro */
    float vib, vibhz, vibatraso;     /* cents, Hz, s */
    float deriva;                    /* cents: cada serra passeia sozinha */
    float balanco;                   /* oitavas: o corte passeia */
    float ruata, rusus;              /* sopro/arco: no ataque e sustentado */
    float vamp, vfil;                /* peso da velocity no volume e no filtro */
    float queda;                     /* cents: entra abaixo do tom e sobe */
    uint8_t polos4, mono;
} Serra;

static const Serra t_serra[] = {
    /* metais */ {{-7, 5, 8, -4}, 0, 0.022f, 0.7f, 0.80f, 0.16f, 700, 0.55f, 2.6f, 0.045f, 0.55f, 0.62f, 1.05f,
                  0, 5.4f, 0.5f, 2.5f, 0.05f, 0.05f, 0.0f, 0.55f, 0.9f, -28, 1, 0},
    /* arcos  */ {{-9, 4, 8, -5}, 0, 0.15f, 1.2f, 0.88f, 0.38f, 1500, 0.45f, 1.1f, 0.16f, 1.2f, 0.75f, 1.5f,
                  6.5f, 5.3f, 0.35f, 5.0f, 0.22f, 0.32f, 0.055f, 0.5f, 0.7f, -14, 0, 0},
    /* pad    */ {{-10, 4, 9, -6}, 0.16f, 1.5f, 3.0f, 0.92f, 1.15f, 430, 0.35f, 1.35f, 2.4f, 4.0f, 0.70f, 1.25f,
                  1.5f, 4.3f, 1.2f, 6.0f, 0.45f, 0.06f, 0.025f, 0.35f, 0.4f, 0, 0, 0},
    /* solo   */ {{-6, 1, 7, -2}, 0, 0.010f, 0.9f, 0.88f, 0.14f, 900, 0.65f, 1.9f, 0.012f, 0.6f, 0.60f, 0.85f,
                  7.0f, 5.6f, 0.45f, 1.5f, 0.05f, 0.06f, 0.010f, 0.4f, 0.8f, 0, 1, 1},
};

/* barras do orgao: semitons a partir da nota e registro (0..8, 3 dB por passo) */
static const int8_t t_barra_st[9] = {-12, 7, 0, 12, 19, 24, 28, 31, 36};
static const int8_t t_barra[9] = {8, 7, 8, 5, 3, 3, 0, 1, 3};

/* sino: razao, peso, queda (1/s) na nota 60 */
static const float t_sino[][3] = {
    {1.0f, 1.0f, 0.75f}, {2.0f, 0.50f, 1.1f}, {3.0f, 0.24f, 1.8f}, {4.07f, 0.50f, 2.3f}, {5.43f, 0.17f, 3.6f},
    {6.79f, 0.27f, 5.0f}, {9.21f, 0.17f, 9.0f}, {12.6f, 0.13f, 17.0f}, {0.5f, 0.10f, 1.4f},
};
