/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 autores do SNT37 */
/* SNT37: um sintetizador de palco para o M-VAVE SMK-37 Pro. Este arquivo e a parte do app no contrato com a plataforma
 * (base/include/plat.h, base/device/unity.c, base/host/plat_host.c). */
#pragma once
#include <stdint.h>
#include "plat.h"

#define APP_NAME "SNT37"
#ifndef APP_VERSION
#define APP_VERSION "0.4"
#endif
#define APP_BLOCK 128u                   /* quadros por bloco de audio: 2,9 ms */
#define APP_CANVAS_PX (240u * 40u)       /* a tela e desenhada em seis faixas de 40 linhas */
#define APP_BIG_FONT FONT_M
#define APP_SPLASH
void app_splash(void);
#define APP_OVERLOAD
void app_overload(void);
#define APP_SYSEX
int app_sysex(const uint8_t *q, uint32_t n);   /* copia.c: so leitura */
#define FM1B_USB_HOST 1                  /* a porta USB-C pode receber um teclado USB-MIDI */

/* o que fica guardado: o numero de cada objeto faz parte do formato, nao mude a ordem */
enum { OBJ_ESTADO1, OBJ_PANEL, OBJ_CENAS1,               /* os dois "1": das versoes 0.1 e 0.2 */
       OBJ_ESTADO_03, OBJ_CENAS_03,                      /* das versoes 0.3 e 0.3.1 */
       OBJ_ESTADO, OBJ_CENAS, OBJ_NOBJ };
#define APP_STORE_MAP {0xFC000u, 0xDC000u, 0xDE000u, 0xDA000u, 0xD8000u, 0xD6000u, 0xD4000u}   /* (so a base do FM-1 usa; no SMK-37 vale a janela propria) */

void app_init(void);
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);
void app_panic(void);
void app_ui_init(void);
void app_frame(void);
void app_input_only(void);
void app_say(const char *a, const char *b);

#ifdef PLAT_HOST
#define APP_HOST_EXPECT                  /* as conferencias dos testes (testes/app_*.txt) */
int app_expect(const char *what, int *got);
#define APP_HOST_CMD
int app_host_cmd(const char *cmd, const char *a, const char *b, const char *c, const char *d);
#endif
