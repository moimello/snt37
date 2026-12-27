/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 autores do SNT37 */
/* Um teclado USB-MIDI toca aqui: quais mensagens sao as notas do musico. Contexto do audio.
 *
 * Um arranjador (Yamaha e parecidos) manda pelo mesmo cabo a mao do musico e o acompanhamento. No modo automatico:
 *   canais 1, 2 e 3    o musico: voz principal, voz dupla (Dual / Duo) e mao esquerda (Split). Todos tocam. A mesma tecla
 *                      costuma vir em dois canais: cada nota guarda quem a segura, soa uma vez e so para quando o
 *                      ultimo canal a solta. Nada que venha num canal solta nota de outro.
 *   canais 4 a 8       tocam se a sessao ainda nao teve nota em 1..3 (um controlador ajustado noutro canal)
 *   canais 9 a 16      acompanhamento e bateria: nao tocam. A excecao e o teclado que so transmite ali: um unico canal
 *                      (nunca o 10), sem outro canal com notas, sem o relogio de um ritmo tocando, por pelo menos um
 *                      segundo e meio e tres notas; dai em diante ele e o canal do musico.
 *   uma nota em 1..3 desfaz a adocao: esse e o musico. Trocar o cabo recomeca a conta.
 * Nos ajustes o canal pode ser fixado (1..16) ou todos menos o 10. */
static struct {
    uint16_t dono[128];                  /* por nota: os canais que a seguram */
    uint16_t pedal;                      /* os canais com o pedal embaixo */
    uint16_t com_notas;                  /* canais que ja mandaram nota nesta sessao */
    int8_t adotado;                      /* canal fora de 1..3 aceito como do musico, ou -1 */
    uint8_t ritmo;                       /* entre Start e Stop */
    uint8_t cand_n;
    int8_t cand;
    uint32_t cand_t;
    int16_t bend_c[16];                  /* as rodas de cada canal: -8192 .. 8191 */
    uint8_t mod_c[16];
    int32_t bend, mod;                   /* o que vale: a maior entre os canais que tocam */
} um;

static void usb_nota(int nota, int vel);  /* som.c */
static void usb_pedal(int ligado);

static uint32_t usb_canais(void)         /* os que tocam agora, um bit por canal */
{
    if (ajustes.canal == CANAL_TODOS)
        return 0xFFFFu & ~(1u << 9);
    if (ajustes.canal != CANAL_AUTO)
        return 1u << (ajustes.canal - 1u);
    return 7u | (um.adotado >= 0 ? 1u << um.adotado : 0u);
}

static void usb_rodas(void)              /* um canal que perdeu a vez leva a roda dele embora */
{
    uint32_t c, ouve = usb_canais();
    int32_t b = 0, m = 0;
    for (c = 0; c < 16u; c++)
        if (ouve >> c & 1u) {
            int32_t x = um.bend_c[c];
            if ((x < 0 ? -x : x) > (b < 0 ? -b : b))
                b = x;
            if (um.mod_c[c] > m)
                m = um.mod_c[c];
        }
    um.bend = b;
    um.mod = m;
}

static void usb_solta_canais(uint32_t canais, int com_pedal)   /* notas que so esses canais seguram */
{
    int n;
    for (n = 0; n < 128; n++)
        if (um.dono[n] & canais) {
            um.dono[n] &= (uint16_t)~canais;
            if (!um.dono[n])
                usb_nota(n, 0);
        }
    if (com_pedal && (um.pedal & canais)) {
        um.pedal &= (uint16_t)~canais;
        if (!um.pedal)
            usb_pedal(0);
    }
}

static void usb_zera(void)               /* o cabo saiu, o canal mudou: nada fica preso, a sessao recomeca */
{
    uint32_t c;
    usb_solta_canais(0xFFFFu, 1);
    um.com_notas = 0;
    um.adotado = um.cand = -1;
    um.cand_n = um.ritmo = 0;
    for (c = 0; c < 16u; c++)
        um.bend_c[c] = um.mod_c[c] = 0;
    um.bend = um.mod = 0;
}

static void usb_escuta(int ch, uint32_t ms)   /* automatico: uma nota chegou no canal ch */
{
    um.com_notas |= (uint16_t)(1u << ch);
    if (ch < 3) {
        if (um.adotado >= 0) {
            usb_solta_canais(1u << um.adotado, 1);
            um.adotado = -1;
        }
        return;
    }
    if (um.adotado >= 0) {
        if (ch != um.adotado && ch >= 8 && um.adotado >= 8) {   /* outro canal alto: era um acompanhamento */
            usb_solta_canais(1u << um.adotado, 1);
            um.adotado = -1;
        }
        return;
    }
    if (um.com_notas & 7u)
        return;
    if (ch < 8) {
        um.adotado = (int8_t)ch;
        return;
    }
    if (ch == 9 || um.ritmo || um.com_notas != 1u << ch)
        return;
    if (um.cand != ch) {
        um.cand = (int8_t)ch;
        um.cand_t = ms;
        um.cand_n = 0;
    }
    if (um.cand_n < 255u)
        um.cand_n++;
    if (um.cand_n > 3u && ms - um.cand_t >= 1500u)
        um.adotado = (int8_t)ch;
}

static void usb_mensagem(uint32_t pkt, uint32_t ms)
{
    uint32_t st = (pkt >> 8) & 0xFFu, d1 = (pkt >> 16) & 0x7Fu, d2 = (pkt >> 24) & 0x7Fu, bit;
    int ch = (int)(st & 15u);
    if (st >= 0xF0u) {
        if (st == 0xFAu || st == 0xFBu)
            um.ritmo = 1;
        else if (st == 0xFCu)
            um.ritmo = 0;
        return;
    }
    bit = 1u << ch;
    st &= 0xF0u;
    if (st == 0x90u && d2) {
        if (ajustes.canal == CANAL_AUTO)
            usb_escuta(ch, ms), usb_rodas();
        if (!(usb_canais() & bit))
            return;
        if (!um.dono[d1])
            usb_nota((int)d1, (int)d2);
        else if (um.dono[d1] & bit) {    /* a mesma tecla de novo sem a soltura: toca outra vez */
            usb_nota((int)d1, 0);
            usb_nota((int)d1, (int)d2);
        }
        um.dono[d1] |= (uint16_t)bit;
        return;
    }
    if (st == 0x80u || st == 0x90u) {    /* vale mesmo se o canal deixou de tocar: so solta o que ele segurava */
        if (um.dono[d1] & bit) {
            um.dono[d1] &= (uint16_t)~bit;
            if (!um.dono[d1])
                usb_nota((int)d1, 0);
        }
        return;
    }
    if (st == 0xE0u || (st == 0xB0u && d1 == 1u)) {   /* guardadas mesmo de um canal que ainda nao toca */
        if (st == 0xE0u)
            um.bend_c[ch] = (int16_t)((int32_t)(d2 << 7 | d1) - 8192);
        else
            um.mod_c[ch] = (uint8_t)d2;
        usb_rodas();
        return;
    }
    if (!(usb_canais() & bit))
        return;
    if (st == 0xB0u) {
        if (d1 == 64u) {
            uint16_t antes = um.pedal;
            um.pedal = (uint16_t)(d2 >= 64u ? um.pedal | bit : um.pedal & ~bit);
            if (!antes != !um.pedal)
                usb_pedal(um.pedal != 0);
        } else if (d1 == 120u || d1 == 123u) {   /* all sound off / all notes off: as notas desse canal */
            usb_solta_canais(bit, d1 == 120u);
        } else if (d1 == 121u) {                 /* reset all controllers */
            if (um.pedal & bit) {
                um.pedal &= (uint16_t)~bit;
                if (!um.pedal)
                    usb_pedal(0);
            }
            um.bend_c[ch] = um.mod_c[ch] = 0;
            usb_rodas();
        }
    }
}
