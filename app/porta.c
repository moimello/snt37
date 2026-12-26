/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 autores do SNT37 */
/* De quem e a porta USB-C. Ela so faz uma coisa de cada vez: ou e um dispositivo do computador (MIDI, audio, atualizacao),
 * ou recebe um teclado USB-MIDI. A regra: o computador sempre consegue voltar.
 *   ao ligar        a porta e do computador. Se em 4 s nenhum computador aparecer e o ajuste mandar procurar, vira a
 *                   porta do teclado
 *   procurando      2 min no maximo; sem teclado, volta ao computador
 *   ligado          enquanto o teclado estiver la; se sair, mais 2 min de procura
 *   GLOBE           na tela USB: procura, desiste, ou (segurando 2 s) solta o teclado */
enum { PORTA_COMPUTADOR, PORTA_ESPERA, PORTA_PROCURA, PORTA_TECLADO };
#define ESPERA_PC_MS 4000u
#define PROCURA_MS 120000u
static struct {
    uint8_t modo;
    uint8_t desistiu;                    /* a ultima procura acabou sem teclado */
    uint32_t t0;
} porta;

static void aviso(const char *a, const char *b, int tipo);   /* tela.c */
static void tela_tudo(void);
enum { AVISO_NORMAL, AVISO_ALERTA, AVISO_CAMADA };   /* CAMADA + n: na cor da camada n */
static struct {                          /* o painel que aparece por cima da tela ao mexer num controle */
    char titulo[40], valor[14];
    int16_t barra, alvo;                 /* 0..127, -1 = sem */
    uint8_t cor;
    uint32_t ate;                        /* some neste instante (0: nao ha painel) */
} painel;
static void painel_fecha(void);

static void porta_muda(uint8_t modo)
{
    porta.modo = modo;
    porta.t0 = plat_ms();
    plat_host_ask(modo >= PORTA_PROCURA);
    tela_tudo();
}

static void porta_inicia(void)
{
    porta.desistiu = 0;
    porta_muda(ajustes.procurar ? PORTA_ESPERA : PORTA_COMPUTADOR);
}

static void porta_procura(void)
{
    porta.desistiu = 0;
    porta_muda(PORTA_PROCURA);
}
static void porta_solta(void) { porta_muda(PORTA_COMPUTADOR); }

static uint32_t porta_resta(void)        /* segundos de procura que faltam */
{
    uint32_t t = plat_ms() - porta.t0;
    return t >= PROCURA_MS ? 0u : (PROCURA_MS - t + 999u) / 1000u;
}

static void porta_passo(void)
{
    static uint8_t estado_antes;
    static uint32_t s_antes;
    int estado = plat_host_state();
    uint32_t t = plat_ms() - porta.t0;
    switch (porta.modo) {
    case PORTA_ESPERA:
        if (plat_usb_computer())
            porta_muda(PORTA_COMPUTADOR);
        else if (t >= ESPERA_PC_MS)
            porta_muda(PORTA_PROCURA);
        break;
    case PORTA_PROCURA:
        if (estado == HOST_READY) {
            porta_muda(PORTA_TECLADO);
            aviso("Teclado USB", "ligado", AVISO_NORMAL);
        } else if (t >= PROCURA_MS) {
            porta.desistiu = 1;
            porta_muda(PORTA_COMPUTADOR);
        }
        break;
    case PORTA_TECLADO:
        if (estado != HOST_READY) {
            porta_muda(PORTA_PROCURA);
            aviso("Teclado USB", "saiu", AVISO_ALERTA);
        }
        break;
    default:
        break;
    }
    if (estado != estado_antes || (porta.modo == PORTA_PROCURA && porta_resta() != s_antes)) {
        estado_antes = (uint8_t)estado;
        s_antes = porta_resta();
        tela_tudo();
    }
}
