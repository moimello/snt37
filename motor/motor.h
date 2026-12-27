/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 autores do SNT37 */
/* Motor de som do SNT37: contrato entre o app (telas, botoes, MIDI) e a sintese. C99, sem alocacao dinamica, sem libc
 * alem do que a base oferece no aparelho. Tudo roda no contexto do audio, menos onde indicado. */
#pragma once
#include <stdint.h>
#define MT_TAXA 44100
#define MT_TIMBRES 8
enum { MT_CIMA, MT_BAIXO, MT_PARTES = 4 };                        /* quatro camadas, 0..3; os dois nomes sao as duas primeiras */
void mt_inicia(const uint8_t *banco, uint32_t tamanho);          /* banco: o arquivo de timbres, na flash */
int  mt_timbres(void);
const char *mt_nome(int timbre);                                 /* CP1252, ate 11 caracteres */
void mt_parte(int parte, int timbre);                            /* -1: parte desligada; notas presas terminam no som antigo */
void mt_nivel(int parte, float v);                               /* 0..1, ganho linear; em 0 a camada nao cria notas novas */
void mt_oitava(int parte, int oitavas);                          /* vale para notas novas */
void mt_brilho(int parte, float v);                              /* 0..1, 0,5 = original */
void mt_reverb(int parte, float v);
/* Por camada, para notas novas. O valor neutro (o que mt_inicia deixa) soa igual a nao chamar. */
void mt_ataque(int parte, float v);                              /* 0..1; 0,5 = o do timbre; 0 = oito vezes mais curto; 1 = oito vezes mais longo */
void mt_solta(int parte, float v);                               /* 0..1; 0,5 = o do timbre; o tempo que a nota leva para sumir, na mesma escala */
enum { MT_DE_SMK = 1, MT_DE_USB = 2, MT_DE_AMBAS = 3 };
void mt_origem(int parte, int quais);                            /* de que teclado a camada toca; neutro: MT_DE_AMBAS */
enum { MT_CURVA_IGUAL, MT_CURVA_LEVE, MT_CURVA_PESADA, MT_CURVA_FIXA, MT_CURVAS };
void mt_curva(int parte, int curva);                             /* como a camada responde a forca; neutro: MT_CURVA_IGUAL. Fixa: sempre 100 */
void mt_tom(int semitons);
void mt_eq(float grave, float medio, float agudo);               /* dB */
void mt_nota(int origem, int nota, int vel);                     /* vel 0: solta; origem 0 = SMK-37, 1 = teclado USB: a mesma nota nas duas nao se corta */
void mt_pedal(int origem, int ligado);
void mt_bend(float semitons);
void mt_mod(float v);                                            /* orgao: Leslie rapido acima da metade; eletrico: tremolo; resto: vibrato */
void mt_silencio(void);                                          /* panico */
#define MT_TEM_ALIVIA
void mt_alivia(void);                                            /* um bloco passou de 90% do tempo: solta vozes fracas */
void mt_render(int32_t *esq_dir, int quadros);                   /* estereo intercalado, na escala que a base espera */
int  mt_vozes(void);
/* Dois nucleos, opcional. roda(f, arg) entrega f(arg) ao outro nucleo e devolve 1, ou 0 se nao pode; espera() volta com 0 quando
 * acabou, ou -1 se o trabalho se perdeu (o motor refaz aqui). Uma entrega por mt_render de 128 quadros. O som e o mesmo com um ou
 * dois; com dois cabem mais notas. mt_dupla(0, 0): um nucleo so (o padrao, e o que mt_inicia deixa). Fora do render. */
void mt_dupla(int (*roda)(void (*f)(uint32_t), uint32_t arg), int (*espera)(void));
