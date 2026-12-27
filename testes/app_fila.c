// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 autores do SNT37
// F5: a fila de entrada da base (base/bsp/chip/usb.c) transborda e se fecha; o MIDI tem de voltar sozinho.
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define RING_PUBLISH() __asm__ volatile("" ::: "memory")
static void fm1_delay_ms(uint32_t ms) { (void)ms; }
#include "usb.c"
static uint8_t midi_usb_lost;
static int usb_host_connected(void) { return 1; }
static int plat_usb_computer(void) { return 0; }
static uint32_t plat_lock(void) { return 0; }
static void plat_unlock(uint32_t f) { (void)f; }
#include "plat_caiu.h"                   // plat_usb_dropped, tirada de plat_fm1.c
int main(void)
{
    int i, erros = 0;
    uint32_t n;
    (void)plat_usb_dropped();
    erros += plat_usb_dropped() != 0;
    for (i = 0; i < 80; i++)
        midi_enqueue(0x643C9009u, 1u);
    n = mi_w;
    midi_enqueue(0x643C9009u, 1u);
    erros += mi_w != n;                  // fechada
    erros += plat_usb_dropped() != 1;    // o app fica sabendo, e solta as notas
    midi_enqueue(0x643D9009u, 1u);
    if (mi_w - mi_r != 1u || midi_in_q[mi_r % MQ] != 0x643D9009u || plat_usb_dropped() != 0)
        erros++;
    printf(erros ? "FALHOU a fila nao voltou (%d)\n" : "fila: certo\n", erros);
    return erros != 0;
}
