/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 autores do SNT37 */
/* O estado do instrumento e o que sobrevive ao desligar.
 *
 * Um "som" e o que uma cena guarda: quatro camadas, cada uma com timbre, oitava, volume, brilho e reverb. A camada 0 e a
 * principal e sempre tem timbre; as outras tres sao extras e podem estar vazias, em qualquer ordem (a camada fica no seu
 * fader e na sua cor quando outra sai). Tom, volume geral, equalizador e os ajustes sao do instrumento, nao da cena.
 *
 * Dois objetos no armazenamento da base (copias A/B com CRC: uma queda de energia no meio deixa a copia anterior). Cada
 * um comeca com um cabecalho nosso: marca, versao e tamanho do corpo. Regra do formato: campos novos entram no fim, e um
 * corpo mais curto (de uma versao antiga) e completado com os valores de fabrica. Todo campo lido e conferido. O que for de
 * uma versao mais nova que esta e lido ate onde se entende, avisado na tela, e nunca gravado por cima.
 * Formato 2 (0.4): por camada, tambem ataque, release, origem, curva e faixa de notas; por cena, nome, tom e reserva. O que
 * ainda nao tem tela fica no valor neutro. Os objetos das versoes 0.1 a 0.3.1 sao outros: sao lidos uma vez, convertidos,
 * e ficam como estavam, para quem voltar a elas. */
#define NCAM 4u                          /* camadas */
_Static_assert(MT_PARTES == NCAM, "o motor tem de ter quatro partes");
#define NCENAS 8u
#define SEM_CENA 255u
#define PASSO_MAX 127

typedef struct {
    int8_t timbre[NCAM];                 /* -1 = vazia (nunca a 0) */
    int8_t oitava[NCAM];                 /* -2 .. 2 */
    uint8_t nivel[NCAM], brilho[NCAM], reverb[NCAM];   /* 0 .. 127 */
    uint8_t ataque[NCAM], solta[NCAM];   /* 0 .. 127, 64 = o do timbre */
    uint8_t origem[NCAM];                /* de que teclado: MT_DE_* */
    uint8_t curva[NCAM];                 /* MT_CURVA_* */
    uint8_t nota_min[NCAM], nota_max[NCAM];   /* 0 .. 127 (guardado; o motor ainda nao usa) */
    uint8_t livre[NCAM];
} som_t;
#define SEM_TOM -128
#define NOME_CENA 12u
typedef struct {
    uint8_t ocupada;
    int8_t tom;                          /* chamar a cena poe este tom; SEM_TOM: deixa o que esta */
    char nome[NOME_CENA];                /* CP1252, zeros ate o fim; vazio: sem nome */
    uint8_t livre[10];                   /* zeros */
    som_t som;
} cena_t;
enum { TOQUE_LEVE, TOQUE_NORMAL, TOQUE_PESADO, TOQUE_FIXO, NTOQUES };
enum { PEDAL_AUTO, PEDAL_ABERTO, PEDAL_FECHADO, NPEDAIS };
enum { CANAL_AUTO = 0, CANAL_TODOS = 17 };   /* 1..16: so aquele */
typedef struct {
    int8_t tom;                          /* -12 .. 12 semitons */
    int8_t eq[3];                        /* -12 .. 12 dB: grave, medio, agudo */
    uint8_t toque, pedal, procurar, canal;
    uint8_t alcance;                     /* da roda de pitch, em semitons */
    uint8_t luz;                         /* dos pads: 1 .. 4 */
    uint8_t cena;                        /* a ultima chamada, ou SEM_CENA */
    uint8_t dois;                        /* 1: ligar o segundo nucleo (vale ao ligar o aparelho) */
    uint16_t geral;                      /* volume geral, 0 .. 1023 */
    uint16_t livre2;
} ajustes_t;

static som_t som;
static ajustes_t ajustes;
static cena_t cenas[NCENAS];

/* ---- fabrica */
/* timbres: 0 piano, 1 eletrico, 2 orgao, 3 metais, 4 arcos, 5 pad, 6 sino, 7 solo */
#define VAZIO -1
#define NEUTRO {64, 64, 64, 64}, {64, 64, 64, 64}, {MT_DE_AMBAS, MT_DE_AMBAS, MT_DE_AMBAS, MT_DE_AMBAS}, {0, 0, 0, 0}, \
               {0, 0, 0, 0}, {127, 127, 127, 127}, {0, 0, 0, 0}
#define CENA(t, v, b, r) {1, SEM_TOM, {0}, {0}, {t, {0, 0, 0, 0}, v, b, r, NEUTRO}}
#define Q(a, b, c, d) {a, b, c, d}
static const cena_t CENA_FABRICA[NCENAS] = {
    /*   timbres                      volume               brilho             reverb           */
    CENA(Q(0, VAZIO, VAZIO, VAZIO), Q(110, 72, 64, 40), Q(64, 64, 64, 64), Q(30, 64, 58, 64)),   /* piano */
    CENA(Q(0, 5, 4, 6), Q(108, 72, 58, 32), Q(64, 56, 58, 56), Q(34, 64, 58, 72)),   /* adoracao: piano, pad, arcos e um sino bem baixo */
    CENA(Q(0, 2, 4, VAZIO), Q(108, 60, 64, 40), Q(64, 56, 60, 64), Q(34, 40, 56, 64)),   /* hino: piano, orgao, arcos */
    CENA(Q(1, 5, 4, VAZIO), Q(100, 80, 50, 40), Q(58, 54, 56, 64), Q(50, 70, 64, 64)),   /* ministracao: eletrico, pad, arcos */
    CENA(Q(2, VAZIO, VAZIO, VAZIO), Q(104, 72, 64, 40), Q(64, 64, 64, 64), Q(30, 64, 58, 64)),   /* orgao */
    CENA(Q(3, 0, 2, VAZIO), Q(98, 90, 56, 40), Q(64, 68, 64, 64), Q(34, 26, 30, 64)),   /* corinho: metais, piano, orgao */
    CENA(Q(6, 5, VAZIO, VAZIO), Q(92, 84, 64, 40), Q(60, 60, 64, 64), Q(60, 70, 58, 64)),   /* sino com pad */
    CENA(Q(7, 5, 4, VAZIO), Q(102, 66, 50, 40), Q(64, 56, 56, 64), Q(48, 64, 60, 64)),   /* solo sobre pad e arcos */
};
static const ajustes_t AJUSTES_FABRICA = {0, {0, 0, 0}, TOQUE_NORMAL, PEDAL_AUTO, 1, CANAL_AUTO, 2, 3, 0, 0, 724, 0};

static int igual(const void *a, const void *b, uint32_t n)
{
    const uint8_t *x = a, *y = b;
    while (n--)
        if (*x++ != *y++)
            return 0;
    return 1;
}
static void copia(void *d, const void *s, uint32_t n)
{
    uint8_t *x = d;
    const uint8_t *y = s;
    while (n--)
        *x++ = *y++;
}

/* ---- conferencia do que veio da memoria */
static int som_vale(const som_t *s)
{
    uint32_t p;
    if (s->timbre[0] < 0)
        return 0;
    for (p = 0; p < NCAM; p++)
        if (s->timbre[p] < -1 || s->timbre[p] >= MT_TIMBRES || s->oitava[p] < -2 || s->oitava[p] > 2 ||
            s->nivel[p] > PASSO_MAX || s->brilho[p] > PASSO_MAX || s->reverb[p] > PASSO_MAX || s->ataque[p] > PASSO_MAX ||
            s->solta[p] > PASSO_MAX || s->origem[p] < MT_DE_SMK || s->origem[p] > MT_DE_AMBAS || s->curva[p] >= MT_CURVAS ||
            s->nota_max[p] > 127u || s->nota_min[p] > s->nota_max[p])
            return 0;
    return 1;
}
static int cena_vale(const cena_t *c)
{
    return c->ocupada <= 1u && (c->tom == SEM_TOM || (c->tom >= -12 && c->tom <= 12)) && som_vale(&c->som);
}
static int som_igual(const som_t *a, const som_t *b)   /* soam igual: os valores de uma camada vazia nao contam */
{
    const uint8_t *x = (const uint8_t *)a, *y = (const uint8_t *)b;
    uint32_t p, k;                       /* (som_t e feito de colunas de NCAM bytes) */
    for (p = 0; p < NCAM; p++) {
        if (a->timbre[p] != b->timbre[p])
            return 0;
        for (k = p; a->timbre[p] >= 0 && k < sizeof *a; k += NCAM)
            if (x[k] != y[k])
                return 0;
    }
    return 1;
}
static void ajustes_confere(ajustes_t *a)            /* campo a campo: um valor estranho volta ao de fabrica */
{
    const ajustes_t *f = &AJUSTES_FABRICA;
    int i;
    if (a->tom < -12 || a->tom > 12)
        a->tom = f->tom;
    for (i = 0; i < 3; i++)
        if (a->eq[i] < -12 || a->eq[i] > 12)
            a->eq[i] = f->eq[i];
    if (a->toque >= NTOQUES)
        a->toque = f->toque;
    if (a->pedal >= NPEDAIS)
        a->pedal = f->pedal;
    a->procurar = a->procurar != 0;
    a->dois = a->dois == 1u;
    if (a->canal > CANAL_TODOS)
        a->canal = f->canal;
    if (a->alcance < 1 || a->alcance > 12)
        a->alcance = f->alcance;
    if (a->luz < 1 || a->luz > 4)
        a->luz = f->luz;
    if (a->cena >= NCENAS)
        a->cena = SEM_CENA;
    if (a->geral > 1023u)
        a->geral = f->geral;
}

/* ---- guardar e ler */
#define MARCA_ESTADO 0x33455453u         /* "STE3" */
#define MARCA_CENAS 0x33435453u          /* "STC3" */
#define VERSAO_FORMATO 1u
typedef struct {
    uint32_t marca;
    uint16_t versao, tamanho;            /* do corpo que segue */
} cabecalho_t;
typedef struct { cabecalho_t c; som_t som; ajustes_t aj; } reg_estado_t;
typedef struct { cabecalho_t c; cena_t cena[NCENAS]; } reg_cenas_t;
_Static_assert(sizeof(som_t) == 48 && sizeof(cena_t) == 72 && sizeof(ajustes_t) == 16, "o formato guardado nao pode mudar");
_Static_assert(sizeof(reg_estado_t) == 72 && sizeof(reg_cenas_t) == 584, "o formato guardado nao pode mudar");
_Static_assert(sizeof(reg_cenas_t) <= PLAT_STORE_MAX, "um setor por copia");

static reg_estado_t guardado_estado;     /* o que esta na memoria permanente (para so gravar o que mudou) */
static reg_cenas_t guardado_cenas;
static uint8_t futuro;                   /* o que veio de uma versao mais nova, e por isso nao se grava: */
enum { FUTURO_CENAS = 1, FUTURO_ESTADO = 2 };

/* reg chega com os valores de fabrica; os bytes lidos entram por cima, ate onde o corpo guardado vai.
 * 1: lido; 0: nao ha nada nosso ali; 2: e de uma versao mais nova: veio o comeco, que se entende; 3: nem o comeco */
static int reg_le(uint32_t obj, void *reg, uint32_t max, uint32_t marca)
{
    static uint8_t b[1024];              /* (um objeto maior chega cortado aqui: o cabecalho diz o tamanho dele) */
    cabecalho_t c;
    int n = plat_store_load(obj, b, sizeof b);
    uint32_t m;
    if (n < (int)sizeof c)
        return 0;
    copia(&c, b, sizeof c);
    if (c.marca != marca)                /* "STC4" onde se espera "STC3": um formato futuro */
        return (c.marca & 0xFFFFFFu) == (marca & 0xFFFFFFu) && c.marca > marca && c.marca >> 24 <= '9' ? 3 : 0;
    m = sizeof c + c.tamanho;
    if (c.versao < 1u || (m > (uint32_t)n && n < (int)sizeof b))
        return 0;                        /* cortado de verdade */
    m = m < (uint32_t)n ? m : (uint32_t)n;
    copia((uint8_t *)reg + sizeof c, b + sizeof c, (m < max ? m : max) - sizeof c);
    return c.versao > VERSAO_FORMATO || m > max ? 2 : 1;
}
static void monta_estado(reg_estado_t *r)
{
    r->c.marca = MARCA_ESTADO;
    r->c.versao = VERSAO_FORMATO;
    r->c.tamanho = sizeof *r - sizeof r->c;
    r->som = som;
    r->aj = ajustes;
}
static void monta_cenas(reg_cenas_t *r)
{
    r->c.marca = MARCA_CENAS;
    r->c.versao = VERSAO_FORMATO;
    r->c.tamanho = sizeof *r - sizeof r->c;
    copia(r->cena, cenas, sizeof cenas);
}

/* ---- das versoes 0.3 e 0.3.1: quatro camadas, so os cinco primeiros valores de cada uma */
#define MARCA_ESTADO2 0x32455453u        /* "STE2" */
#define MARCA_CENAS2 0x32435453u         /* "STC2" */
typedef struct { uint8_t b[5u * NCAM]; } som2_t;   /* timbre, oitava, nivel, brilho, reverb: o comeco do som_t */
typedef struct { uint8_t ocupada, livre; som2_t som; } cena2_t;
typedef struct { cabecalho_t c; som2_t som; ajustes_t aj; } reg_estado2_t;
typedef struct { cabecalho_t c; cena2_t cena[NCENAS]; } reg_cenas2_t;
_Static_assert(sizeof(reg_estado2_t) == 44 && sizeof(reg_cenas2_t) == 184, "como as versoes 0.3 e 0.3.1 gravaram");

static int som_de2(som_t *d, const som2_t *s)
{
    som_t n = CENA_FABRICA[0].som;
    copia(&n, s, sizeof *s);
    if (!som_vale(&n))
        return 0;
    *d = n;
    return 1;
}
static int cenas_de2(void)               /* 1 = havia cenas da 0.3: vem todas, como estavam */
{
    static reg_cenas2_t r;
    uint32_t i;
    for (i = 0; i < NCENAS; i++) {
        r.cena[i].ocupada = 1;
        copia(&r.cena[i].som, &CENA_FABRICA[i].som, sizeof(som2_t));
    }
    if (!reg_le(OBJ_CENAS_03, &r, sizeof r, MARCA_CENAS2))
        return 0;
    for (i = 0; i < NCENAS; i++)
        if (r.cena[i].ocupada <= 1u && som_de2(&cenas[i].som, &r.cena[i].som))
            cenas[i].ocupada = r.cena[i].ocupada;
    return 1;
}
static int estado_de2(void)
{
    static reg_estado2_t r;
    copia(&r.som, &CENA_FABRICA[0].som, sizeof r.som);
    r.aj = AJUSTES_FABRICA;
    if (!reg_le(OBJ_ESTADO_03, &r, sizeof r, MARCA_ESTADO2))
        return 0;
    (void)som_de2(&som, &r.som);
    ajustes = r.aj;
    ajustes_confere(&ajustes);
    return 1;
}

/* ---- das versoes 0.1 e 0.2: duas camadas */
#define MARCA_ESTADO1 0x31455453u        /* "STE1" */
#define MARCA_CENAS1 0x31435453u         /* "STC1" */
typedef struct { int8_t timbre[2], oitava[2]; uint8_t nivel[2], brilho[2], reverb[2]; } som1_t;
typedef struct { uint8_t ocupada, livre; som1_t som; } cena1_t;
typedef struct { cabecalho_t c; som1_t som; uint16_t livre; ajustes_t aj; } reg_estado1_t;
typedef struct { cabecalho_t c; cena1_t cena[NCENAS]; } reg_cenas1_t;
_Static_assert(sizeof(reg_estado1_t) == 36 && sizeof(reg_cenas1_t) == 104, "como as versoes 0.1 e 0.2 gravaram");
static const som1_t CENA1_FABRICA[NCENAS] = {
    {{0, -1}, {0, 0}, {110, 80}, {64, 64}, {30, 45}}, {{0, 5}, {0, 0}, {108, 72}, {64, 56}, {34, 64}},
    {{0, 4}, {0, 0}, {108, 76}, {64, 60}, {34, 58}}, {{1, 5}, {0, 0}, {106, 70}, {64, 56}, {46, 64}},
    {{2, -1}, {0, 0}, {104, 80}, {64, 64}, {30, 45}}, {{3, 4}, {0, 0}, {100, 80}, {64, 64}, {36, 50}},
    {{6, 5}, {0, 0}, {92, 84}, {60, 60}, {60, 70}}, {{7, 5}, {0, 0}, {100, 66}, {64, 56}, {48, 64}}};

static int som_de1(som_t *d, const som1_t *s)    /* 1 = vale: as duas camadas, iguais; as novas, vazias */
{
    som_t n = CENA_FABRICA[0].som;
    uint32_t p;
    for (p = 0; p < 2u; p++) {
        n.timbre[p] = s->timbre[p];
        n.oitava[p] = s->oitava[p];
        n.nivel[p] = s->nivel[p];
        n.brilho[p] = s->brilho[p];
        n.reverb[p] = s->reverb[p];
    }
    if (!som_vale(&n))
        return 0;
    *d = n;
    return 1;
}

/* uma cena que o musico gravou vem como estava; a que ainda era a de fabrica antiga da lugar a nova de fabrica */
static void cenas_de1(void)
{
    static reg_cenas1_t r;
    uint32_t i;
    for (i = 0; i < NCENAS; i++) {
        r.cena[i].ocupada = 1;
        r.cena[i].som = CENA1_FABRICA[i];
    }
    if (!reg_le(OBJ_CENAS1, &r, sizeof r, MARCA_CENAS1))
        return;
    for (i = 0; i < NCENAS; i++)
        if (r.cena[i].ocupada == 1u && !igual(&r.cena[i].som, &CENA1_FABRICA[i], sizeof(som1_t)))
            (void)som_de1(&cenas[i].som, &r.cena[i].som);
}
static void estado_de1(void)
{
    static reg_estado1_t r;
    r.som = CENA1_FABRICA[0];
    r.aj = AJUSTES_FABRICA;
    if (!reg_le(OBJ_ESTADO1, &r, sizeof r, MARCA_ESTADO1))
        return;
    ajustes = r.aj;
    ajustes_confere(&ajustes);
    if (ajustes.cena < NCENAS && igual(&r.som, &CENA1_FABRICA[ajustes.cena], sizeof r.som) &&
        igual(&cenas[ajustes.cena], &CENA_FABRICA[ajustes.cena], sizeof(cena_t)))
        som = cenas[ajustes.cena].som;           /* parado numa cena de fabrica: na nova */
    else
        (void)som_de1(&som, &r.som);
}

static void estado_inicia(void)
{
    uint32_t i;
    int le;
    copia(cenas, CENA_FABRICA, sizeof cenas);
    som = cenas[0].som;
    ajustes = AJUSTES_FABRICA;
    futuro = 0;
    monta_estado(&guardado_estado);
    monta_cenas(&guardado_cenas);
    le = reg_le(OBJ_CENAS, &guardado_cenas, sizeof guardado_cenas, MARCA_CENAS);
    if (le == 1 || le == 2) {
        for (i = 0; i < NCENAS; i++) {
            cenas[i] = guardado_cenas.cena[i];
            if (!cena_vale(&cenas[i]))
                cenas[i] = CENA_FABRICA[i];
        }
    } else if (!cenas_de2()) {
        cenas_de1();                     /* (difere do que esta guardado: vai a memoria no primeiro silencio) */
    }
    if (le >= 2)
        futuro |= FUTURO_CENAS;
    le = reg_le(OBJ_ESTADO, &guardado_estado, sizeof guardado_estado, MARCA_ESTADO);
    if (le == 1 || le == 2) {
        if (som_vale(&guardado_estado.som))
            som = guardado_estado.som;
        ajustes = guardado_estado.aj;
        ajustes_confere(&ajustes);
    } else if (!estado_de2()) {
        estado_de1();
    }
    if (le >= 2)
        futuro |= FUTURO_ESTADO;
}

static int cena_mudada(void)             /* o som ja nao e o da cena chamada */
{
    return ajustes.cena < NCENAS && !som_igual(&som, &cenas[ajustes.cena].som);
}
static int cenas_por_gravar(void) { return !igual(cenas, guardado_cenas.cena, sizeof cenas); }
