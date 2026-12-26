/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 autores do SNT37 */
/* As rodas com leituras como as do conversor (kit fm1-to-smk37, docs/01, 6.5: repouso ~535, curso 445..640): o filtro
 * de base/bsp/boards/smk37/fm1_input.h (mediana de 3 e media) e base/device/wheels.c, uma leitura a cada 2,4 ms e um
 * passo a cada bloco de audio (2,9 ms). Com -DANTIGO, o que ia no 0.1: serve para mostrar o defeito. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#ifdef ANTIGO
static int32_t filtro, primeira = 1;
static void le(int32_t raw) { filtro += (raw - filtro) / 4; }
static int32_t valor(void) { return filtro; }
static int32_t clamp(int32_t v, int32_t a, int32_t b) { return v < a ? a : v > b ? b : v; }
static int32_t pc, plo, phi, rest;
static void zera(void) { pc = plo = phi = rest = 0; filtro = 0; }
static int32_t passo(int32_t p, uint32_t ms)
{
    int32_t d, b;
    (void)ms;
    if (!pc) pc = p, plo = p - 80, phi = p + 80;
    if (p < plo) plo = p;
    if (p > phi) phi = p;
    d = p - pc;
    if (d > -12 && d < 12) {
        if (++rest > 200) pc += d > 0 ? 1 : d < 0 ? -1 : 0, rest = 0;
        return 0;
    }
    rest = 0;
    b = d > 0 ? (d - 12) * 127 / (phi - pc - 12) : (d + 12) * 127 / (pc - plo - 12);
    return clamp(b, -127, 127);
}
#else
#include "../base/device/wheels.c"
static int32_t h0, h1, acc;
static void le(int32_t raw)
{
    int32_t m = raw > h0 ? (h0 > h1 ? h0 : raw > h1 ? h1 : raw) : (raw > h1 ? raw : h0 > h1 ? h1 : h0);
    h1 = h0;
    h0 = raw;
    acc += (m * 16 - acc) / 4;
}
static int32_t valor(void) { return (acc + 8) / 16; }
static void zera(void) { whl = (__typeof__(whl)){0}; h0 = h1 = acc = 0; }
static int32_t passo(int32_t p, uint32_t ms) { int32_t b, m; whl_step(p, 620, ms, &b, &m); return b; }
#endif

static double t_adc, t_aud, agora;
static double pos;                       /* onde a roda esta, em leituras */
static int ruido = 2, pico_em, pico_val, falhas;
static int32_t bend, bmin, bmax;
static uint32_t semente = 7;
static int sorte(int n) { semente = semente * 1103515245u + 12345u; return (int)((semente >> 16) % (unsigned)n); }
static void anda(double ms, double ate)  /* leva a roda ate la nesse tempo */
{
    double t0 = agora, p0 = pos;
    bmin = 999, bmax = -999;
    while (agora < t0 + ms) {
        agora += 0.1;
        pos = p0 + (ate - p0) * (agora - t0) / ms;
        if (agora >= t_adc) {
            int32_t r = (int32_t)(pos + 0.5) + sorte(2 * ruido + 1) - ruido;
            t_adc += 2.4;
            if (pico_em && !--pico_em) r = pico_val;
            le(r);
        }
        if (agora >= t_aud) {
            t_aud += 128.0 / 44.1;
            if (agora > 480) {
                bend = passo(valor(), (uint32_t)agora);
                bmin = bend < bmin ? bend : bmin;
                bmax = bend > bmax ? bend : bmax;
            }
        }
    }
}
static void liga(double onde) { zera(); agora = t_adc = t_aud = 0; pos = onde; bend = 0; anda(1500, onde); }
static void quer(const char *o, int32_t v, int32_t a, int32_t b)
{
    int ok = v >= a && v <= b;
    printf("  %s %-62s %4d (de %d a %d)\n", ok ? "certo " : "FALHOU", o, (int)v, (int)a, (int)b);
    falhas += !ok;
}

int main(void)
{
    int i;
    liga(535);
    quer("ao ligar, parada: afinada", bend, 0, 0);
    anda(40, 640); anda(200, 640);
    quer("empurrao rapido ate em cima", bend, 118, 127);
    anda(40, 535); anda(200, 535);
    quer("solta: volta a zero", bend, 0, 0);
    anda(1500, 445); anda(200, 445);
    quer("devagar ate embaixo", bend, -127, -118);
    anda(3000, 445);
    quer("segura embaixo por 3 s: nao escapa", bmax, -127, -115);
    anda(60, 535);
    anda(300, 535);
    quer("solta", bend, 0, 0);
    /* a mola nao volta ao mesmo lugar */
    anda(60, 640); anda(60, 549); anda(900, 549);
    quer("a mola para 14 acima: afinada em menos de 1 s", bend, 0, 0);
    anda(60, 445); anda(60, 521); anda(900, 521);
    quer("e 14 abaixo", bend, 0, 0);
    anda(60, 640); anda(100, 640);
    quer("e continua indo ate o fim", bend, 115, 127);
    /* leituras soltas erradas, como as que a base ja filtra nos faders do mesmo multiplexador */
    liga(535);
    for (i = 0; i < 6; i++) {
        pico_em = 5; pico_val = i & 1 ? 0 : 1023;
        anda(300, 535);
        quer("leitura solta errada com a roda parada: nada soa", bmax - bmin, 0, 0);
    }
    anda(60, 640); anda(200, 640);
    quer("depois delas, em cima ainda e o fim do curso", bend, 115, 127);
    anda(60, 445); anda(200, 445);
    quer("e embaixo", bend, -127, -115);
    /* ligado com a roda empurrada */
    liga(640);
    anda(60, 535); anda(2500, 535);
    quer("ligado com a roda em cima, solta: afinada", bend, 0, 0);
    anda(60, 640); anda(200, 640);
    quer("e em cima vale", bend, 115, 127);
    anda(60, 445); anda(200, 445);
    quer("e embaixo", bend, -127, -115);
    liga(505);
    anda(60, 535); anda(6000, 535);
    quer("ligado com a roda um pouco fora, solta: afinada", bend, 0, 0);
    /* aparelho que descansa noutro lugar */
    liga(470); anda(1500, 470);
    quer("repouso em 470 noutro aparelho: afinada", bend, 0, 0);
    anda(60, 570); anda(200, 570);
    quer("e em cima vale", bend, 115, 127);
    /* meia volta segura */
    liga(535);
    anda(100, 590); anda(2500, 590);
    quer("meio curso seguro por 2,5 s: nao escorrega", bmin, 60, 127);
    anda(60, 535); anda(300, 535);
    for (i = 0; i < 200; i++)            /* muitas vezes seguidas: sempre responde */ {
        anda(50, i & 1 ? 640 : 445);
        anda(30, i & 1 ? 640 : 445);
        if (abs(bend) < 105) { quer("repetida", bend, 105, 127); break; }
        anda(50, 535 + sorte(21) - 10); anda(600, pos);
        if (bend) { quer("repetida, solta", bend, 0, 0); break; }
    }
    if (i == 200) quer("200 vezes seguidas, ruido e mola variando", 200, 200, 200);
    printf(falhas ? "%d falharam\n" : "rodas: tudo certo\n", falhas);
    return falhas != 0;
}
