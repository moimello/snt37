/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 autores do SNT37 */
/* O contexto do audio. A cada bloco de 128 quadros: aplica ao motor o que a tela pediu, le as teclas, o pedal, as rodas e
 * o teclado USB, e gera o som. Tudo que chama o motor esta aqui, entao nada corre em paralelo com ele. */

/* o pedido da tela: copiado inteiro, com as interrupcoes seguras, e aplicado inteiro num bloco so (uma cena muda as
 * quatro camadas juntas) */
typedef struct {
    som_t som;
    ajustes_t aj;
    uint32_t panico;                     /* conta os toques no botao */
} pedido_t;
static pedido_t pedido, valendo;
static uint32_t panico_n;
static uint8_t dois_pedido;              /* o segundo nucleo foi pedido quando o aparelho ligou */
static uint8_t valendo_novo = 1;         /* o motor acabou de iniciar: manda tudo */

static uint64_t teclas_antes;
static uint32_t preso[2][4];             /* notas pedidas ao motor por origem, um bit por nota */
static uint32_t conta_notas;
static uint8_t pedal_local;              /* o do proprio aparelho, embaixo */
static int32_t roda_pitch, roda_mod;
static float ganho, bend_ultimo;         /* semitons mandados ao motor */
static volatile uint32_t ultimo_som;     /* ms da ultima tecla ou voz (para gravar so no silencio) */
static struct { uint16_t notas, vozes; uint8_t troca; } bloco, na_causa;   /* este bloco; o da linha Causa do diagnostico */
static uint32_t causa_n;                 /* o plat_audio_t.why_n ja visto */
static struct { uint16_t vozes, notas, vozes_max; uint8_t camadas; uint32_t pct; } no_pico;   /* a carga do bloco mais caro */
static uint8_t curva_toque[128], curva_de = 255;

static void publica(void)                /* laco principal: o som e os ajustes de agora valem no proximo bloco */
{
    uint32_t f = plat_lock();
    pedido.som = som;
    pedido.aj = ajustes;
    pedido.panico = panico_n;
    plat_unlock(f);
}

static void nota(int origem, int n, int vel)
{
    uint32_t bit = 1u << (n & 31);
    if (vel) {
        bloco.notas++;
        preso[origem][n >> 5] |= bit;
        conta_notas++;
    } else {
        preso[origem][n >> 5] &= ~bit;
    }
    mt_nota(origem, n, vel);
}
static int notas_presas(int origem)
{
    int i, n = 0;
    for (i = 0; i < 128; i++)
        n += (int)(preso[origem][i >> 5] >> (i & 31) & 1u);
    return n;
}
static void usb_nota(int n, int vel) { nota(1, n, vel); }
static void usb_pedal(int ligado) { mt_pedal(1, ligado); }

static void som_inicia(void)
{
    uint32_t i;
    mt_inicia((const uint8_t *)BANCO, BANCO_TAMANHO);
    dois_pedido = ajustes.dois;          /* so aqui, antes do audio, o segundo nucleo pode comecar */
    if (dois_pedido && plat_cpu2_set(1) == 0)
        mt_dupla(plat_cpu2_run, plat_cpu2_wait);
    else
        mt_dupla(0, 0);
    valendo_novo = 1;
    teclas_antes = 0;
    for (i = 0; i < 4u; i++)
        preso[0][i] = preso[1][i] = 0;
    for (i = 0; i < 128u; i++)
        um.dono[i] = 0;
    um.pedal = 0;
    usb_zera();
    pedal_local = 0;
    pedal_zera();
    roda_pitch = roda_mod = 0;
    ganho = 0.0f;
    curva_de = 255;
    publica();
}

static void faz_curva(void)              /* a dureza do teclado do SMK-37 (o teclado USB ja tem a dele) */
{
    uint32_t i;
    float e = valendo.aj.toque == TOQUE_LEVE ? 0.62f : valendo.aj.toque == TOQUE_PESADO ? 1.5f : 1.0f;
    if (curva_de == valendo.aj.toque)
        return;
    curva_de = valendo.aj.toque;
    for (i = 1; i < 128u; i++) {
        int32_t v = curva_de == TOQUE_FIXO ? 100 : curva_de == TOQUE_NORMAL ? (int32_t)i
                  : (int32_t)(127.0f * fm_powf((float)i / 127.0f, e) + 0.5f);
        curva_toque[i] = (uint8_t)clamp(v, 1, 127);
    }
}

static float metade_64(uint32_t v) { return v >= 64u ? 0.5f + (float)(v - 64u) / 126.0f : (float)v / 128.0f; }   /* 64 = 0,5 exato */

static void aplica(void)
{
    const som_t *n = &pedido.som, *v = &valendo.som;
    int p, tudo = valendo_novo;   /* p: tambem as palavras de preso[] */
    if (pedido.panico != valendo.panico || tudo) {
        for (p = 0; p < 4; p++)
            preso[0][p] = preso[1][p] = 0;
        for (p = 0; p < 128; p++)
            um.dono[p] = 0;
        um.pedal = 0;
        for (p = 0; p < 16; p++)
            um.bend_c[p] = um.mod_c[p] = 0;
        um.bend = um.mod = 0;
        mt_pedal(0, 0);
        mt_pedal(1, 0);
        pedal_local = ped.baixado = 0;
        mt_silencio();
    }
    for (p = 0; p < (int)NCAM; p++) {
        if (tudo || n->oitava[p] != v->oitava[p])
            mt_oitava(p, n->oitava[p]);
        if (tudo || n->nivel[p] != v->nivel[p]) {
            float x = (float)n->nivel[p] / 127.0f;
            mt_nivel(p, x * x);
        }
        if (tudo || n->brilho[p] != v->brilho[p])
            mt_brilho(p, metade_64(n->brilho[p]));
        if (tudo || n->reverb[p] != v->reverb[p])
            mt_reverb(p, (float)n->reverb[p] / 127.0f);
        if (tudo || n->ataque[p] != v->ataque[p])
            mt_ataque(p, metade_64(n->ataque[p]));
        if (tudo || n->solta[p] != v->solta[p])
            mt_solta(p, metade_64(n->solta[p]));
        if (tudo || n->origem[p] != v->origem[p])
            mt_origem(p, n->origem[p]);
        if (tudo || n->curva[p] != v->curva[p])
            mt_curva(p, n->curva[p]);
        if (tudo || n->timbre[p] != v->timbre[p]) {
            mt_parte(p, n->timbre[p]);
            bloco.troca = 1;
        }
    }
    if (tudo || pedido.aj.tom != valendo.aj.tom)
        mt_tom(pedido.aj.tom);
    if (tudo || !igual(pedido.aj.eq, valendo.aj.eq, 3))
        mt_eq((float)pedido.aj.eq[0], (float)pedido.aj.eq[1], (float)pedido.aj.eq[2]);
    if (!tudo && pedido.aj.canal != valendo.aj.canal)
        usb_zera();
    valendo = pedido;
    valendo_novo = 0;
    faz_curva();                         /* aqui, e nao na primeira nota depois da mudanca */
}

static int toque(int vel) { return curva_toque[clamp(vel, 1, 127)]; }

static void le_teclas(void)
{
    uint64_t bat = plat_keybed_hits(), agora = plat_keybed(), muda;
    int k;
    agora |= bat & ~teclas_antes;        /* tocada e solta entre dois blocos: soa, e solta no proximo */
    muda = agora ^ teclas_antes;
    if (!muda)
        return;
    for (k = 0; k < SMK_NKEYBED; k++)
        if (muda >> k & 1u)
            nota(0, 48 + k, agora >> k & 1u ? toque(plat_keybed_vel(k)) : 0);
    teclas_antes = agora;
}

static void le_pedal(uint32_t ms)
{
    int r = plat_pedal_raw(), i, presas = teclas_antes != 0;
    if (r < 0)
        return;
    for (i = 0; i < 4; i++)
        presas |= preso[1][i] != 0;
    if (pedal_passo(r, valendo.aj.pedal, !presas && !bloco.vozes && !bloco.notas, ms)) {
        pedal_local = ped.baixado;
        mt_pedal(0, pedal_local);
    }
}

static void le_rodas(void)
{
    float b, m;
    plat_wheels(&roda_pitch, &roda_mod);
    b = (float)roda_pitch / 127.0f + (float)um.bend / 8192.0f;
    b = (b > 1.0f ? 1.0f : b < -1.0f ? -1.0f : b) * (float)valendo.aj.alcance;   /* as duas juntas nao passam do alcance */
    bend_ultimo = b;
    m = (float)(roda_mod > um.mod ? roda_mod : um.mod) / 127.0f;
    mt_bend(b);                          /* todo bloco: nada que o motor faca (panico, troca) deixa a roda para tras */
    mt_mod(m);
}

/* uma rajada de MIDI nao pode tomar o tempo do som: 56 mensagens num bloco custavam metade dele */
#define MIDI_POR_BLOCO 12u

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    uint32_t pkt, i, ms = plat_ms();
    int caiu = plat_usb_dropped();       /* antes da fila: o que ainda esta nela e da sessao que acabou */
    float alvo, passo, pico = 0.0f;
    (void)master_q12;
    {                                    /* o bloco anterior ja foi medido: se foi o recorde ou a causa, o que tocava nele */
        plat_audio_t a;
        plat_audio(&a);
        if (a.why_n != causa_n) {
            causa_n = a.why_n;
            na_causa = bloco;
        }
        if (a.max_pct > no_pico.pct) {
            no_pico.pct = a.max_pct;
            no_pico.vozes = bloco.vozes;
            no_pico.notas = bloco.notas;
            for (i = no_pico.camadas = 0; i < NCAM; i++)
                no_pico.camadas += valendo.som.timbre[i] >= 0;
        }
    }
    bloco.notas = bloco.troca = 0;       /* (bloco.vozes: as do bloco anterior, para o pedal) */
    aplica();
    if (caiu) {                          /* a sessao acabou: o que ficou na fila nao vale mais, e nada fica preso */
        while (plat_midi_in(&pkt, 0))
            ;
        usb_zera();
    }
    for (i = 0; i < MIDI_POR_BLOCO && plat_midi_in(&pkt, 0); i++)   /* o resto espera o proximo, na ordem em que veio */
        usb_mensagem(pkt, ms);
    le_teclas();
    le_pedal(ms);
    le_rodas();
    mt_render(lr, (int)n);
    bloco.vozes = (uint16_t)mt_vozes();
    if (bloco.vozes > no_pico.vozes_max)
        no_pico.vozes_max = bloco.vozes;
    alvo = (float)valendo.aj.geral / 1023.0f;
    alvo *= alvo;
    passo = (alvo - ganho) / (float)n;   /* rampa de um bloco: girar o volume nao estala */
    for (i = 0; i < n; i++) {
        float e, d;
        ganho += passo;
        e = (float)lr[2u * i] * ganho;
        d = (float)lr[2u * i + 1u] * ganho;
        pico = e > pico ? e : -e > pico ? -e : pico;
        lr[2u * i] = (int32_t)(e > 8388607.0f ? 8388607.0f : e < -8388607.0f ? -8388607.0f : e);
        lr[2u * i + 1u] = (int32_t)(d > 8388607.0f ? 8388607.0f : d < -8388607.0f ? -8388607.0f : d);
    }
    if (teclas_antes || bloco.vozes || pico > 800.0f)   /* -80 dB */
        ultimo_som = ms;
}

void app_overload(void)
{
#ifdef MT_TEM_ALIVIA
    mt_alivia();
#endif
}

/* a plataforma vai regravar a flash (atualizacao): silencio ja */
void app_panic(void)
{
    uint32_t f = plat_lock();
    mt_silencio();
    plat_unlock(f);
}

/* laco principal: apagar um setor cala o som por ate 0,4 s, entao so se grava depois de um tempo de silencio de verdade
 * (a cauda do reverb conta como som) */
static int silencio_ms(uint32_t ms)
{
    uint32_t u = ultimo_som;             /* antes do relogio: o audio pode atualiza-lo entre as duas leituras */
    return plat_ms() - u > ms;
}
