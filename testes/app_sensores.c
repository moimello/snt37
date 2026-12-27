// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 autores do SNT37
// F4: o pedal mexendo nos outros sensores, na varredura de verdade (base/bsp/boards/smk37/fm1_input.h). As leituras entram
// como o conversor as entrega: 24 por ciclo de 2,4 ms. O tamanho do empurrao e inventado: no aparelho ainda nao foi medido.
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "fm1_input.h"
#include "../base/device/wheels.c"
static int erros, fader[4] = {800, 800, 800, 800}, roda[2] = {535, 625}, padv[16], pedal = 985, empurra;
static uint32_t ms10;
static void ve(const char *n, long tem, long min, long max)
{
    if (tem < min || tem > max) {
        printf("FALHOU %s: %ld, esperado %ld..%ld\n", n, tem, min, max);
        erros++;
    }
}
static int lim(int v) { return v < 0 ? 0 : v > 1023 ? 1023 : v; }
static int32_t pitch, modu;
static void ciclo(void)
{
    uint32_t s;
    for (s = 0; s < 24; s++) {
        uint32_t a = s / 3, c = s % 3;
        int v = c < 2 ? 50 + padv[SMK_PADMUX[a] + 8 * c] + empurra : a < 4 ? fader[SMK_FADMUX[a]] - empurra : a < 6 ? roda[a - 4] + empurra / 2
              : a == 6 ? pedal : 700;
        smk__analog(s, (uint32_t)lim(v));
    }
    ms10 += 24;
#ifndef ANTIGO
    if (fm1_in.ped_moves && fm1_in.ped_ago * 12 / 5 < 80)
        whl_hold(ms10 / 10);
    else
#endif
        whl_step(fm1_in.wheel[0], fm1_in.wheel[1], ms10 / 10, &pitch, &modu);
}
static void anda(int n) { while (n--) ciclo(); }
static uint32_t bateu(void) { uint32_t p = fm1_in.pnotes_pressed; fm1_in.pnotes_pressed = 0; return (uint32_t)__builtin_popcount(p); }
// pisa ou solta; o empurrao comeca com o pedal (ou "antes" ciclos), dura n ciclos e some
static void pisa(int leitura, int quanto, int antes, int n)
{
    empurra = quanto;
    anda(antes);
    pedal = leitura;
    anda(n);
    empurra = 0;
}
int main(void)
{
    int i, f, p, m, c;
    for (i = 0; i < 16; i++)
        fm1_in.pad_base[i] = 100;
    anda(500);
    ve("repouso: pitch", pitch, 0, 0);
    (void)bateu();
    f = fm1_in.fader[0];
    c = whl.centre;
    for (i = 0; i < 40; i++) {                   // pisa e solta com empurroes de 40 a 160, de 1 a 12 ciclos (ate 29 ms)
        pisa(i & 1 ? 985 : 60, 40 + i % 4 * 40, 0, 1 + i % 12);
        ve("pads parados", (long)bateu(), 0, 0);
        ve("fader parado", fm1_in.fader[0], f - 1, f + 1);
        ve("pitch parado", pitch, 0, 0);
        anda(40);
        ve("pads parados, depois", (long)bateu(), 0, 0);
        ve("fader parado, depois", fm1_in.fader[0], f - 1, f + 1);
        ve("pitch parado, depois", pitch, 0, 0);
        ve("modulacao parada", modu, 0, 0);
    }
    ve("centro da roda", whl.centre, c - 1, c + 1);
#ifndef ANTIGO
    ve("medida: faders", fm1_in.ped_dev[0], 155, 165);
    ve("medida: rodas", fm1_in.ped_dev[1], 75, 85);
    ve("medida: pads", fm1_in.ped_dev[2], 155, 170);
    ve("medida: quantas pisadas", fm1_in.ped_moves, 40, 40);
#endif
    // pads de verdade no meio da janela
    for (i = 0; i < 16; i++) {
        pisa(60, 80, 0, 1);
        padv[i] = 550;                           // firme: entra na hora
        anda(5);
        ve("pad firme durante o pedal", (long)bateu(), 1, 1);
        padv[i] = 0;
        anda(60);
        ve("pad firme: so uma vez", (long)bateu(), 0, 0);
        ve("pad firme: soltou", fm1_in.pad_st[i], 0, 0);
        pisa(985, 80, 0, 1);
        padv[i] = 90;                            // leve e segurado: entra quando a janela acaba
        anda(22);
        ve("pad leve segurado", (long)bateu(), 1, 1);
        padv[i] = 0;
        anda(60);
        ve("pad leve: soltou", fm1_in.pad_st[i], 0, 0);
    }
    // sem pedal, tudo como antes
    padv[3] = 40;
    anda(4);
    ve("pad leve sem pedal", (long)bateu(), 1, 1);
    padv[3] = 0;
    fader[1] = 200;
    anda(60);
    ve("fader anda", fm1_in.fader[1], 24, 26);
    roda[0] = 460;
    anda(60);
    ve("roda anda", pitch, -127, -80);
    // meio pedal devagar nao conta como pisada
    m = fm1_in.ped_moves + 0;
    for (p = pedal; p > 100; p -= 20)
        pedal = p, ciclo();
    ve("devagar nao congela", fm1_in.ped_moves, m, m);
    // F6: uma tecla batida enquanto a varredura estava parada (18 ms apagando a flash) sai com forca media
    {
        uint32_t t = 1000000u * FM1_TICKS_PER_US, a = SMK_KEYC[12][0], b = SMK_KEYC[12][1], c1 = SMK_KEYC[13][0], c2 = SMK_KEYC[13][1];
        for (i = 0; i < 20; i++, t += 1600u * FM1_TICKS_PER_US)
            smk__keys(t);
        t += 18000u * FM1_TICKS_PER_US;
        fm1_in.raw[a >> 4] |= 1u << (a & 15u);
        fm1_in.raw[b >> 4] |= 1u << (b & 15u);
        smk__keys(t);
        ve("batida durante a gravacao: soa", (long)(fm1_in.keys >> 12 & 1u), 1, 1);
        ve("batida durante a gravacao: forca media", fm1_in.key_vel[12], 60, 100);
        t += 1600u * FM1_TICKS_PER_US;                // e com a varredura andando, a forca de sempre
        fm1_in.raw[c1 >> 4] |= 1u << (c1 & 15u);
        smk__keys(t);
        t += 1600u * FM1_TICKS_PER_US;
        fm1_in.raw[c2 >> 4] |= 1u << (c2 & 15u);
        smk__keys(t);
        ve("batida forte normal", fm1_in.key_vel[13], 100, 127);
    }
    if (!erros)
        printf("sensores: certo\n");
    return erros != 0;
}
