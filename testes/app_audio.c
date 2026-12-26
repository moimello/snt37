// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 autores do SNT37
// A interrupcao do audio (base/device/audio_watch.h) contra um DMA simulado: de quem e a culpa de cada bloco atrasado, e
// quantos blocos deixam de ser calculados. Tempo em us; o DMA troca de metade a cada BLOCO.
#include <stdio.h>
#include <string.h>
#include "plat.h"
#define BLOCO 2902u
static uint32_t agora, pend_visto, feitos[64], custo, gravando, alivios;
#define AW_FREE() ((agora / BLOCO) & 1u)
#define AW_ACK() (pend_visto = agora / BLOCO)              /* apaga o aviso, mesmo o que subiu durante a conta */
#define AW_TICKS() agora
#define AW_PER_US 1u
#define AW_MS() (agora / 1000u)
#define AW_BUDGET BLOCO
#define AW_WRITING() gravando
#define AW_RENDER(h) ((void)(h), feitos[agora / BLOCO]++, agora += custo)
#define AW_SHED() (alivios++, custo = custo > BLOCO * 9u / 10u ? BLOCO / 2u : custo)
#include "../base/device/audio_watch.h"
static int erros;
static void ve(const char *n, long tem, long quer)
{
    if (tem != quer) {
        printf("FALHOU %s: %ld, esperado %ld\n", n, tem, quer);
        erros++;
    }
}
static void zera(void)
{
    memset(&pa_now, 0, sizeof pa_now);
    memset(&aw, 0, sizeof aw);
    memset(feitos, 0, sizeof feitos);
    agora = pend_visto = gravando = alivios = 0;
    custo = BLOCO * 12u / 100u;
}
/* roda ate o bloco "ate"; no bloco "b" a conta custa pct, e a chamada espera "preso" us alem do comeco dele */
static void corre(uint32_t ate, uint32_t b, uint32_t pct, uint32_t preso, int grava)
{
    int fez = 0;
    while (agora / BLOCO < ate) {
        uint32_t n = pend_visto + 1u;
        if (agora < n * BLOCO)
            agora = n * BLOCO;
        gravando = 0;
        custo = BLOCO * 12u / 100u;
        if (!fez && agora / BLOCO >= b) {
            fez = 1;
            custo = BLOCO * pct / 100u;
            agora += preso;
            gravando = (uint32_t)grava;
        }
        audio_half();
    }
}
static int faltam(uint32_t de, uint32_t ate)
{
    int n = 0;
    for (; de < ate; de++)
        n += !feitos[de];
    return n;
}
int main(void)
{
    zera();
    corre(20, 5, 12, 0, 0);
    ve("tranquilo: falhas", pa_now.late, 0);
    ve("tranquilo: sem calcular", faltam(1, 20), 0);
    zera();                                              /* a conta estoura: e dela a culpa, e o seguinte nao se perde */
    corre(20, 5, 104, 0, 0);
    ve("104 %: falhas", pa_now.late, 1);
    ve("104 %: causa", pa_now.why, AUDIO_LATE);
    ve("104 %: carga da causa", pa_now.why_pct >= 103 && pa_now.why_pct <= 104, 1);
    ve("104 %: esperas", pa_now.held, 0);
    ve("104 %: sem calcular", faltam(1, 20), 0);
    ve("104 %: alivios", alivios, 1);
    zera();                                              /* a conta e curta e comecou tarde (interrupcoes presas) */
    corre(20, 5, 12, BLOCO * 95u / 100u, 0);
    ve("espera: falhas", pa_now.late, 1);
    ve("espera: causa", pa_now.why, AUDIO_HELD);
    ve("espera: carga", pa_now.why_pct >= 11 && pa_now.why_pct <= 12, 1);
    ve("espera: atraso", pa_now.why_held >= 94 && pa_now.why_held <= 95, 1);
    ve("espera: sem calcular", faltam(1, 20), 0);
    corre(30, 25, 104, 0, 0);                            /* a falha de verdade toma o lugar */
    ve("falha depois da espera: causa", pa_now.why, AUDIO_LATE);
    corre(40, 35, 12, BLOCO * 95u / 100u, 0);            /* e a espera nao apaga a falha: era o "F12" da 0.3 */
    ve("espera depois da falha: causa", pa_now.why, AUDIO_LATE);
    ve("espera depois da falha: carga", pa_now.why_pct >= 103, 1);
    ve("as tres: falhas", pa_now.late, 3);
    ve("as tres: esperas", pa_now.held, 2);
    zera();                                              /* presa por 3,3 blocos: buraco, mesmo sem cruzar a troca */
    corre(20, 5, 12, BLOCO * 3u + BLOCO * 30u / 100u, 0);
    ve("presa por blocos inteiros: falhas", pa_now.late, 1);
    ve("presa por blocos inteiros: causa", pa_now.why, AUDIO_HELD);
    zera();                                              /* 18 ms apagando a flash, no silencio: nao e falha do som */
    corre(20, 5, 12, BLOCO * 6u + BLOCO * 95u / 100u, 1);
    ve("gravacao: falhas", pa_now.late, 0);
    ve("gravacao: causa", pa_now.why, AUDIO_OK);
    ve("gravacao: o seguinte sai", faltam(12, 20), 0);
    if (!erros)
        printf("audio: certo\n");
    return erros != 0;
}
