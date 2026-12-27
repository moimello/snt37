/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 autores do SNT37 */
/* As telas do SNT37: ambar sobre azul-noite. Uma tela e desenhada em seis faixas de 40 linhas, e so vai ao visor a faixa
 * que mudou: uma faixa leva ~13 ms no visor do SMK-37, e entre uma e outra os controles sao lidos. */
#define NOITE RGB(8, 14, 38)
#define NOITE2 RGB(20, 30, 70)
#define NOITE3 RGB(44, 60, 118)
#define AMBAR RGB(255, 176, 0)
#define AMBAR2 RGB(196, 128, 20)
#define GELO RGB(150, 196, 255)
#define VERDE RGB(116, 236, 140)
#define ROSA RGB(255, 138, 214)
#define CLARO RGB(232, 238, 252)
#define APAGADO RGB(134, 148, 190)
#define ALERTA RGB(255, 96, 64)

static const uint16_t COR_CAM[NCAM] = {AMBAR, GELO, VERDE, ROSA};   /* a camada: na tela e no pad */
static uint8_t faixas_pendentes;
static uint32_t faixa_soma[6];

static void tela_tudo(void) { faixas_pendentes = 0x3Fu; }
static void painel_fecha(void)
{
    if (painel.ate)
        tela_tudo();
    painel.ate = 0;
}

static void ann_sem_acento(const char *a, const char *b)   /* o leitor de tela da base fala so ASCII */
{
    static const char DE[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYPsaaaaaaaceeeeiiiidnooooo/ouuuuypy";
    char t[48];
    uint32_t n = 0, v;
    if (!ann_on())
        return;
    for (v = 0; v < 2u; v++) {
        const char *s = v ? b : a;
        while (*s && n < sizeof t - 2u) {
            uint32_t c = cv_char(&s);
            t[n++] = c >= 0xC0u ? DE[c - 0xC0u] : c < 127u ? (char)c : ' ';
        }
        t[n++] = v ? 0 : ' ';
    }
    ann_say(t, 0, ANN_NOW);
}

static void mostra(const char *titulo, const char *valor, int barra, int alvo)
{
    painel.titulo[0] = painel.valor[0] = 0;
    junta(painel.titulo, sizeof painel.titulo, titulo);
    junta(painel.valor, sizeof painel.valor, valor);
    painel.barra = (int16_t)barra;
    painel.alvo = (int16_t)alvo;
    painel.cor = AVISO_NORMAL;
    painel.ate = (plat_ms() + 1400u) | 1u;
    tela_tudo();
    ann_sem_acento(titulo, valor);
}
static void mostra_num(const char *titulo, int32_t v, int sinal, const char *unidade, int barra)
{
    char t[16] = {0};
    junta_num(t, sizeof t, v, sinal);
    junta(t, sizeof t, unidade);
    mostra(titulo, t, barra, -1);
}
static void mostra_cam(uint32_t c, const char *oque, const char *valor, int barra, int alvo)   /* "Volume 2: Arcos" */
{
    char t[40] = {0};
    junta(t, sizeof t, oque);
    junta(t, sizeof t, " ");
    junta_num(t, sizeof t, (int32_t)c + 1, 0);
    if (oque[0] != 'C') {                /* (em "Camada 2" o valor ja e o nome) */
        junta(t, sizeof t, ": ");
        junta(t, sizeof t, som.timbre[c] < 0 ? "vazia" : mt_nome(som.timbre[c]));
    }
    mostra(t, valor, barra, alvo);
    painel.cor = (uint8_t)(AVISO_CAMADA + c);
}
static void aviso(const char *a, const char *b, int tipo)
{
    mostra(a, b, -1, -1);
    painel.cor = (uint8_t)tipo;
    painel.ate += 600u;
}

/* ---------------------------------------------------------------- pecas --- */
static void barra(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t v127, uint16_t cor)
{
    caixa(x, y, w, h, NOITE2);
    if (v127)
        cv_rect(x + 2, y + 2, (int32_t)((uint32_t)(w - 4) * v127 / 127u), h - 4, cor);
}

static void selo(int32_t x, int32_t y, int32_t w, const char *s, int cheio, uint16_t cor)   /* uma etiqueta */
{
    if (cheio)
        caixa(x, y, w, 30, cor);
    else
        contorno(x, y, w, 30, cor, NOITE);
    txt_meio(x + w / 2, y + 6, &LT_MEDIA, s, cheio ? NOITE : cor);
}

/* ---------------------------------------------------------------- tocar --- */
/* uma camada: o numero do fader na sua cor, o nome, a oitava e a barra do que o fader faz agora. h: a altura da linha;
 * f: a letra, igual em todas */
static void desenha_camada(uint32_t c, int32_t y, int32_t h, const letras_t *f)
{
    char t[8] = {0}, n[2] = {(char)('1' + c), 0};
    const char *s = mt_nome(som.timbre[c]);
    uint16_t cor = COR_CAM[c];
    int32_t bar = h >= 80 ? 14 : 8, corpo = h - bar - (h >= 50 ? 10 : 5), larg = 196;
    if (som.oitava[c]) {
        junta_num(t, sizeof t, som.oitava[c], 1);
        larg -= txt_larg(&LT_MEDIA, t) + 8;
    }
    if (txt_larg(f, s) > larg)
        f = &LT_MEDIA;
    caixa(6, y + (corpo - 26) / 2, 26, 26, cor);
    txt_meio(19, y + (corpo - LT_MEDIA.alt) / 2, &LT_MEDIA, n, NOITE);
    if (!painel.ate) {                   /* o painel cobre os nomes: sem pontas de letra por baixo */
        txt(40, y + (corpo - f->alt) / 2, f, s, cor);
        txt_dir(234, y + (corpo - LT_MEDIA.alt) / 2, &LT_MEDIA, t, CLARO);
    }
    barra(6, y + corpo + 2, 228, bar, ctl.banco == BANCO_REVERB ? som.reverb[c] : som.nivel[c], ctl.banco == BANCO_REVERB ? CLARO : cor);
}

static void desenha_tocar(void)
{
    char t[16];
    uint32_t i, n;
    int c = ajustes.cena < NCENAS;
    t[0] = 0;
    if (c) {
        junta(t, sizeof t, "CENA ");
        junta_num(t, sizeof t, ajustes.cena + 1, 0);
        selo(6, 6, 94, t, !cena_mudada(), AMBAR);
    } else {
        selo(6, 6, 94, "LIVRE", 0, APAGADO);
    }
    if (cenas_por_gravar())              /* gravada, esperando o silencio para ir a memoria */
        caixa(104, 16, 10, 10, ALERTA);
    if (porta.modo == PORTA_TECLADO || porta.modo == PORTA_PROCURA)
        selo(120, 6, 48, "USB", porta.modo == PORTA_TECLADO, GELO);
    t[0] = 0;
    if (ajustes.tom) {
        junta(t, sizeof t, "TOM");
        txt_dir(232, 4, &LT_PEQUENA, t, APAGADO);
        t[0] = 0;
        junta_num(t, sizeof t, ajustes.tom, 1);
        txt_dir(232, 20, &LT_MEDIA, t, AMBAR);
    }
    for (i = n = 0; i < NCAM; i++)
        n += som.timbre[i] >= 0;
    if (n == 1u) {                       /* um timbre so: grande, no meio */
        const char *s = mt_nome(som.timbre[0]);
        const letras_t *f = txt_cabe(s, 228);
        if (!painel.ate)
            txt(6, 88 - (f->alt - LT_GRANDE.alt) / 2, f, s, AMBAR);
        if (som.oitava[0]) {
            t[0] = 0;
            junta(t, sizeof t, "Oitava ");
            junta_num(t, sizeof t, som.oitava[0], 1);
            txt(8, 58, &LT_MEDIA, t, CLARO);
        }
        barra(6, 140, 228, 20, ctl.banco == BANCO_REVERB ? som.reverb[0] : som.nivel[0], ctl.banco == BANCO_REVERB ? CLARO : AMBAR);
    } else {
        int32_t h = 172 / (int32_t)n, y = 43;
        const letras_t *f = n == 2u ? &LT_GRANDE : &LT_CAMADA;
        for (i = 0; i < NCAM; i++)
            if (som.timbre[i] >= 0 && txt_larg(f, mt_nome(som.timbre[i])) > (som.oitava[i] ? 160 : 196))
                f = &LT_CAMADA;
        for (i = 0; i < NCAM; i++)
            if (som.timbre[i] >= 0) {
                desenha_camada(i, y, h, f);
                y += h;
            }
    }
    if (ctl.banco == BANCO_REVERB) {     /* os faders nao estao no volume: aqui e nas barras */
        txt(8, 220, &LT_PEQUENA, "FADERS: REVERB", CLARO);
    } else {
        txt(8, 220, &LT_PEQUENA, "GERAL", APAGADO);
        barra(66, 220, pedal_local || um.pedal ? 98 : 166, 14, ajustes.geral / 8u, CLARO);
    }
    if (pedal_local || um.pedal) {
        caixa(170, 215, 64, 24, CLARO);
        txt_meio(202, 220, &LT_PEQUENA, "PEDAL", NOITE);
    }
}

/* ---------------------------------------------------------------- cenas --- */
/* o nome de um timbre extra na lista: inteiro se for o unico, ou as tres primeiras letras */
static void apelido(char *t, uint32_t max, const char *nome, uint32_t letras)
{
    uint32_t k = 0;
    while (*nome && letras-- && (letras > 2u || *nome != ' ')) {
        const char *q = nome;
        (void)cv_char(&nome);            /* (uma letra acentuada pode ter dois bytes) */
        while (q < nome && k + 1u < max)
            t[k++] = *q++;
    }
    t[k] = 0;
}

static void desenha_cenas(void)
{
    uint32_t i, c;
    for (i = 0; i < NCENAS; i++) {
        const som_t *s = &cenas[i].som;
        const letras_t *f = &LT_LISTA;
        int32_t y = (int32_t)i * 30, x, larg;
        int ativa = ajustes.cena == i;
        char n[2] = {(char)('1' + i), 0}, t[NCAM][16] = {{0}};
        uint32_t extras = 0;
        if (ativa)
            caixa(2, y + 1, 236, 28, AMBAR);
        txt(10, y + 6, &LT_MEDIA, n, ativa ? NOITE : AMBAR);
        if (!cenas[i].ocupada) {
            txt(32, y + 6 + (LT_MEDIA.alt - f->alt) / 2, f, "vazia", ativa ? NOITE : NOITE3);
            continue;
        }
        for (c = 1; c < NCAM; c++)
            extras += s->timbre[c] >= 0;
        larg = 0;
        for (c = 0; c < NCAM; c++)
            if (s->timbre[c] >= 0) {
                apelido(t[c], sizeof t[c], mt_nome(s->timbre[c]), !c || extras == 1u ? 100u : 3u);
                larg += txt_larg(f, t[c]) + (c ? 8 : 0);
            }
        if (larg > 200)
            f = &LT_PEQUENA;
        for (c = 0, x = 32; c < NCAM; c++)
            if (t[c][0])
                x = txt(x, y + 6 + (LT_MEDIA.alt - f->alt) / 2, f, t[c], ativa ? NOITE : c ? COR_CAM[c] : CLARO) + 8;
    }
}

/* -------------------------------------------------------------- ajustes --- */
static void ajuste_texto(uint32_t l, char *v, uint32_t max)
{
    static const char *const TOQUE[NTOQUES] = {"leve", "normal", "pesado", "fixo"};
    static const char *const PEDAL[NPEDAIS] = {"automático", "normal", "invertido"};
    v[0] = 0;
    switch (l) {
    case AJ_TOQUE: junta(v, max, TOQUE[ajustes.toque]); break;
    case AJ_ALCANCE: junta_num(v, max, ajustes.alcance, 0); junta(v, max, ajustes.alcance == 1 ? " semitom" : " semitons"); break;
    case AJ_PEDAL: junta(v, max, PEDAL[ajustes.pedal]); break;
    case AJ_PROCURAR: junta(v, max, ajustes.procurar ? "sim" : "não"); break;
    case AJ_CANAL:
        if (ajustes.canal == CANAL_AUTO)
            junta(v, max, "automático");
        else if (ajustes.canal == CANAL_TODOS)
            junta(v, max, "todos");
        else
            junta_num(v, max, ajustes.canal, 0);
        break;
    case AJ_LUZ: junta_num(v, max, ajustes.luz * 25, 0); junta(v, max, "%"); break;
    case AJ_DOIS:
        junta(v, max, ajustes.dois != dois_pedido ? (ajustes.dois ? "sim, ao religar" : "não, ao religar")
                      : !ajustes.dois ? "não" : plat_cpu2_on() ? "ligado" : "falhou: usa um");
        break;
    default: junta(v, max, "segure BT"); break;
    }
}

static void desenha_ajustes(void)
{
    static const char *const NOME[NAJUSTES] = {"Toque das teclas", "Roda de pitch", "Pedal", "Procurar teclado USB",
                                               "Canal do teclado USB", "Luz dos pads", "Dois núcleos (teste)",
                                               "Cenas de fábrica"};
    uint32_t i, primeira = linha > 3u ? linha - 3u : 0u;
    char v[20];
    for (i = 0; i < 4u && primeira + i < NAJUSTES; i++) {
        uint32_t l = primeira + i;
        int32_t y = (int32_t)i * 53;
        int aqui = l == linha;
        ajuste_texto(l, v, sizeof v);
        if (aqui)
            caixa(2, y + 2, 236, 50, AMBAR);
        txt(12, y + 9, &LT_PEQUENA, NOME[l], aqui ? NOITE : APAGADO);
        txt(12, y + 29, &LT_MEDIA, v, aqui ? NOITE : CLARO);
    }
    cv_rect(0, 215, 240, 1, NOITE3);
    txt_meio(120, 221, &LT_PEQUENA, "K3 escolhe    K4 muda", APAGADO);
}

/* ------------------------------------------------------------------ usb --- */
static void desenha_usb(void)
{
    static const char *const TIT[4] = {"Computador", "Computador", "Procurando", "Ligado"};
    char t[40] = {0};
    int estado = plat_host_state();
    uint16_t cor = porta.modo == PORTA_TECLADO ? AMBAR : porta.modo == PORTA_PROCURA ? GELO : CLARO;
    txt(8, 8, &LT_PEQUENA, "PORTA USB-C", APAGADO);
    txt(6, 34, txt_cabe(TIT[porta.modo], 228), TIT[porta.modo], cor);
    if (porta.modo == PORTA_TECLADO) {
        const char *n = plat_host_name();
        txt(8, 88, txt_larg(&LT_MEDIA, n) <= 224 && txt_tem(&LT_MEDIA, n) ? &LT_MEDIA : &LT_PEQUENA, n[0] ? n : "teclado MIDI", CLARO);
        junta(t, sizeof t, "Ouvindo ");
        if (ajustes.canal == CANAL_TODOS) {
            junta(t, sizeof t, "todos os canais");
        } else if (ajustes.canal == CANAL_AUTO && um.adotado < 0) {
            junta(t, sizeof t, "canais 1, 2 e 3");
        } else {
            junta(t, sizeof t, "canal ");
            junta_num(t, sizeof t, ajustes.canal == CANAL_AUTO ? um.adotado + 1 : ajustes.canal, 0);
        }
        txt(8, 122, &LT_PEQUENA, t, APAGADO);
        txt(8, 200, &LT_PEQUENA, "Segure GLOBE por 2 s para", APAGADO);
        txt(8, 221, &LT_PEQUENA, "devolver ao computador", APAGADO);
    } else if (porta.modo == PORTA_PROCURA) {
        uint32_t s = porta_resta();
        junta_num(t, sizeof t, (int32_t)(s / 60u), 0);
        junta(t, sizeof t, s % 60u < 10u ? ":0" : ":");
        junta_num(t, sizeof t, (int32_t)(s % 60u), 0);
        txt(8, 88, &LT_MEDIA, t, CLARO);
        txt(8, 122, &LT_PEQUENA, estado == HOST_NO_MIDI ? "Algo ligado, mas sem MIDI" : "Nada na porta ainda", APAGADO);
        txt(8, 150, &LT_PEQUENA, "Use hub com fonte própria:", APAGADO);
        txt(8, 171, &LT_PEQUENA, "esta porta não dá energia", APAGADO);
        txt(8, 221, &LT_PEQUENA, "GLOBE desiste", AMBAR);
    } else {
        txt(8, 88, &LT_PEQUENA, plat_usb_computer() ? "Conectado." : porta.desistiu ? "Nenhum teclado em 2 min."
                                : porta.modo == PORTA_ESPERA ? "Esperando um computador..." : "Livre para um computador.", CLARO);
        txt(8, 122, &LT_PEQUENA, "Atualização e gravação de", APAGADO);
        txt(8, 143, &LT_PEQUENA, "áudio funcionam neste modo.", APAGADO);
        txt(8, 221, &LT_PEQUENA, "GLOBE procura um teclado", AMBAR);
    }
}

/* ---------------------------------------------------------------- sobre --- */
static void desenha_sobre(void)
{
    static const char *const L[] = {
        "Programação:", "Claude (Anthropic)", "Plataforma aberta (MPL-2.0):", "Charles Vestal, Leo Kuroshita,", "M. Geisler, Adrien Tibi,", "Kerem Kilic",
        "Piano: Alexander Holm,", "Salamander (CC BY 3.0)", "GPL-3.0; não é da M-VAVE"};
    uint32_t i;
    txt(6, 8, &LT_GRANDE, "SNT37", AMBAR);
    txt_dir(232, 21, &LT_MEDIA, APP_VERSION, CLARO);
    for (i = 0; i < sizeof L / sizeof L[0]; i++)
        txt(8, 50 + (int32_t)i * 20 + (i >= 2u ? 5 : 0) + (i >= 6u ? 5 : 0), &LT_PEQUENA, L[i],
            i == 1u ? AMBAR : i > 2u && i < 6u ? CLARO : APAGADO);
}

/* -------------------------------------------------------- diagnostico --- */
/* para fotografar: o que o audio passou desde que ligou (docs/NO-APARELHO.md explica o codigo) */
static void desenha_teste(void)
{
    static const char LETRA[8] = {'-', 'A', 'F', 'G', 'E'};   /* nada, alivio, falha, gravacao, espera (AUDIO_*) */
    plat_audio_t a;
    char t[40];
    plat_audio(&a);
    txt(8, 6, &LT_MEDIA, "Diagnóstico", AMBAR);
    txt_dir(232, 6, &LT_MEDIA, APP_VERSION, CLARO);
#define LINHA(y, rotulo) txt(8, y, &LT_LISTA, rotulo, APAGADO); t[0] = 0
    LINHA(37, "Áudio, pico");
    junta_num(t, sizeof t, (int32_t)a.avg_pct, 0);
    junta(t, sizeof t, "%, ");
    junta_num(t, sizeof t, (int32_t)a.max_pct, 0);
    junta(t, sizeof t, "%");
    txt_dir(232, 37, &LT_LISTA, t, a.max_pct > 90u ? ALERTA : CLARO);
    LINHA(63, "No pico");                /* camadas ligadas, vozes e notas novas naquele bloco; o maximo de vozes */
    junta(t, sizeof t, "C");
    junta_num(t, sizeof t, no_pico.camadas, 0);
    junta(t, sizeof t, " V");
    junta_num(t, sizeof t, no_pico.vozes, 0);
    junta(t, sizeof t, " N");
    junta_num(t, sizeof t, no_pico.notas, 0);
    junta(t, sizeof t, ", máx ");
    junta_num(t, sizeof t, no_pico.vozes_max, 0);
    txt_dir(232, 63, &LT_LISTA, t, CLARO);
    LINHA(89, "Falhas, alívios");
    junta_num(t, sizeof t, (int32_t)a.late, 0);
    if (a.held) {
        junta(t, sizeof t, " (E");
        junta_num(t, sizeof t, (int32_t)a.held, 0);
        junta(t, sizeof t, ")");
    }
    junta(t, sizeof t, ", ");
    junta_num(t, sizeof t, (int32_t)a.heavy, 0);
    txt_dir(232, 89, &LT_LISTA, t, a.late ? ALERTA : CLARO);
    LINHA(115, "Causa");
    t[0] = LETRA[a.why & 7u];
    t[1] = 0;
    if (a.why) {
        if (a.why != AUDIO_WRITE) {
            junta_num(t, sizeof t, (int32_t)a.why_pct, 0);
            if (a.why == AUDIO_HELD) {   /* a conta foi curta: comecou tarde, tanto por cento de um bloco */
                junta(t, sizeof t, "+");
                junta_num(t, sizeof t, a.why_held > 999u ? 999 : (int32_t)a.why_held, 0);
            }
            junta(t, sizeof t, " N");
            junta_num(t, sizeof t, na_causa.notas, 0);
            junta(t, sizeof t, " V");
            junta_num(t, sizeof t, na_causa.vozes, 0);
            junta(t, sizeof t, na_causa.troca ? " T" : "");
        }
        junta(t, sizeof t, " ");
        junta_num(t, sizeof t, (int32_t)(a.why_ms / 1000u), 0);
        junta(t, sizeof t, " s");
    }
    txt_dir(232, 115, &LT_LISTA, t, a.why ? AMBAR : CLARO);
    LINHA(141, "Gravações");
    junta_num(t, sizeof t, (int32_t)a.writes, 0);
    junta(t, sizeof t, ", ");
    junta_num(t, sizeof t, (int32_t)a.write_ms, 0);
    junta(t, sizeof t, " ms");
    txt_dir(232, 141, &LT_LISTA, t, CLARO);
    if (futuro) {
        LINHA(167, "Memória");
        txt_dir(232, 167, &LT_LISTA, "versão nova", ALERTA);
    }
    txt(8, 221, &LT_PEQUENA, "Segure BT: zera", AMBAR);
    t[0] = 0;                            /* nucleos: 1; 2; ou 1 e por que o segundo saiu */
    junta(t, sizeof t, plat_cpu2_on() ? "2 núcl." : "1 núcl.");
    if (dois_pedido && !plat_cpu2_on()) {
        junta(t, sizeof t, " E");
        junta_num(t, sizeof t, plat_cpu2_gave_up(), 0);
    }
    txt_dir(232, 221, &LT_PEQUENA, t, APAGADO);
}

/* os sensores: a calibracao de fabrica e o que o pedal faz com os outros. Desvio: o mais longe que um fader, uma roda ou um
 * pad parado foi da leitura dele (de 0 a 1023) nos 40 ms depois de uma pisada */
static void desenha_teste2(void)
{
    plat_pedal_dev_t d;
    int32_t bruto, centro;
    char t[40];
    plat_pedal_dev(&d, 0);
    plat_wheel_raw(&bruto, &centro);
    txt(8, 6, &LT_MEDIA, "Sensores", AMBAR);
    txt_dir(232, 6, &LT_MEDIA, APP_VERSION, CLARO);
    LINHA(37, "Calibração");
    junta(t, sizeof t, plat_calibration() ? "ok" : "padrão");
    txt_dir(232, 37, &LT_LISTA, t, plat_calibration() ? CLARO : ALERTA);
    LINHA(63, "Pedal, repouso");
    junta_num(t, sizeof t, plat_pedal_raw(), 0);
    junta(t, sizeof t, ped.repouso ? ", alto" : ", baixo");
    txt_dir(232, 63, &LT_LISTA, t, CLARO);
    LINHA(89, "Pisadas");
    junta_num(t, sizeof t, d.moves, 0);
    txt_dir(232, 89, &LT_LISTA, t, CLARO);
    LINHA(115, "Desvio: fader, roda");
    junta_num(t, sizeof t, d.fader, 0);
    junta(t, sizeof t, ", ");
    junta_num(t, sizeof t, d.wheel, 0);
    txt_dir(232, 115, &LT_LISTA, t, AMBAR);
    LINHA(141, "Desvio: pad");
    junta_num(t, sizeof t, d.pad, 0);
    txt_dir(232, 141, &LT_LISTA, t, AMBAR);
    LINHA(167, "Roda, repouso");
    junta_num(t, sizeof t, bruto, 0);
    junta(t, sizeof t, ", ");
    junta_num(t, sizeof t, centro, 0);
    txt_dir(232, 167, &LT_LISTA, t, CLARO);
    LINHA(193, "Bend, USB");
    junta_num(t, sizeof t, roda_pitch, 1);
    junta(t, sizeof t, ", ");
    junta_num(t, sizeof t, um.bend, 1);
    txt_dir(232, 193, &LT_LISTA, t, CLARO);
#undef LINHA
    txt(8, 221, &LT_PEQUENA, "Segure BT: zera", AMBAR);
}

/* o controle em que se mexeu, grande, por cima de qualquer tela */
static void desenha_painel(void)
{
    uint16_t cor = painel.cor == AVISO_ALERTA ? ALERTA : painel.cor >= AVISO_CAMADA ? COR_CAM[painel.cor - AVISO_CAMADA] : AMBAR;
    int32_t larg = 0;
    const char *s;
    const letras_t *f = &LT_ENORME;
    int numero = painel.valor[0] != 0;
    for (s = painel.valor; *s; s++)      /* a letra enorme so tem algarismos e sinais */
        numero &= letra(f, (uint8_t)*s) != 0;
    if (!numero)
        f = txt_cabe(painel.valor, 208);
    larg = txt_larg(f, painel.valor);
    contorno(4, 42, 232, 148, cor, NOITE2);
    txt_meio(120, 60, txt_larg(&LT_MEDIA, painel.titulo) <= 220 ? &LT_MEDIA : &LT_LISTA, painel.titulo, CLARO);
    txt(120 - larg / 2, (painel.barra >= 0 ? 125 : 135) - f->alt / 2, f, painel.valor, cor);
    if (painel.barra >= 0) {
        caixa(20, 168, 200, 12, NOITE);
        cv_rect(22, 170, painel.barra * 196 / 127, 8, painel.alvo >= 0 ? APAGADO : cor);
        if (painel.alvo >= 0)            /* onde esta o valor que vale: leve o fader ate la */
            cv_rect(20 + painel.alvo * 196 / 127, 164, 4, 20, cor);
    }
}

static void tela_passo(void)
{
    uint32_t k;
    if (painel.ate && (int32_t)(plat_ms() - painel.ate) > 0)
        painel_fecha();
    {   /* o que muda sozinho */
        static uint8_t ped, mudada;
        static uint32_t s;
        uint8_t p = pedal_local || um.pedal, m = (uint8_t)(cenas_por_gravar() << 1);
        if (p != ped || m != mudada || (tela_atual >= TELA_SOBRE && plat_ms() - s > (tela_atual >= TELA_TESTE ? 250u : 500u)) ||
            (tela_atual == TELA_USB && plat_ms() - s > 500u))
            tela_tudo(), ped = p, mudada = m, s = plat_ms();
    }
    for (k = 0; k < 6u && faixas_pendentes; k++) {
        uint32_t i, n = 240u * 40u, soma = 2166136261u;
        if (!(faixas_pendentes >> k & 1u))
            continue;
        faixas_pendentes &= (uint8_t)~(1u << k);
        cv_begin(240, 40, NOITE);
        cv_oy = -(int32_t)(k * 40u);
        switch (tela_atual) {
        case TELA_CENAS: desenha_cenas(); break;
        case TELA_AJUSTES: desenha_ajustes(); break;
        case TELA_USB: desenha_usb(); break;
        case TELA_SOBRE: desenha_sobre(); break;
        case TELA_TESTE: desenha_teste(); break;
        case TELA_TESTE2: desenha_teste2(); break;
        default: desenha_tocar(); break;
        }
        if (painel.ate)
            desenha_painel();
        for (i = 0; i < n; i++)
            soma = (soma ^ cv_px[i]) * 16777619u;
        if (soma == faixa_soma[k])
            continue;                    /* igual a que esta no visor */
        faixa_soma[k] = soma;
        cv_blit(0, k * 40u);
        return;                          /* uma por vez: os controles primeiro */
    }
}

static void tela_abertura(void)
{
    uint32_t k;
    for (k = 0; k < 6u; k++) {
        cv_begin(240, 40, NOITE);
        cv_oy = -(int32_t)(k * 40u);
        txt_meio(120, 84, &LT_GRANDE, "SNT37", AMBAR);
        cv_rect(70, 128, 100, 3, AMBAR);
        txt_meio(120, 146, &LT_PEQUENA, "sintetizador de palco", CLARO);
        cv_blit(0, k * 40u);
        faixa_soma[k] = 0;
    }
    lcd_sync();
}

/* ---------------------------------------------------------------- luzes --- */
static void luzes(void)
{
    uint32_t i, b = 0, x = 0, pisca = plat_ms() / 350u & 1u, l = ajustes.luz;
    static const uint8_t PAD_COR[NCAM][3] = {{63, 34, 0}, {8, 32, 63}, {6, 58, 12}, {62, 8, 40}};   /* as de COR_CAM, no LED */
    for (i = 0; i < 16u; i++) {
        uint32_t t = i & 7u;
        int c = i < 8u ? (som.timbre[0] == (int8_t)t ? 0 : -1) : camada_de((int)t);
        if ((int)t >= mt_timbres())
            plat_pad_rgb((int)i, 0, 0, 0);
        else if (c >= 0)
            plat_pad_rgb((int)i, (uint8_t)(PAD_COR[c][0] * l), (uint8_t)(PAD_COR[c][1] * l), (uint8_t)(PAD_COR[c][2] * l));
        else if (i < 8u)
            plat_pad_rgb((int)i, (uint8_t)(5u * l), (uint8_t)(2u * l), 0);
        else
            plat_pad_rgb((int)i, (uint8_t)(2u * l), (uint8_t)(2u * l), (uint8_t)(3u * l));
    }
    for (i = 0; i < NCAM; i++)
        if (som.timbre[i] >= 0 && som.oitava[i])
            b |= 1u << (som.oitava[i] < 0 ? B_OCTDN : B_OCTUP);
    if (ctl.cena >= 0 && ctl.fase == 1)
        b |= pisca << BOTAO_CENA[ctl.cena];
    else if (ajustes.cena < NCENAS && (!cena_mudada() || pisca))
        b |= 1u << BOTAO_CENA[ajustes.cena];
    if (porta.modo == PORTA_TECLADO || (porta.modo == PORTA_PROCURA && pisca))
        b |= 1u << B_GLO;
    if (tela_atual == TELA_AJUSTES || tela_atual >= TELA_SOBRE)
        b |= 1u << B_SAVE;
    if (tela_atual == TELA_TOCAR)
        b |= LED_PLAY_GREEN;
    if (painel.ate && painel.cor == AVISO_ALERTA)
        b |= 1u << B_REC;
    if (ajustes.tom < 0)
        x |= 1u << SB_LEFT;
    if (ajustes.tom > 0)
        x |= 1u << SB_RIGHT;
    if (ctl.banco == BANCO_REVERB)
        x |= 1u << SB_FADER_BANK;
    plat_smk_leds(x);
    plat_lights(b, 0, 0, 0, 0);
}
