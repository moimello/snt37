/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 autores do SNT37 */
/* O pedal de sustain, de uma leitura (0..1023, uma por bloco de audio: 2,9 ms) a "embaixo" ou nao.
 *
 * A leitura alta e circuito aberto (nada ligado le ~985). Uma leitura errada sozinha nao pode derrubar as notas: vale a
 * mediana das tres ultimas, e so depois de dizer o mesmo duas vezes (atraso total: dois blocos, 5,8 ms).
 *
 * Automatico: a leitura do primeiro meio segundo e a do pe fora, qualquer que seja a polaridade. Um pedal posto ou tirado
 * com o aparelho ligado pode deixar o repouso ao contrario, "pisado" para sempre. O repouso e aprendido de novo quando o
 * pedal fica pisado e parado, sem nota nem som, por 30 s (um minuto, se ele ja foi usado direito: pode ser um pe
 * descansando). Nunca com som. Se a leitura voltar antes de se tocar, era um pe: desfaz. Depois de um pedal ja usado
 * direito, desfaz mesmo tocando: melhor perder um sustain que prender a musica. */
#define PEDAL_APRENDE 172u               /* blocos: meio segundo */
#define PEDAL_MUDO_MS 30000u
#define PEDAL_MUDO_USADO_MS 60000u
static struct {
    int16_t h[2];                        /* as duas leituras anteriores */
    uint8_t aprendeu, repouso, baixado, confirma;   /* repouso: 1 = leitura alta com o pe fora */
    uint8_t usos;                        /* pisadas curtas de verdade: 3 = o repouso esta certo */
    uint8_t troca;                       /* 1: o repouso acabou de ser trocado sozinho; 2: idem, e o pedal ja era conhecido */
    uint8_t aviso;                       /* para a tela: 1 = aprendeu outro repouso, 2 = desfez */
    int16_t parado;                      /* a leitura de quando comecou a ficar parado */
    uint32_t t_parado, t_pisou;
} ped;

static void pedal_zera(void)
{
    ped.aprendeu = ped.baixado = ped.confirma = ped.usos = ped.troca = ped.aviso = 0;
    ped.repouso = 1;
    ped.h[0] = ped.h[1] = 1023;
    ped.parado = -1000;
}

/* r: a leitura; jeito: PEDAL_* dos ajustes; quieto: nada soa e nenhuma tecla esta embaixo. 1 = "baixado" mudou */
static int pedal_passo(int r, uint8_t jeito, int quieto, uint32_t ms)
{
    int a = ped.h[0], b = ped.h[1], m, repouso, limiar, agora;
    ped.h[1] = (int16_t)a;
    ped.h[0] = (int16_t)r;
    m = r > a ? (a > b ? a : r > b ? b : r) : (r > b ? r : a > b ? b : a);
    if (ped.aprendeu < PEDAL_APRENDE) {
        ped.aprendeu++;
        ped.repouso = m > 512;
        return 0;
    }
    if (!quieto || m - ped.parado > 40 || ped.parado - m > 40) {
        ped.parado = (int16_t)m;
        ped.t_parado = ms;
        if (!quieto && ped.troca == 1u)
            ped.troca = 0;               /* tocou com o repouso novo, num pedal que nao se conhecia: fica */
    }
    if (ped.baixado && jeito == PEDAL_AUTO && quieto &&
        ms - ped.t_parado >= (ped.usos >= 3u ? PEDAL_MUDO_USADO_MS : PEDAL_MUDO_MS)) {
        ped.repouso ^= 1u;
        ped.troca = ped.usos >= 3u ? 2 : 1;
        ped.aviso = 1;
        ped.t_parado = ms;
    }
    repouso = jeito == PEDAL_ABERTO ? 1 : jeito == PEDAL_FECHADO ? 0 : ped.repouso;
    limiar = repouso ? (ped.baixado ? 600 : 420) : (ped.baixado ? 420 : 600);   /* folga contra tremor */
    agora = repouso ? m < limiar : m > limiar;
    if (agora == ped.baixado) {
        ped.confirma = 0;
        return 0;
    }
    if (++ped.confirma < 2u)
        return 0;
    ped.confirma = 0;
    if (agora && ped.troca && jeito == PEDAL_AUTO) {   /* a leitura voltou ao que era antes da troca: era um pe */
        ped.repouso ^= 1u;
        ped.troca = 0;
        ped.aviso = 2;
        return 0;
    }
    ped.baixado = (uint8_t)agora;
    if (agora)
        ped.t_pisou = ms;
    else if (ped.troca == 0u && ped.usos < 3u && ms - ped.t_pisou < 10000u)
        ped.usos++;
    return 1;
}
