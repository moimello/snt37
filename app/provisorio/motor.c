/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 autores do SNT37 */
/* Motor provisorio: cumpre o contrato de motor/motor.h com uma onda simples por voz, para o app compilar e ser testado
 * sem o motor de verdade (compilar.sh --provisorio). Nao e o som do SNT37. */
#include "motor.h"
#include "fastmath.h"
#define VOZES 24
static struct { uint8_t viva, solta, segura, parte, timbre, origem; int16_t tecla; uint32_t idade; float f, passo, nivel, alvo; } v[VOZES];
static int timbre[MT_PARTES], oit[MT_PARTES], tom, pedal[2];
static float vol[MT_PARTES], bend;
static uint32_t idade;
static const char *const NOME[MT_TIMBRES] = {"Piano", "El\xE9trico 80", "\xD3rg\xE3o", "Metais", "Cordas", "Pad", "Bells", "Solo"};
void mt_inicia(const uint8_t *b, uint32_t n) { (void)b; (void)n; mt_silencio(); timbre[1] = -1; tom = 0; bend = 0; pedal[0] = pedal[1] = 0; }
int mt_timbres(void) { return MT_TIMBRES; }
const char *mt_nome(int t) { return t >= 0 && t < MT_TIMBRES ? NOME[t] : ""; }
void mt_parte(int p, int t) { timbre[p] = t; }
void mt_nivel(int p, float x) { vol[p] = x; }
void mt_oitava(int p, int o) { oit[p] = o; }
void mt_brilho(int p, float x) { (void)p; (void)x; }
void mt_reverb(int p, float x) { (void)p; (void)x; }
void mt_tom(int s) { tom = s; }
void mt_eq(float g, float m, float a) { (void)g; (void)m; (void)a; }
void mt_bend(float s) { bend = s; }
void mt_mod(float x) { (void)x; }
void mt_silencio(void) { int i; for (i = 0; i < VOZES; i++) v[i].viva = 0; }
void mt_pedal(int o, int l)
{
    int i;
    pedal[o] = l;
    for (i = 0; !l && i < VOZES; i++)
        if (v[i].viva && v[i].origem == o && v[i].segura)
            v[i].segura = 0, v[i].solta = 1;
}
void mt_nota(int o, int n, int vel)
{
    int i, p, a;
    for (i = 0; i < VOZES; i++)
        if (v[i].viva && !v[i].solta && !v[i].segura && v[i].origem == o && v[i].tecla == n) {
            if (pedal[o] && !vel) v[i].segura = 1; else v[i].solta = 1;
        }
    for (p = 0; vel && p < MT_PARTES; p++) {
        if (timbre[p] < 0) continue;
        for (a = 0, i = 1; i < VOZES; i++)
            if (!v[i].viva ? v[a].viva : v[a].viva && v[i].idade < v[a].idade) a = i;
        v[a].viva = 1; v[a].solta = v[a].segura = 0; v[a].parte = (uint8_t)p; v[a].timbre = (uint8_t)timbre[p];
        v[a].origem = (uint8_t)o; v[a].tecla = (int16_t)n; v[a].idade = ++idade; v[a].f = v[a].nivel = 0;
        v[a].passo = 440.0f * fm_exp2f((float)(n + tom + 12 * oit[p] - 69) / 12.0f) / 44100.0f;
        v[a].alvo = 0.12f * (float)vel / 127.0f;
    }
}
int mt_vozes(void) { int i, n = 0; for (i = 0; i < VOZES; i++) n += v[i].viva; return n; }
void mt_render(int32_t *lr, int q)
{
    int i, k;
    float b = fm_exp2f(bend / 12.0f);
    for (k = 0; k < 2 * q; k++) lr[k] = 0;
    for (i = 0; i < VOZES; i++) {
        float g = 8388607.0f;
        if (!v[i].viva) continue;
        g *= vol[v[i].parte];
        for (k = 0; k < q; k++) {
            float s;
            v[i].nivel += ((v[i].solta ? 0.0f : v[i].alvo) - v[i].nivel) * (v[i].solta ? 0.0004f : 0.004f);
            v[i].f += v[i].passo * b; if (v[i].f >= 1.0f) v[i].f -= 1.0f;
            s = fm_sinf(v[i].f * FM_TWO_PI); s = s + 0.1f * (float)v[i].timbre * s * s * s;
            lr[2 * k] += (int32_t)(s * v[i].nivel * g); lr[2 * k + 1] = lr[2 * k];
        }
        if (v[i].solta && v[i].nivel < 0.0002f) v[i].viva = 0;
    }
}
