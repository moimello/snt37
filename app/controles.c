/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 autores do SNT37 */
/* O painel, pensado para quem toca: trocar de som e um toque, e nada do que se usa tocando esta dentro de um menu.
 * O mapa completo, com o motivo de cada escolha, esta em docs/BOTOES.md. */
enum { TELA_TOCAR, TELA_CENAS, TELA_AJUSTES, TELA_USB, TELA_SOBRE, TELA_TESTE, TELA_TESTE2, NTELAS };
enum { AJ_TOQUE, AJ_ALCANCE, AJ_PEDAL, AJ_PROCURAR, AJ_CANAL, AJ_LUZ, AJ_DOIS, AJ_FABRICA, NAJUSTES };
static uint8_t tela_atual, linha;        /* linha: a dos ajustes */

/* os botoes das cenas, 1..8: o bloco de quatro por dois a direita do painel */
static const uint8_t BOTAO_CENA[NCENAS] = {B_ARP, B_LFO, B_SEL, B_ENV, B_HOME, B_EDIT, B_FX, B_SEQ};
                                         /* ARP, NOTE REPEAT, SCALE, CHORD | PATCH, PARA, FX, SEQ */
#define GRAVA_AVISA_MS 900u              /* segurando: volta o som que vai ser gravado, e a contagem aparece */
#define GRAVA_MS 3000u

static struct {
    uint32_t bot, extra;                 /* apertados na ultima leitura */
    int8_t cena;                         /* o botao de cena seguro, ou -1 */
    uint8_t fase;                        /* 0 chamou, 1 contando, 2 gravou */
    uint32_t t_cena;
    som_t antes;                         /* o som de antes do toque: e ele que se grava */
    uint8_t cena_antes;
    uint32_t t_bt, t_globo;              /* desde quando (0: solto, ou ja agiu) */
    int8_t oit_antes[NCAM];
    uint32_t pads;                       /* pads apertados na ultima leitura */
    int8_t pad_cam;                      /* camada do pad de baixo seguro (OCTAVE vai para ela), ou -1 */
    uint8_t pad_de, pad_tira;            /* qual pad; soltar tira a camada */
    uint8_t banco;                       /* faders: BANCO_* */
    int16_t fader[4];                    /* ultima posicao aceita, -1 = ainda nao leu */
    uint8_t fader_valor[4], pego[4];     /* pego: 0 solto, 1 o fader manda, 2 manda, mas ainda longe do valor */
    uint8_t parou;                       /* o pedal acabou de se mexer: os faders estavam congelados */
} ctl;

enum { BANCO_VOLUME, BANCO_REVERB };
static uint8_t *fader_de(uint32_t i) { return ctl.banco == BANCO_REVERB ? &som.reverb[i] : &som.nivel[i]; }

static void mostra(const char *titulo, const char *valor, int barra, int alvo);   /* tela.c */
static void mostra_num(const char *titulo, int32_t v, int sinal, const char *unidade, int barra);
static void mostra_cam(uint32_t c, const char *oque, const char *valor, int barra, int alvo);

#ifdef PLAT_HOST
#define KNOB_GERAL master                /* o simulador: 0..4096 */
#define KNOB_GERAL_LE() (master * 1023u / 4096u)
#define KNOB_GERAL_POE(v) (master = ((uint32_t)(v) * 4096u + 1022u) / 1023u)
#else
#define KNOB_GERAL_LE() ((uint32_t)smk_master)   /* K5, o potenciometro virtual da base (boards/smk37/fm1_adc.h) */
#define KNOB_GERAL_POE(v) (smk_master = (int32_t)(v))
#endif

static void mudou(void)                  /* o som ou um ajuste mudou: vai ao motor e a tela */
{
    publica();
    tela_tudo();
}

static void controles_inicia(void)
{
    uint32_t i;
    plat_smk_pads(SMK_PADS_OWN);
    plat_pad_lights(1);
    (void)plat_pad_hits();
    ctl.cena = -1;
    ctl.fase = 0;
    ctl.t_bt = ctl.t_globo = 0;
    ctl.bot = plat_buttons();            /* o que ja estava apertado ao ligar nao conta como toque */
    ctl.extra = plat_smk_buttons();
    for (i = 0; i < 4u; i++) {
        ctl.fader[i] = -1;
        ctl.pego[i] = 0;
    }
    tela_atual = TELA_TOCAR;
    linha = 0;
    ctl.pads = plat_pads_held();
    ctl.pad_cam = -1;
    ctl.banco = BANCO_VOLUME;
    KNOB_GERAL_POE(ajustes.geral);
}

static void vai(uint8_t t)
{
    tela_atual = t;
    painel_fecha();
    tela_tudo();
}

static const char *nome_timbre(int t) { return t < 0 ? "desligado" : mt_nome(t); }

/* ---- cenas */
static void chama_cena(uint32_t i)
{
    if (!cenas[i].ocupada) {
        mostra("Cena vazia", "", -1, -1);
        return;
    }
    som = cenas[i].som;
    if (cenas[i].tom != SEM_TOM)
        ajustes.tom = cenas[i].tom;
    ajustes.cena = (uint8_t)i;
    mudou();
    if (tela_atual > TELA_CENAS)
        mostra_num("Cena", (int32_t)i + 1, 0, "", -1);
    else
        painel_fecha();
}

static void cena_aperta(uint32_t i)
{
    ctl.antes = som;
    ctl.cena_antes = ajustes.cena;
    ctl.cena = (int8_t)i;
    ctl.fase = 0;
    ctl.t_cena = plat_ms();
    chama_cena(i);
}

static void cena_segura(void)            /* a cada leitura, com um botao de cena apertado */
{
    uint32_t t = plat_ms() - ctl.t_cena;
    static uint32_t falta_antes;
    char s[28];
    if (ctl.fase == 0 && t >= GRAVA_AVISA_MS) {
        ctl.fase = 1;
        falta_antes = 0;
        som = ctl.antes;                 /* de volta ao som que o musico montou: e o que ele quer guardar */
        ajustes.cena = ctl.cena_antes;
        mudou();
    }
    if (ctl.fase != 1)
        return;
    s[0] = 0;
    junta(s, sizeof s, t >= GRAVA_MS ? "Cena " : "Gravar a cena ");
    junta_num(s, sizeof s, ctl.cena + 1, 0);
    if (t >= GRAVA_MS) {
        cenas[ctl.cena].ocupada = 1;
        cenas[ctl.cena].som = som;
        ajustes.cena = (uint8_t)ctl.cena;
        ctl.fase = 2;
        mudou();
        if (futuro & FUTURO_CENAS)
            aviso("A memória é de versão nova", "só até desligar", AVISO_ALERTA);
        else
            aviso(s, "gravada", AVISO_NORMAL);
    } else {
        uint32_t falta = (GRAVA_MS - t + 999u) / 1000u;
        if (falta != falta_antes) {
            char v[4] = {(char)('0' + falta), 0};
            falta_antes = falta;
            mostra(s, v, -1, -1);
        }
    }
}

static void cena_solta(void)
{
    uint32_t i = (uint32_t)ctl.cena;
    ctl.cena = -1;
    if (ctl.fase == 1)                   /* desistiu de gravar: fica a cena que o toque chamou */
        chama_cena(i);
}

/* ---- pads. Os de cima escolhem o timbre principal. Cada um dos de baixo liga ou desliga o seu timbre como camada extra:
 * liga ao apertar, desliga ao soltar, para que segurar o pad e apertar OCTAVE mude a oitava daquela camada sem tira-la */
static int camada_de(int t)              /* a camada extra em que esse timbre esta, ou -1 */
{
    uint32_t c;
    for (c = 1; c < NCAM; c++)
        if (som.timbre[c] == (int8_t)t)
            return (int)c;
    return -1;
}
static void camada_mudou(uint32_t c)
{
    mudou();
    if (tela_atual == TELA_TOCAR)
        painel_fecha();                  /* a propria tela mostra */
    else
        mostra_cam(c, "Camada", nome_timbre(som.timbre[c]), -1, -1);
}
static void pad_solta(void)
{
    int c = ctl.pad_cam;
    ctl.pad_cam = -1;
    if (c > 0 && ctl.pad_tira) {
        som.timbre[c] = -1;
        camada_mudou((uint32_t)c);
    }
}
static void pad(uint32_t p)
{
    int t = (int)(p & 7u), c;
    if (t >= mt_timbres())
        return;
    if (p < 8u) {
        som.timbre[0] = (int8_t)t;
        camada_mudou(0);
        return;
    }
    if (ctl.pad_cam >= 0)
        pad_solta();
    c = camada_de(t);
    ctl.pad_tira = c > 0;
    if (c < 0) {
        c = camada_de(-1);               /* a primeira vaga */
        if (c < 0) {
            aviso("4 camadas", "tire uma", AVISO_ALERTA);
            return;
        }
        som.timbre[c] = (int8_t)t;       /* volume e reverb ficam onde o fader da camada deixou */
        som.oitava[c] = 0;
        som.brilho[c] = 64;
        som.ataque[c] = som.solta[c] = 64;
        som.origem[c] = MT_DE_AMBAS;
        som.curva[c] = MT_CURVA_IGUAL;
        som.nota_min[c] = 0;
        som.nota_max[c] = 127;
        camada_mudou((uint32_t)c);
    }
    ctl.pad_cam = (int8_t)c;
    ctl.pad_de = (uint8_t)p;
}
static void pads_le(void)
{
    uint32_t bate = plat_pad_hits(), agora = plat_pads_held(), i;
    for (i = 0; i < 16u; i++)
        if (bate >> i & 1u)
            pad(i);
    if (ctl.pad_cam >= 0 && !(agora >> ctl.pad_de & 1u))
        pad_solta();
    ctl.pads = agora;
}

/* ---- oitava e tom */
static void oitava(int32_t d, int outro_apertado)
{
    uint32_t c = ctl.pad_cam > 0 ? (uint32_t)ctl.pad_cam : 0u;
    char s[4] = {0};
    ctl.pad_tira = 0;                    /* o pad serviu para a oitava: soltar nao desliga */
    if (outro_apertado) {                /* os dois juntos sao o modo de atualizacao da base: desfaz o primeiro */
        copia(som.oitava, ctl.oit_antes, NCAM);
        mudou();
        return;
    }
    copia(ctl.oit_antes, som.oitava, NCAM);
    som.oitava[c] = (int8_t)clamp(som.oitava[c] + d, -2, 2);
    mudou();
    junta_num(s, sizeof s, som.oitava[c], 1);
    mostra_cam(c, "Oitava", s, -1, -1);
}
static void tom(int32_t v)
{
    ajustes.tom = (int8_t)clamp(v, -12, 12);
    mudou();
    mostra_num("Tom", ajustes.tom, 1, "", -1);
}

/* ---- ajustes */
static void ajuste_muda(int32_t d)
{
    static const uint8_t ALCANCE[6] = {1, 2, 3, 5, 7, 12};
    int32_t i;
    switch (linha) {
    case AJ_TOQUE: ajustes.toque = (uint8_t)clamp(ajustes.toque + d, 0, NTOQUES - 1); break;
    case AJ_ALCANCE:
        for (i = 0; i < 5 && ALCANCE[i] < ajustes.alcance; i++)
            ;
        ajustes.alcance = ALCANCE[clamp(i + d, 0, 5)];
        break;
    case AJ_PEDAL: ajustes.pedal = (uint8_t)clamp(ajustes.pedal + d, 0, NPEDAIS - 1); break;
    case AJ_PROCURAR: ajustes.procurar = d > 0; break;
    case AJ_CANAL: ajustes.canal = (uint8_t)clamp(ajustes.canal + d, 0, CANAL_TODOS); break;
    case AJ_LUZ: ajustes.luz = (uint8_t)clamp(ajustes.luz + d, 1, 4); break;
    case AJ_DOIS: ajustes.dois = d > 0; break;
    default: break;
    }
    mudou();
}

/* ---- faders: ha volume guardado na cena, entao o fader so assume quando passa pelo valor que esta valendo; sem isso o
 * volume pularia no primeiro movimento depois de trocar de cena */
static void faders(void)
{
    const char *oque = ctl.banco == BANCO_REVERB ? "Reverb" : "Volume";
    int i;
    if (plat_pedal_ago() < PLAT_PEDAL_SETTLE) {
        ctl.parou = 1;
        return;
    }
    for (i = 0; ctl.parou && i < 4; i++) {   /* a leitura de agora vira a referencia, sem mexer no volume */
        int pos = plat_fader(i), v = *fader_de((uint32_t)i);
        if (pos < 0 || ctl.fader[i] < 0)
            continue;
        if (ctl.pego[i] && (pos - v > 1 || v - pos > 1))
            ctl.pego[i] = 2;
        ctl.fader[i] = (int16_t)pos;
    }
    ctl.parou = 0;
    for (i = 0; i < 4; i++) {
        int pos = plat_fader(i), ref = ctl.fader[i], v = *fader_de((uint32_t)i);
        if (pos < 0)
            continue;
        if (ref < 0) {
            ctl.fader[i] = (int16_t)pos;
            ctl.fader_valor[i] = (uint8_t)v;
            ctl.pego[i] = pos - v <= 3 && v - pos <= 3;
            continue;
        }
        if (v != ctl.fader_valor[i]) {   /* uma cena ou o banco mudou o valor */
            ctl.fader_valor[i] = (uint8_t)v;
            ctl.pego[i] = ref - v <= 3 && v - ref <= 3;
        }
        if (pos - ref < 2 && ref - pos < 2 && !(pos != ref && (pos == 0 || pos == 127)))
            continue;                    /* parado (um passo e ruido) */
        if (!ctl.pego[i])
            ctl.pego[i] = (ref - v) * (pos - v) <= 0 || (pos - v <= 3 && v - pos <= 3);
        ctl.fader[i] = (int16_t)pos;
        if (ctl.pego[i]) {
            char s[4] = {0};
            if (ctl.pego[i] == 2u) {     /* o volume anda com o fader, na proporcao do que falta, e chega nele aos poucos */
                int passo = pos > ref ? pos - ref : ref - pos, n = pos < ref ? v * pos / ref : 127 - (127 - v) * (127 - pos) / (127 - ref);
                n -= clamp(n - pos, -(passo + 1) / 2, (passo + 1) / 2);
                if (n - pos <= 1 && pos - n <= 1)
                    ctl.pego[i] = 1;
                v = n;
            }
            if (ctl.pego[i] == 1u)
                v = pos;
            *fader_de((uint32_t)i) = ctl.fader_valor[i] = (uint8_t)v;
            mudou();
            junta_num(s, sizeof s, v * 100 / 127, 0);
            mostra_cam((uint32_t)i, oque, s, v, -1);
        } else {
            mostra_cam((uint32_t)i, oque, pos < v ? "suba" : "desça", pos, v);
        }
    }
}

static void knobs(void)
{
    static const char *const EQ[3] = {"Grave", "Médio", "Agudo"};
    static const uint8_t EQ_K[3] = {EN_SELECT, EN_ALGO, EN_PRESET};
    int32_t d;
    uint32_t i, g;
    for (i = 0; i < NCAM; i++) {
        int32_t v;
        char s[6] = {0};
        if ((d = plat_enc(EN_K1 + (int)i)) == 0)
            continue;
        if (tela_atual == TELA_AJUSTES && i >= 2u) {   /* K3 escolhe, K4 muda */
            if (i == 2u)
                linha = (uint8_t)clamp(linha + (d > 0 ? 1 : -1), 0, NAJUSTES - 1);
            else
                ajuste_muda(d > 0 ? 1 : -1);
            tela_tudo();
            continue;
        }
        v = clamp(som.brilho[i] + d * 4, 0, 127);
        som.brilho[i] = (uint8_t)(v >= 124 ? 127 : v);
        mudou();
        junta_num(s, sizeof s, ((int32_t)som.brilho[i] - 64) * 100 / (v >= 64 ? 63 : 64), 1);
        mostra_cam(i, "Brilho", s, som.brilho[i], -1);
    }
    for (i = 0; i < 3u; i++)
        if ((d = plat_enc(EQ_K[i])) != 0) {
            ajustes.eq[i] = (int8_t)clamp(ajustes.eq[i] + d, -12, 12);
            mudou();
            mostra_num(EQ[i], ajustes.eq[i], 1, " dB", (ajustes.eq[i] + 12) * 127 / 24);
        }
    g = KNOB_GERAL_LE();
    if (g != ajustes.geral && (g > ajustes.geral + 1u || ajustes.geral > g + 1u)) {
        ajustes.geral = (uint16_t)g;
        mudou();
        mostra_num("Volume geral", (int32_t)(g * 100u / 1023u), 0, "", (int)(g * 127u / 1023u));
    }
}

static void panico(void)
{
    panico_n++;
    mudou();
    aviso("PÂNICO", "silêncio", AVISO_ALERTA);
}

static void controles_le(void)
{
    uint32_t b = plat_buttons(), x = plat_smk_buttons(), desce = b & ~ctl.bot, sobe = ctl.bot & ~b;
    uint32_t xd = x & ~ctl.extra, i;
    ctl.extra = x;
    ctl.bot = b;
    if (desce >> B_REC & 1u)             /* primeiro de tudo */
        panico();
    pads_le();
    for (i = 0; i < NCENAS; i++) {
        if (desce >> BOTAO_CENA[i] & 1u)
            cena_aperta(i);
        if ((sobe >> BOTAO_CENA[i] & 1u) && ctl.cena == (int8_t)i)
            cena_solta();
    }
    if (desce >> B_OCTDN & 1u)
        oitava(-1, b >> B_OCTUP & 1u);
    if (desce >> B_OCTUP & 1u)
        oitava(1, b >> B_OCTDN & 1u);
    if (xd & (1u << SB_LEFT | 1u << SB_RIGHT))
        tom((x >> SB_LEFT & 1u) && (x >> SB_RIGHT & 1u) ? 0 : ajustes.tom + (xd >> SB_RIGHT & 1u ? 1 : -1));
    if (xd >> SB_FADER_BANK & 1u) {
        ctl.banco ^= 1u;
        mostra("Faders", ctl.banco == BANCO_REVERB ? "Reverb" : "Volume", -1, -1);
    }
    if (desce >> B_PLAY & 1u)            /* a tela de tocar; ja nela, a lista das cenas */
        vai(tela_atual == TELA_TOCAR ? TELA_CENAS : TELA_TOCAR);
    if (desce >> B_GLO & 1u) {
        ctl.t_globo = 0;
        if (tela_atual != TELA_USB)
            vai(TELA_USB);
        else if (porta.modo == PORTA_COMPUTADOR)
            porta_procura();
        else if (porta.modo != PORTA_TECLADO)
            porta_solta();
        else
            ctl.t_globo = plat_ms() | 1u;
    }
    if (sobe >> B_GLO & 1u)
        ctl.t_globo = 0;
    if (desce >> B_SAVE & 1u)
        ctl.t_bt = plat_ms() | 1u;
    if ((sobe >> B_SAVE & 1u) && ctl.t_bt) {
        ctl.t_bt = 0;
        vai(tela_atual == TELA_AJUSTES ? TELA_SOBRE : tela_atual == TELA_SOBRE ? TELA_TESTE : tela_atual == TELA_TESTE ? TELA_TESTE2
            : tela_atual == TELA_TESTE2 ? TELA_TOCAR : TELA_AJUSTES);
    }
    faders();
    knobs();
    if (ctl.cena >= 0)
        cena_segura();
}

static void controles_tempo(void)        /* o que depende de segurar, e o que o audio quer dizer */
{
    if (ped.aviso) {
        aviso("Pedal", ped.aviso == 1u ? "repouso novo" : "como antes", AVISO_NORMAL);
        ped.aviso = 0;
    }
    if (ctl.t_globo && plat_ms() - ctl.t_globo >= 2000u) {
        ctl.t_globo = 0;
        porta_solta();
    }
    if (ctl.t_bt && tela_atual >= TELA_TESTE && plat_ms() - ctl.t_bt >= 2000u) {
        ctl.t_bt = 0;
        plat_audio_clear();
        na_causa.notas = na_causa.vozes = na_causa.troca = 0;
        no_pico.vozes = no_pico.notas = no_pico.vozes_max = no_pico.camadas = 0;
        no_pico.pct = 0;
        {
            plat_pedal_dev_t d;
            plat_pedal_dev(&d, 1);
        }
        aviso("Diagnóstico", "zerado", AVISO_NORMAL);
    }
    if (ctl.t_bt && tela_atual == TELA_AJUSTES && linha == AJ_FABRICA && plat_ms() - ctl.t_bt >= 3000u) {
        ctl.t_bt = 0;
        copia(cenas, CENA_FABRICA, sizeof cenas);
        mudou();
        aviso("Cenas de fábrica", "de volta", AVISO_NORMAL);
    }
}

/* ---- gravar: so no silencio, porque apagar a flash para o som por um instante. As cenas primeiro. */
static void estado_guarda_quando_quieto(void)
{
    static uint32_t t_muda, t_erro;
    static reg_estado_t visto;
    reg_estado_t e;
    static uint8_t erro;
    if (ctl.cena >= 0 || copia_andando() || !silencio_ms(1200u) || (erro && plat_ms() - t_erro < 30000u))
        return;
    if (cenas_por_gravar() && !(futuro & FUTURO_CENAS)) {
        static reg_cenas_t c;
        monta_cenas(&c);
        erro = plat_store_save(OBJ_CENAS, &c, sizeof c) != 0;
        if (erro) {
            t_erro = plat_ms();
            aviso("Memória", "não gravou", AVISO_ALERTA);
        } else {
            guardado_cenas = c;
            tela_tudo();
        }
        return;
    }
    monta_estado(&e);
    if (!igual(&e, &visto, sizeof e)) {  /* ainda mexendo: espera parar */
        visto = e;
        t_muda = plat_ms();
        return;
    }
    if ((futuro & FUTURO_ESTADO) || igual(&e, &guardado_estado, sizeof e) || plat_ms() - t_muda < 8000u || !silencio_ms(8000u))
        return;
    erro = plat_store_save(OBJ_ESTADO, &e, sizeof e) != 0;
    if (erro)
        t_erro = plat_ms();
    else
        guardado_estado = e;
}
