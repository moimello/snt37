/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 autores do SNT37 */
/* O app inteiro numa unidade so, compilada depois da plataforma (que ja traz a tela e o armazenamento). */
#include "fastmath.h"
#include "motor.h"
#include "banco_dados.h"
#include "letras.c"      /* letras e formas na faixa de tela */
#include "estado.c"      /* o que esta tocando, as cenas, os ajustes, e como isso e guardado */
#include "usbmidi.c"     /* de um teclado USB, so as notas do musico */
#include "pedal.c"       /* o pedal: filtro e polaridade */
#include "som.c"         /* o contexto do audio: teclas, pedal, rodas, USB e o motor */
#include "copia.c"       /* a pagina le a flash, para guardar uma copia do aparelho */
#include "porta.c"       /* de quem e a porta USB-C: do computador ou de um teclado */
#include "controles.c"   /* pads, botoes, knobs e faders */
#include "tela.c"        /* as telas e as luzes */

void app_init(void)
{
    estado_inicia();
    som_inicia();
}

void app_splash(void) { tela_abertura(); }

void app_ui_init(void)
{
    porta_inicia();
    controles_inicia();
    tela_tudo();
    if (futuro) {
        aviso("Memória de versão mais nova", "não vou gravar", AVISO_ALERTA);
        painel.ate += 5000u;
    }
}

/* entre um quadro e outro (e durante a procura do teclado USB, que segura o laco principal): os controles e uma faixa
 * da tela, para o som mudar na hora */
void app_input_only(void)
{
    controles_le();
    tela_passo();
}

void app_frame(void)
{
    controles_le();
    porta_passo();
    controles_tempo();
    estado_guarda_quando_quieto();
    luzes();
    tela_passo();
    ann_tick(plat_ms());
}

/* mensagens da plataforma (a contagem para o modo de atualizacao) */
void app_say(const char *a, const char *b)
{
    aviso(a, b, AVISO_NORMAL);
}

#ifdef PLAT_HOST
int app_expect(const char *what, int *got)
{
    static const struct { const char *n; const void *p; int tipo; } V[] = {
        {"tela", &tela_atual, 0}, {"cena", &ajustes.cena, 0}, {"tom", &ajustes.tom, 1}, {"grave", &ajustes.eq[0], 1},
{"banco", &ctl.banco, 0},
        {"porta", &porta.modo, 0}, {"toque", &ajustes.toque, 0},
        {"canal", &ajustes.canal, 0}, {"pedal", &pedal_local, 0}, {"procurar", &ajustes.procurar, 0}, {"dois", &ajustes.dois, 0}, {"futuro", &futuro, 0},
    };
    uint32_t i;
    for (i = 0; i < sizeof V / sizeof V[0]; i++)
        if (!strcmp(what, V[i].n)) {
            *got = V[i].tipo ? *(const int8_t *)V[i].p : *(const uint8_t *)V[i].p;
            return 1;
        }
    {
        static const struct { const char *n; const void *p; int tipo; } C[] = {   /* timbre1 .. timbre4, volume1 ... */
            {"timbre", som.timbre, 1}, {"oitava", som.oitava, 1}, {"volume", som.nivel, 0}, {"brilho", som.brilho, 0},
            {"reverb", som.reverb, 0}, {"ataque", som.ataque, 0}, {"solta", som.solta, 0}, {"origem", som.origem, 0},
            {"curva", som.curva, 0}, {"nmin", som.nota_min, 0}, {"nmax", som.nota_max, 0}};
        uint32_t k = (uint32_t)strlen(what) - 1u, c = (uint32_t)(what[k] - '1');
        for (i = 0; c < NCAM && i < sizeof C / sizeof C[0]; i++)
            if (strlen(C[i].n) == k && !strncmp(what, C[i].n, k)) {
                *got = C[i].tipo ? ((const int8_t *)C[i].p)[c] : ((const uint8_t *)C[i].p)[c];
                return 1;
            }
    }
    if (!strcmp(what, "vozes"))
        *got = mt_vozes();
    else if (!strcmp(what, "presas"))        /* notas pedidas ao motor e ainda nao soltas */
        *got = notas_presas(0) + notas_presas(1);
    else if (!strcmp(what, "presas_usb"))
        *got = notas_presas(1);
    else if (!strcmp(what, "tocadas"))
        *got = (int)conta_notas;
    else if (!strcmp(what, "nucleos"))
        *got = 1 + plat_cpu2_on();
    else if (!strcmp(what, "letras_faltam"))
        *got = (int)letras_faltaram;
    else if (!strcmp(what, "bend_centes"))   /* centesimos de semitom, o que o motor recebeu */
        *got = (int)(bend_ultimo * 100.0f);
    else if (!strcmp(what, "bend"))          /* o que a roda manda ao motor, -127..127 */
        *got = roda_pitch;
    else if (!strcmp(what, "mudada"))
        *got = cena_mudada();
    else if (!strcmp(what, "aviso"))
        *got = painel.ate != 0;
    else
        return 0;
    return 1;
}

int app_host_cmd(const char *cmd, const char *a, const char *b, const char *c, const char *d)
{
    (void)b, (void)c, (void)d;
    if (!strcmp(cmd, "grava_objeto")) {      /* grava_objeto N ARQUIVO | N lixo: estraga ou troca um objeto guardado */
        FILE *f = fopen(b, "rb");
        store_ready();
        if (f) {
            store_len[atoi(a)] = (int)fread(store[atoi(a)], 1, PLAT_STORE_MAX, f);
            fclose(f);
        } else {
            uint32_t i;
            store_len[atoi(a)] = 64;
            for (i = 0; i < 64u; i++)
                store[atoi(a)][i] = (uint8_t)(i * 73u + 11u);
        }
        return 1;
    }
    if (!strcmp(cmd, "rajada")) {            /* rajada N: N notas ligadas e depois soltas, tudo de uma vez */
        int i;
        for (i = 0; i < 2 * atoi(a); i++) {
            min_q[mi_w % MQ] = 0x09u | 0x90u << 8 | (uint32_t)(40 + i % atoi(a)) << 16 | (i < atoi(a) ? 100u : 0u) << 24;
            min_port[mi_w++ % MQ] = PORT_USB;
        }
        return 1;
    }
    if (!strcmp(cmd, "le_objeto")) {         /* le_objeto N ARQUIVO */
        FILE *f = fopen(b, "wb");
        if (f && store_len[atoi(a)] > 0)
            fwrite(store[atoi(a)], 1, (size_t)store_len[atoi(a)], f);
        if (f)
            fclose(f);
        return 1;
    }
    return 0;
}
#endif
