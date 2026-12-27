/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 autores do SNT37 */
/* Motor de som do SNT37. Ver docs/TIMBRES.md. Unidade unica: inclui os outros arquivos desta pasta.
 * O som e feito em trechos de QN quadros; notas, volumes e botoes valem a partir do trecho seguinte. */
#include "motor.h"

/* sem <string.h>: a base compila sem libc e oferece memset, memcpy e memmove */
#define memmove __builtin_memmove
/* por palavra, em n_zera e n_copia: assim os testes contam quantos bytes cada bloco zera */
#define memset(p, c, n) n_zera(p, n)
#define memcpy(d, s, n) n_copia(d, s, n)
#if defined(__PI32V2__) && !defined(MT_SEM_POOL)
#define MT_GRANDE __attribute__((section(".pool")))        /* buffers grandes: a regiao da fm1-base para eles */
#else
#define MT_GRANDE
#endif

#define QN 32                        /* quadros por trecho: 0,73 ms */
#define ATRASO 1024                  /* linha do chorus/rotor de cada canal, 23 ms */
#define CANAIS 12                    /* quatro partes, quatro caudas de timbres trocados e quatro que ainda estao saindo */
#define CAUDAS 4
#define TRECHOS 4                    /* trechos por entrega: um mt_render de 128 quadros */
#define VOZES 48
#define PARCIAIS 288
#define FILA 100                     /* notas esperando nascer: as teclas dos dois teclados cabem todas */
#define PARTOS 14                    /* vozes que nascem por bloco de 128 quadros: dez notas em quatro camadas cabem em tres blocos */
#define PRAZO 8                      /* trechos: no terceiro bloco (5,8 ms) nasce o que couber, e o resto ja nao caberia no orcamento */
#define RODAS 91                     /* rodas tonais: notas 24 a 114 */
#ifndef MT_ORCAMENTO
#define MT_ORCAMENTO 4000            /* ciclos por amostra que o motor se permite (de 7256 a 320 MHz) */
#endif
#ifndef MT_ORC_CAMADAS
#define MT_ORC_CAMADAS 0             /* a mais com tres ou quatro camadas: nada, ate haver folga medida no aparelho (docs/TIMBRES.md) */
#endif

#include "mat.h"
#include "nucleos.h"
#include "custos.h"
#include "efeitos.h"
#include "amostras.h"
#include "timbres.h"
#include "partida.h"

#define DT ((float)QN / FS)

enum { V_LIVRE, V_PRESA, V_PEDAL, V_SOLTA, V_CORTADA };

typedef struct {
    uint8_t estado, canal, origem, tecla;
    int16_t nota;
    uint8_t ataque, natq;            /* trechos de rampa que faltam (modal) */
    uint8_t adiada;                  /* solta antes de nascer: 1 solta, 2 fica com o pedal, quando chegar em solta_em */
    uint8_t velha;                   /* ja soava quando a cena trocou e o timbre voltou: cede como as caudas */
    uint32_t solta_em;
    uint8_t magra;                   /* nasceu com tres ou mais camadas: menos osciladores */
    uint32_t idade, sem;             /* sem: sorteio proprio, para os dois nucleos nao dividirem um */
    float sol, rampa, sobe;          /* soltura, vezes a do timbre; entrada mais lenta que a do timbre: 0..1 e passo */
    float vel, nivel;                /* nivel: envelope estimado, para o roubo */
    float g[2];                      /* ganho atual por lado */
    union {
        struct {
            Leitor l;
            float d[4], s[2], env, dg, sol, a, g, b;       /* d: pontos que a interpolacao ainda usa */
            uint32_t pos;
            uint8_t laco;
        } a;
        struct {
            uint32_t f[6];
            float s[2][4];
            float env, fenv, t, alt, altalvo, oit;
            float der[4], deralvo[4], desl, passeio, passeioalvo;
            float cata, cfata, peso, sopro, filtro[2][3];  /* passos dos envelopes; peso da velocity; ruido */
            uint32_t vib, inc[6];
            uint8_t fase, ffase;
        } s;
        struct {
            Fm corpo, lamina;
            float a[2], x[2], qa[2], qx[2];                /* amplitudes, indices e quedas por trecho */
        } e;
        struct {
            uint8_t fecha[9];        /* trechos ate o contato de cada barra mudar */
            uint8_t r[10];           /* a roda de cada barra e a da percussao */
            uint16_t ligada;         /* contatos fechados */
            uint8_t perc, mexe;      /* mexe: trechos em que algum contato ainda pode mudar */
        } o;
    } u;
} Voz;

typedef struct {
    int8_t grav;                     /* gravado(timbre) */
    int8_t timbre, parte;            /* parte -1: cauda de um timbre que ja foi trocado */
    uint8_t ativo, som, rapido, faixa, nafila;             /* nafila: notas deste canal por nascer */
    uint8_t era, apaga;              /* cauda: que parte era; apaga: some neste trecho, para dar lugar as notas novas */
    uint32_t ordem;                  /* quando virou cauda */
    int16_t resto;                   /* trechos de efeito depois da ultima voz */
    float nivel, nivela, envio, envioa, brilho, brilhoa;
    float l[QN], r[QN], at[ATRASO + QN + 8];
    int32_t w;
    uint32_t lfo[3];
    float d[4], amp[4];
    int16_t ap[4];
    float sopro;                     /* ruido de arco/sopro pedido pelas vozes neste trecho */
    float soproa, estreito;
    float hp[2][2], corpo[2][3][2], pol[2][2], hz, grave;
    Biq khp;
    /* orgao */
    float roda[RODAS], alvo[RODAS], barras[RODAS], perc, vrot[2], passa, clique;
    uint32_t rot[2];
    uint8_t mudou, nperc, rperc[128][2];           /* nas rodas que a percussao toca: roda e barra (9: percussao), na ordem da soma */
    /* mono */
    uint8_t pilha[16][2], npilha, pvel;
} Canal;

static Voz vz[VOZES];
MT_GRANDE static Canal cn[CANAIS];
MT_GRANDE static Parcial pc[PARCIAIS];
static struct {
    int8_t oitava, timbre;
    float nivel, brilho, reverb;
    float ata, sol;                  /* tempo de ataque e de soltura, vezes o do timbre */
    uint8_t origem, curva;
    int8_t canal;
} pt[MT_PARTES];
static struct {
    float bend, benda, semitons, mod, moda;
    int tom;
    uint32_t ordem;
    uint8_t pedal[2], calar;
    uint32_t agora;                  /* trechos desde o inicio */
    uint32_t quando;                 /* o ultimo aviso de bloco cheio */
    int teto, nasceram, folego;      /* nascimentos: quantos por bloco, quantos no ultimo, e quantos seguidos ainda pode */
    int alivio;                      /* 0..20: quanto o orcamento encolheu a pedido do app */
    int pmax, pteto, custo;        /* parciais: alvo e teto; custo estimado do trecho */
    float fim;                       /* saida das vozes roubadas, por trecho */
    float corte;                     /* parciais abaixo disto saem */
    uint8_t eq[3];
    Biq keq[3];
    float seq[3][2][2];
    float folga;                     /* tres e quatro camadas somam mais: cada uma recua um pouco */
    int32_t fila[2 * QN * TRECHOS];
    int nfila, tfila;
    int (*roda)(void (*f)(uint32_t), uint32_t arg);
    int (*espera)(void);
} gm;
static float ruido[TRECHOS][QN], ruido_d[TRECHOS][QN], ruido_s[2][2];

/* Meia mesa. As vozes e os canais de um mt_render se dividem em ate duas faixas, que so leem o que e comum e so escrevem no que e
 * seu: podem rodar uma depois da outra ou uma em cada nucleo. Reverb, EQ e limitador vem depois, com as duas somadas. */
typedef struct {
    float mist[2][TRECHOS][QN], env[2][TRECHOS][QN];
    float a[QN], b[QN], c[QN], d[4 * QN + 8];              /* rascunho */
    int custo, k;                                          /* k: trecho da vez */
    uint32_t agora;
    float moda, folga;
    int nv, nc;
    uint8_t lista[VOZES], canais[CANAIS];                  /* so as minhas: a outra faixa pode estar mudando as dela */
} Faixa;
MT_GRANDE static Faixa fx[2];
static struct { int n, faixas; float moda[TRECHOS], folga[TRECHOS]; uint32_t agora; } lote;

static const uint8_t *bc;            /* o banco; 0: sem amostras */

/* instrumento gravado deste timbre, ou -1 */
static int gravado(int t)
{
    if (!bc)
        return -1;
#ifdef MT_ARCOS_GRAVADOS                              /* so para comparar no computador: banco feito com --cordas */
    return t == T_PIANO ? 0 : t == T_ARCOS ? 1 : -1;
#else
    return t == T_PIANO ? 0 : t == T_METAIS ? 1 : -1;
#endif
}

/* aproxima x do alvo e chega de verdade: sem isto a cauda exponencial vira numero subnormal e nunca acaba */
static inline void chega(float *x, float alvo, float k)
{
    float d = alvo - *x;
    *x = d < 1e-5f && d > -1e-5f ? alvo : *x + d * k;
}
static inline float some(float x) { return x < 1e-9f && x > -1e-9f ? 0.0f : x; }

static Biq corpo[3];                 /* caixa dos arcos */

/* Nascer custa caro (abrir lugar, calcular o comeco), e um acorde em quatro camadas nasceria todo no mesmo bloco. mt_nota so anota;
 * prepara() faz nascer PARTOS por bloco, a camada principal primeiro. */
typedef struct {
    uint32_t quando;                 /* gm.agora do toque */
    float vel;
    uint8_t origem, tecla, princ, falta;   /* princ: a camada que vai na frente; falta: bit por parte ainda por nascer */
    uint8_t adiada, dura;            /* solta antes de nascer: como, e quantos trechos ficou presa */
    uint8_t nota[MT_PARTES], canal[MT_PARTES];
} Espera;
static Espera fila[FILA];
static int nfila;

/* quem soa em cada canal, contado uma vez por bloco com notas novas e mantido a cada nascimento e roubo. classe: as doze notas, sem a
 * oitava; vale: quem sai primeiro (menor) quando falta processador, calculado so quando falta */
static struct {
    uint8_t presas[CANAIS], soa[CANAIS], classe[CANAIS][12];
    int16_t alta[CANAIS];
    int8_t harm[12];
    uint32_t mao;                    /* classes na mao agora, ja nascidas ou na fila */
    int namao;
    int vivas, carga[2], repartiu, pesado, princ, baixo;   /* princ: canal da camada principal; baixo: a voz do baixo dela, ou -1 */
    float vale[VOZES], piso;
    int8_t cabeca[CANAIS], prox[VOZES];                    /* as vozes de cada canal, encadeadas; -1 acaba */
    uint32_t sujo;                   /* canais cujo valor mudou desde a ultima conta */
} censo;

static int partes_ligadas(void)
{
    int i, n = 0;
    for (i = 0; i < MT_PARTES; i++)
        n += pt[i].timbre >= 0;
    return n;
}

/* ================================================================ parciais (piano e sino) */
static void par_faz(Parcial *p, int voz, int via, float w, float amp, float sig, float fase_seno, float fase_cos)
{
    float bw = w * gm.benda;
    p->voz = (int16_t)voz;
    p->via = (uint8_t)via;
    p->w = w;
    p->amp = m_abs(amp);
    p->sig = sig;
    p->g = m_exp(-sig * DT);
    p->grave = bw < 0.045f;
    if (p->grave) {                  /* s = A sen, k = A cos defasado de meia amostra */
        p->c = 2.0f * m_sen((uint32_t)(bw * (0.5f * 4294967296.0f / PI2)));
        p->y1 = amp * fase_seno;
        p->y2 = amp * fase_cos;
    } else {
        float s = m_sen((uint32_t)(bw * (4294967296.0f / PI2))), c2 = m_2cos(bw), c = 0.5f * c2;
        p->c = c2;
        p->y1 = amp * fase_seno;
        p->y2 = amp * (fase_seno * c - fase_cos * s);
    }
}

static int par_topo;                 /* parciais daqui em diante estao livres */
static int par_onde;                 /* volta a 0 a cada nota */

static int par_busca;                /* lista cheia: onde a procura parou, e abaixo de que amplitude ja se sabe que nao ha ninguem */
static float par_nada;               /* zerado a cada lote */

static Parcial *par_novo(float amp)
{
    int i, n;
    float lim = amp * 0.5f;
    for (; par_onde < gm.pteto; par_onde++)
        if (pc[par_onde].voz < 0) {
            if (par_onde >= par_topo)
                par_topo = par_onde + 1;
            return &pc[par_onde];
        }
    if (lim > 0.003f)
        lim = 0.003f;
    if (lim <= par_nada)
        return 0;
    for (n = 0; n < gm.pteto; n++) {                       /* cheio: toma o lugar de um bem mais fraco, que o ataque cobre */
        i = par_busca++;
        if (par_busca >= gm.pteto)
            par_busca = 0;
        if (i < gm.pteto && pc[i].amp < lim) {
            if (i >= par_topo)
                par_topo = i + 1;
            return &pc[i];
        }
    }
    par_nada = lim;
    return 0;
}

#ifndef __PI32V2__                   /* o piano sintetizado, para quando nao ha banco; no aparelho ha sempre, e aqui poupa RAM de codigo */
/* radiacao da tabua harmonica com toque medio: quase nada abaixo de 80 Hz, corpo em 100-250, planalto ate ~1,2 kHz,
 * presenca em 2-3,5 kHz (de proposito acima de um piano de cauda gravado) e queda; ondula de leve, como os modos fazem.
 * Pontos nossos; a ordem de grandeza foi conferida com medidas de um piano real (docs/TIMBRES.md) */
static float tabua(float hz)
{
    static const float ponto[9][2] = {                     /* log2(hz / 100), dB */
        {-0.7f, -22}, {0.25f, -1}, {1.1f, 0}, {2.1f, -8}, {3.0f, -12}, {3.7f, -13}, {5.0f, -20}, {5.6f, -34}, {6.4f, -56}};
    float l = m_log2(hz * 0.01f), d;
    int i = 0;
    while (i < 7 && l > ponto[i + 1][0])
        i++;
    d = ponto[i][1] + (ponto[i + 1][1] - ponto[i][1]) * (l - ponto[i][0]) / (ponto[i + 1][0] - ponto[i][0]);
    return m_db(d + 1.7f * m_sen((uint32_t)(int32_t)(l * 1.31f * 16777216.0f) * 256u) +
                1.3f * m_sen((uint32_t)(int32_t)(l * 2.93f * 16777216.0f + 5.6e6f) * 256u));
}

static void piano_toca(int v, int nota, float vel)
{
    /* cordas: f_k = k f0 sqrt(1 + B k^2) (Fletcher, 1964); B por tecla pela reta dupla de Rauhala e Valimaki (2006) */
    float n = (float)nota, t = n - 20.0f, estica = 0.0011f * (n - 64.0f) * m_abs(n - 64.0f);
    float f0 = 440.0f * m_razao(n - 69.0f + 0.01f * estica);
    float B = m_exp(0.0926f * t - 13.64f) + m_exp(-0.0847f * t - 5.82f), c0 = m_raiz(1.0f + B);
    float dur = m_exp2((n - 60.0f) * (n < 60.0f ? 1.0f / 70.0f : 1.0f / 34.0f));     /* agudos morrem antes */
    /* feltro: mais duro quanto mais forte; relativo ao toque medio, que ja esta na curva da tabua */
    float feltro = 1.0f / (500.0f + 3000.0f * vel * vel + 600.0f * vel) - 1.0f / 2070.0f;
    float forca = 0.085f * m_pot(vel, 0.80f) * m_exp2((n - 60.0f) * (n > 60.0f ? 1.0f / 14.0f : 1.0f / 32.0f));
    float limite = nota < 48 ? 7500.0f : 11000.0f;
    int k, max = partes_ligadas() >= 2 ? 24 : nota < 45 ? 38 : 34;
    for (k = 1; k <= max; k++) {
        float fk = (float)k * f0 * m_raiz(1.0f + B * (float)(k * k)) / c0, a, s, sig, w, bat;
        Parcial *p;
        uint32_t h;
        if (fk > limite)
            break;
        /* o martelo bate a 1/8,3 da corda: parciais perto do 8o somem, sem chegar a zero */
        s = m_sen((uint32_t)((float)k * (0.5f / 8.3f) * 16777216.0f) * 256u);
        a = (s < 0.0f ? -1.0f : 1.0f) * (0.2f + 0.8f * m_lim(2.2f * m_abs(s), 0.0f, 1.0f));
        a *= m_exp(-fk * feltro) * tabua(fk) * forca * 2.4f;
        if (m_abs(a) < 0.000025f)
            continue;
        sig = (1.05f + 0.00042f * fk + 3.5e-8f * fk * fk) * dur;
        w = PI2 * fk / FS;
        h = (uint32_t)(k * 2654435 + nota * 7919);
        h ^= h >> 7;
        /* cordas do coro: a que fala logo e a que fica, com batimento (G. Weinreich, 1977) */
        if (k <= (nota > 72 ? 4 : 7)) {
            /* cada parcial bate no seu tempo, senao o piano inteiro ondula junto */
            bat = PI2 * (0.10f + 0.0011f * f0) * (0.5f + 1.5f * (float)(h >> 8 & 255u) * (1.0f / 255.0f)) / FS * (h & 2 ? -1.0f : 1.0f);
            if ((p = par_novo(m_abs(a))) != 0)
                par_faz(p, v, (int)(h & 1), w - 0.3f * bat, a * 0.92f, sig * 1.55f, 0.0f, 1.0f);
            if ((p = par_novo(m_abs(a))) != 0)
                par_faz(p, v, (int)(~h & 1), w + 0.7f * bat, a * 0.20f, sig * 0.42f, 0.0f, 1.0f);
        } else if ((p = par_novo(m_abs(a))) != 0)
            par_faz(p, v, (int)(h & 1), w, a, sig * 1.25f, 0.0f, 1.0f);
    }
    /* o "toc" do martelo na madeira: modos fixos da caixa, muito amortecidos */
    for (k = 0; k < 6; k++) {
        static const float hz[6] = {92, 171, 296, 517, 1130, 2350}, am[6] = {1.0f, 0.9f, 0.75f, 0.5f, 0.42f, 0.30f},
                           q[6] = {38, 45, 60, 85, 150, 260};
        float a = am[k] * 0.035f * vel * vel * (k > 3 ? 0.4f + vel : 1.0f);
        Parcial *p = par_novo(a);
        if (p)
            par_faz(p, v, k & 1, PI2 * hz[k] * (1.0f + 0.03f * m_acasof()) / FS, a, q[k], 0.0f, 1.0f);
    }
    vz[v].natq = vz[v].ataque = (uint8_t)(nota < 50 ? 4 : nota < 72 ? 3 : 2);
}
#endif

static void sino_toca(int v, int nota, float vel)
{
    float f0 = 440.0f * m_razao((float)nota - 69.0f), dur = m_exp2((float)(nota - 60) * (1.0f / 30.0f));
    float brilho = 0.35f + 1.0f * vel, forca = (vz[v].magra ? 0.16f : 0.12f) * m_pot(vel, 1.1f);
    int k;
    for (k = 0; k < (int)(sizeof t_sino / sizeof t_sino[0]); k++) {
        float fk = f0 * t_sino[k][0], a = t_sino[k][1] * forca, b = 0.0f, w;
        Parcial *p;
        if (fk > 14000.0f)
            continue;
        if (k >= 3 && k < 8)
            a *= brilho;
        if (fk > 5000.0f)
            a *= 5000.0f / fk;
        w = PI2 * fk / FS;
        if (k < 4)
            b = PI2 * (0.25f + 0.2f * (float)k) * m_lim(f0 * (1.0f / 520.0f), 0.0f, 1.0f) / FS;
        if ((p = par_novo(a)) != 0)
            par_faz(p, v, k & 1, w - b, a, t_sino[k][2] * dur, 0.0f, 1.0f);
        if (k < (vz[v].magra ? 1 : 4) && (p = par_novo(a)) != 0)
            par_faz(p, v, ~k & 1, w + b, a * 0.35f, t_sino[k][2] * dur * 0.8f, 0.0f, 1.0f);
    }
    /* a baqueta */
    for (k = 0; k < 3; k++) {
        static const float hz[3] = {2900, 4700, 7300};
        float a = 0.030f * vel * vel;
        Parcial *p = par_novo(a);
        if (p)
            par_faz(p, v, k & 1, PI2 * hz[k] / FS, a, 190.0f + 60.0f * (float)k, 0.0f, 1.0f);
    }
}

/* solta: soma perda a todos os parciais da voz */
static void par_abafa(int v, float mais)
{
    int i;
    for (i = 0; i < par_topo; i++)
        if (pc[i].voz == v) {
            pc[i].sig += mais;
            pc[i].g = m_exp(-pc[i].sig * DT);
        }
}

static void par_quadro(Faixa *f)
{
    static float nv[VOZES], ta[2][QN];
    static Parcial nada;
    Parcial *esp[CANAIS][2];
    Parcial *p, *fim, *topo = pc - 1;
    int i, v, k, n = 0, ataque = 0, muda;
    float corte = gm.corte, amp;
    memset(nv, 0, sizeof nv);
    memset(esp, 0, sizeof esp);
    nada.y1 = nada.y2 = 0.0f;
    muda = gm.bend != gm.benda && f->k == 0;
    fim = pc + par_topo;
    for (p = pc; p < fim; p++) {
        const Voz *z;
        Parcial *q, **e;
        v = p->voz;
        if (v < 0)
            continue;
        amp = p->amp *= p->g;
        if (amp < corte) {
            if (amp < 0.00001f) {
                p->voz = -1;
                continue;
            }
            if (p->g > 0.86f)                              /* acima do orcamento: os mais fracos saem em ~20 ms */
                p->g = 0.86f;
        }
        topo = p;
        n++;
        if (amp > nv[v])
            nv[v] = amp;
        if (muda)
            p->c = p->grave ? 2.0f * m_sen((uint32_t)(p->w * gm.bend * (0.5f * 4294967296.0f / PI2))) : m_2cos(p->w * gm.bend);
        z = &vz[v];
        if (z->ataque) {
            ataque = 1;
            continue;
        }
        k = z->canal;
        if (p->grave) {
            cn[k].som = 1;
            n_parg(p->via ? cn[k].r : cn[k].l, p);
            continue;
        }
        e = &esp[k][p->via];
        q = *e;
        if (q) {
            n_par2(p->via ? cn[k].r : cn[k].l, q, p);
            *e = 0;
        } else {
            cn[k].som = 1;
            *e = p;
        }
    }
    for (i = 0; i < CANAIS; i++)
        for (v = 0; v < 2; v++)
            if (esp[i][v])
                n_par2(v ? cn[i].r : cn[i].l, esp[i][v], &nada);
    for (v = 0; v < VOZES; v++) {
        int t = cn[vz[v].canal].timbre;
        if (gravado(t) >= 0 || (t != T_PIANO && t != T_SINO) || vz[v].estado == V_LIVRE)
            continue;
        vz[v].nivel = nv[v];
        if (nv[v] == 0.0f)
            vz[v].estado = V_LIVRE;
        else if (ataque && vz[v].ataque) {                 /* rampa do contato do martelo */
            Canal *c = &cn[vz[v].canal];
            float g0 = 1.0f - (float)vz[v].ataque / (float)vz[v].natq, g1 = g0 + 1.0f / (float)vz[v].natq;
            memset(ta, 0, sizeof ta);
            for (i = 0; &pc[i] <= topo; i++)
                if (pc[i].voz == v) {
                    if (pc[i].grave)
                        n_parg(ta[pc[i].via], &pc[i]);
                    else
                        n_par2(ta[pc[i].via], &pc[i], &nada);
                }
            g0 = g0 * g0 * (3.0f - 2.0f * g0);
            g1 = g1 * g1 * (3.0f - 2.0f * g1);
            n_soma(c->l, ta[0], g0, (g1 - g0) * (1.0f / (float)QN));
            n_soma(c->r, ta[1], g0, (g1 - g0) * (1.0f / (float)QN));
            c->som = 1;
            vz[v].ataque--;
        }
    }
    par_topo = (int)(topo - pc) + 1;
    /* o corte sobe enquanto houver parciais demais e volta sozinho */
    if (n > gm.pmax)
        gm.corte = gm.corte * 1.06f + 1e-7f;
    else
        gm.corte *= 0.97f;
    gm.corte = m_lim(gm.corte, 0.00001f, 0.003f);
    f->custo += n * CUSTO_PARCIAL;
}

/* ================================================================ vozes de serra */
static const Serra *serra_de(int t) { return t == T_METAIS ? &t_serra[0] : t == T_ARCOS ? &t_serra[1] : t == T_PAD ? &t_serra[2] : &t_serra[3]; }
static inline int e_serra(int t) { return t == T_METAIS || t == T_ARCOS || t == T_PAD || t == T_SOLO; }

static inline float passo(float s) { return s < 0.001f ? 1.0f : 1.0f - m_exp(-DT / s); }

/* passos de envelope que nao dependem da nota: uma vez, ao ligar */
static struct { float sol, fsol, dec, fdec, oit; } s_passo[sizeof t_serra / sizeof t_serra[0]];
static void serra_inicia(void)
{
    unsigned i;
    for (i = 0; i < sizeof t_serra / sizeof t_serra[0]; i++) {
        s_passo[i].sol = passo(t_serra[i].sol * 0.45f);
        s_passo[i].fsol = passo(t_serra[i].sol * 1.3f);
        s_passo[i].dec = passo(t_serra[i].dec * 0.5f);
        s_passo[i].fdec = passo(t_serra[i].fdec * 0.5f);
        s_passo[i].oit = passo(2.6f);
    }
}

static void serra_toca(Voz *v, const Serra *t, float ata)
{
    int i;
    memset(&v->u.s, 0, sizeof v->u.s);
    for (i = 0; i < 6; i++)
        v->u.s.f[i] = m_acaso();
    v->sem = m_acaso();
    for (i = 0; i < 4; i++)
        v->u.s.der[i] = v->u.s.deralvo[i] = m_acasof();
    v->u.s.vib = m_acaso();
    v->u.s.alt = v->u.s.altalvo = (float)v->nota;
    v->u.s.desl = t->queda * (0.6f + 0.4f * m_acasof());
    v->u.s.cata = passo(t->ata * (1.35f - 0.75f * v->vel) * 0.62f * ata);
    v->u.s.cfata = passo(t->fata * (1.3f - 0.6f * v->vel) * 0.6f * ata);
    v->u.s.peso = (1.0f - t->vamp + t->vamp * m_pot(v->vel, 1.2f)) * 0.10f;
    v->u.s.sopro = t->ruata - t->rusus;
}

/* o que muda devagar: afinacao e filtro. Roda a cada 4 trechos (2,9 ms), cada voz na sua vez */
#define LENTO 4
static inline uint32_t v_acaso(Voz *v) { return v->sem = v->sem * 1664525u + 1013904223u; }
static inline float v_acasof(Voz *v) { return (float)(int32_t)v_acaso(v) * (1.0f / 2147483648.0f); }

static void serra_afina(const Faixa *f, Voz *v, const Canal *c, const Serra *q)
{
    float vib, x, hz, base;
    int i, n = v->magra ? 2 : 4, arco = c->timbre == T_ARCOS;
    if (q->mono)
        v->u.s.alt += (v->u.s.altalvo - v->u.s.alt) * 0.081f;        /* portamento: ~35 ms de constante */
    v->u.s.desl = some(v->u.s.desl * 0.930f);
    vib = m_lim((v->u.s.t - q->vibatraso) * 1.8f, 0.0f, 1.0f) * q->vib + f->moda * 32.0f;
    v->u.s.vib += (uint32_t)(q->vibhz * (1.0f + 0.05f * v->u.s.der[0]) * ((float)LENTO * DT * 4294967296.0f));
    base = 440.0f * m_razao(v->u.s.alt - 69.0f) * gm.bend * (4294967296.0f / FS);
    if (base > 9000.0f * (4294967296.0f / FS))
        base = 9000.0f * (4294967296.0f / FS);
    x = m_sen(v->u.s.vib);
    for (i = 0; i < n; i++) {
        /* passeio lento, sem periodo: novo alvo ao acaso a cada ~0,4 s em media */
        if ((v_acaso(v) >> 25) == 0u)
            v->u.s.deralvo[i] = v_acasof(v);
        v->u.s.der[i] += (v->u.s.deralvo[i] - v->u.s.der[i]) * 0.018f;
        if (arco && i)                                     /* cada arco com o seu vibrato */
            x = m_sen(v->u.s.vib + (uint32_t)i * 0x1B000000u);
        hz = q->des[v->magra ? 2 * i : i] + q->deriva * v->u.s.der[i] + v->u.s.desl + vib * x;
        hz *= 0.00057762265f;                              /* cents -> logaritmo natural */
        v->u.s.inc[i] = (uint32_t)(base * (1.0f + hz * (1.0f + 0.5f * hz)));
    }
    if (!v->magra) {
        v->u.s.inc[4] = 2u * v->u.s.inc[1] + (v->u.s.inc[1] >> 9);
        v->u.s.inc[5] = 2u * v->u.s.inc[3] - (v->u.s.inc[3] >> 9);
    }
    if ((v_acaso(v) >> 25) == 0u)
        v->u.s.passeioalvo = v_acasof(v);
    v->u.s.passeio += (v->u.s.passeioalvo - v->u.s.passeio) * (c->timbre == T_PAD ? 0.0072f : 0.016f);
}

static void serra_filtra(const Faixa *f, Voz *v, const Canal *c, const Serra *q)
{
    float corte, hz, g, z;
    int l;
    corte = m_log2(q->hz) + q->trilho * (v->u.s.alt - 60.0f) * (1.0f / 12.0f) + q->env * v->u.s.fenv +
            q->vfil * (v->vel - 0.65f) * 1.6f + q->balanco * v->u.s.passeio + (c->brilhoa - 0.5f) * 3.4f;
    if (!q->mono)
        corte += f->moda * 0.5f;
    for (l = 0; l < (v->magra ? 1 : 2); l++) {
        hz = m_exp2(corte + (v->magra ? 0.0f : l ? 0.10f : -0.10f) * (1.0f + v->u.s.der[l]));
        g = m_tan(3.14159265f * m_lim(hz, 60.0f, 13000.0f) / FS);
        z = 1.0f / (1.0f + g * (g + q->k));
        v->u.s.filtro[l][0] = z;
        v->u.s.filtro[l][1] = g * z;
        v->u.s.filtro[l][2] = g;
    }
}

static void serra_quadro(Faixa *f, int iv)
{
    float *t[2], *o = f->c;
    Voz *v = &vz[iv];
    Canal *c = &cn[v->canal];
    const Serra *q = serra_de(c->timbre);
    int iq = (int)(q - t_serra), l, arco = c->timbre == T_ARCOS, lento = ((f->agora + (uint32_t)iv) & (LENTO - 1)) == 0u;
    float alvo, amp, x, k[7];
    t[0] = f->a;
    t[1] = f->b;

    if (v->estado == V_CORTADA)
        v->u.s.env *= gm.fim;
    else if (v->estado == V_SOLTA) {
        x = v->sol == 1.0f ? 1.0f : 1.0f / v->sol;
        v->u.s.env -= v->u.s.env * m_lim(s_passo[iq].sol * x, 0.0f, 0.5f);
        v->u.s.fenv -= v->u.s.fenv * m_lim(s_passo[iq].fsol * x, 0.0f, 0.5f);
    } else {
        if (!v->u.s.fase) {
            v->u.s.env += (1.25f - v->u.s.env) * v->u.s.cata;
            if (v->u.s.env >= 1.0f) {
                v->u.s.env = 1.0f;
                v->u.s.fase = 1;
            }
        } else
            v->u.s.env += (q->sus - v->u.s.env) * s_passo[iq].dec;
        if (!v->u.s.ffase) {
            v->u.s.fenv += (1.2f - v->u.s.fenv) * v->u.s.cfata;
            if (v->u.s.fenv >= 1.0f)
                v->u.s.ffase = 1;
        } else
            v->u.s.fenv += (q->fsus - v->u.s.fenv) * s_passo[iq].fdec;
    }
    if ((v->estado == V_SOLTA || v->estado == V_CORTADA) && v->u.s.env < 0.003f) {
        v->u.s.env = 0.0f;                                 /* este trecho ainda desce ate zero */
        v->estado = V_LIVRE;
    }
    if (lento || v->u.s.t == 0.0f)
        serra_afina(f, v, c, q);
    if (lento || !v->u.s.ffase)
        serra_filtra(f, v, c, q);
    v->u.s.t += DT;
    v->u.s.sopro = some(v->u.s.sopro * 0.984f);                                /* o ataque do arco some em ~45 ms */

    amp = v->u.s.env * v->u.s.peso * (1.0f - (v->u.s.alt - 60.0f) * 0.0085f);
    if (arco)                                              /* o arco nunca pesa igual */
        amp *= 1.0f + 0.13f * v->u.s.passeio;
    v->nivel = amp;
    if (v->magra) {                                        /* duas serras e um filtro; a largura vem do conjunto */
        c->sopro += (q->rusus + v->u.s.sopro) * amp;
        n_serra2(t[0], v->u.s.f, v->u.s.inc, 0.53f);
        k[0] = v->u.s.filtro[0][0];
        k[1] = v->u.s.filtro[0][1];
        k[2] = v->u.s.filtro[0][2];
        x = (iv & 1 ? 0.22f : -0.22f) + 0.0045f * (float)(v->nota - 64);       /* vizinhas em lados opostos */
        for (l = 0; l < 2; l++) {
            alvo = amp * (1.0f + (l ? x : -x));
            k[3 + 2 * l] = v->g[l];
            k[4 + 2 * l] = (alvo - v->g[l]) * (1.0f / (float)QN);
            v->g[l] = alvo;
        }
        if (q->polos4)
            n_svf(t[0], v->u.s.s[0] + 2, k[0], k[1], k[2]);
        n_svfdois(c->l, c->r, t[0], v->u.s.s[0], k);
        c->som = 1;
        f->custo += CUSTO_MAGRA;
        return;
    }
    for (l = 0; l < 2; l++)
        n_serra2(t[l], &v->u.s.f[2 * l], &v->u.s.inc[2 * l], 0.5f);
    if (q->oit > 0.0f && v->u.s.inc[0] < 0x0C000000u) {    /* o par uma oitava acima entra devagar */
        v->u.s.oit += (1.0f - v->u.s.oit) * s_passo[iq].oit;
        x = q->oit * v->u.s.oit;
        n_serra2(o, &v->u.s.f[4], &v->u.s.inc[4], 0.5f);
        n_soma(t[iv & 1], o, x * (1.4f + 0.9f * v->u.s.der[1]), 0.0f);      /* vozes vizinhas, lados opostos */
    }
    x = q->rusus + v->u.s.sopro;
    if (arco)
        x *= 1.0f + 0.6f * v->u.s.passeio;
    c->sopro += x * amp;                                   /* o ruido entra uma vez so, no canal */
    for (l = 0; l < 2; l++) {
        if (q->polos4)
            n_svf(t[l], v->u.s.s[l] + 2, v->u.s.filtro[l][0], v->u.s.filtro[l][1], v->u.s.filtro[l][2]);
        /* a tecla da a posicao no palco, de leve */
        alvo = amp * (1.0f + (l ? 0.0045f : -0.0045f) * (float)(v->nota - 64));
        k[0] = v->u.s.filtro[l][0];
        k[1] = v->u.s.filtro[l][1];
        k[2] = v->u.s.filtro[l][2];
        k[3] = v->g[l];
        k[4] = (alvo - v->g[l]) * (1.0f / (float)QN);
        n_svfsoma(l ? c->r : c->l, t[l], v->u.s.s[l], k);
        v->g[l] = alvo;
    }
    c->som = 1;
    f->custo += q->polos4 ? CUSTO_SERRA4 : q->oit > 0.0f ? CUSTO_PAD : CUSTO_SERRA;
}

/* ================================================================ gravados: piano e metais */
/* o toque do piano: ganho em dB, corte da prateleira (Hz), agudos acima dela e segundo polo, por velocity. Ajustado para que
 * a gravacao forte (camada 13 de 16) filtrada caia perto das bandas das camadas 3, 6, 9 e 16 da mesma fonte; no toque medio, 2 a
 * 3 dB mais clara, para aparecer no meio da banda */
static const float g_toque[2][6][5] = {
    {{0.03f, -17.0f, 420.0f, 0.02f, 1500.0f}, {0.19f, -10.0f, 520.0f, 0.04f, 2600.0f}, {0.38f, -6.0f, 950.0f, 0.18f, 8000.0f},
     {0.57f, -3.3f, 1700.0f, 0.45f, 13000.0f}, {0.82f, 0.0f, 3000.0f, 1.0f, 15000.0f}, {1.0f, 2.8f, 3000.0f, 2.2f, 16000.0f}},
    {{0.03f, -13.0f, 700.0f, 0.05f, 1800.0f}, {0.25f, -8.5f, 1000.0f, 0.12f, 3200.0f}, {0.45f, -5.0f, 1400.0f, 0.30f, 6500.0f},
     {0.65f, -2.2f, 2000.0f, 0.65f, 11000.0f}, {0.85f, 0.0f, 3000.0f, 1.0f, 15000.0f}, {1.0f, 1.3f, 3000.0f, 1.25f, 16000.0f}}};
static float polo(float hz) { return 1.0f - m_exp(-PI2 * hz / FS); }

#ifdef MT_ARCOS_GRAVADOS
#define GRAV_SOLTA 8.0f
#else
#define GRAV_SOLTA 26.0f             /* 1/s: os metais param com a tecla */
#endif
#define ZONAS 40
MT_GRANDE static Zona zonas[ZONAS];                        /* copia do indice do banco: nascer nao espera a flash por ele */
static uint32_t zona_de[2];          /* por instrumento: primeira e quantas */

static void zonas_copia(void)
{
    const uint32_t *cab = (const uint32_t *)(const void *)bc;
    const Zona *z = (const Zona *)(const void *)(bc + 8 + 8 * cab[1]);
    int i;
    zona_de[0] = cab[2];
    zona_de[1] = cab[4];
    for (i = 0; i < ZONAS && (const uint8_t *)(z + i + 1) <= bc + z[0].dado; i++)
        zonas[i] = z[i];
}

static void grav_toca(Voz *v, int inst)
{
    uint32_t par = zona_de[inst];
    const Zona *z = zonas + (par & 0xFFFFu);
    const float (*q)[5] = g_toque[inst];
    int i, n = (int)(par >> 16);
    float t;
    while (--n > 0 && v->nota > z->ate)
        z++;
    memset(&v->u.a, 0, sizeof v->u.a);
    v->u.a.l.z = z;
    v->u.a.l.d = bc + z->dado;
    v->u.a.l.p = z->passo0;
    for (i = 0; i < 4 && v->vel > q[i + 1][0]; i++)
        ;
    t = m_lim((v->vel - q[i][0]) / (q[i + 1][0] - q[i][0]), 0.0f, 1.0f);
#define ENTRE(k) (q[i][k] + (q[i + 1][k] - q[i][k]) * t)
    v->u.a.env = m_db(ENTRE(1)) * z->ganho;
    /* agudos do teclado: o corte acompanha a nota, como o martelo menor */
    v->u.a.a = polo(m_lim(ENTRE(2) * m_exp2((float)(v->nota - 63) * (1.0f / 30.0f)), 100.0f, 9000.0f));
    v->u.a.g = ENTRE(3);
    v->u.a.b = polo(ENTRE(4));
#undef ENTRE
    v->u.a.dg = m_exp(-z->queda * DT);
    /* abafador: mais lento no grave; acima da nota 89 o piano nao tem */
    v->u.a.sol = m_exp(-(inst ? GRAV_SOLTA : v->nota > 89 ? 3.0f : 9.0f + 0.22f * (float)(v->nota - 36)) * DT / v->sol);
    v->g[0] = v->g[1] = 0.0f;
}

static void grav_quadro(Faixa *f, int iv)
{
    float *d = f->d, *t = f->a;
    Voz *v = &vz[iv];
    Canal *c = &cn[v->canal];
    const Zona *z = v->u.a.l.z;
    Corpo k;
    uint32_t inc, fim;
    float x, e, m = (float)v->nota - z->nota;
    int i, n, inst = c->grav;
    if (inst == 1 && f->moda > 0.0f)
        m += 0.35f * f->moda * m_sen(f->agora * (uint32_t)(5.4f * DT * 4294967296.0f) + (uint32_t)iv * 0x20000000u);
    x = z->taxa * (1.0f / FS) * m_razao(m) * gm.bend;
    inc = (uint32_t)(m_lim(x, 0.01f, 3.9f) * 65536.0f);
    /* d: os quatro pontos guardados e os novos deste trecho */
    fim = v->u.a.pos + inc * (uint32_t)QN;
    n = (int)(fim >> 16);
    for (i = 0; i < 4; i++)
        d[i] = v->u.a.d[i];
    n_decod(d + 4, &v->u.a.l, n);
    n_interp(t, d, v->u.a.pos, inc);
    v->u.a.pos = fim & 0xFFFFu;
    for (i = 0; i < 4; i++)
        v->u.a.d[i] = d[n + i];

    e = v->u.a.env;
    if (v->u.a.l.i > z->laco) {                            /* no laco: a queda medida na gravacao, e os agudos somem antes */
        v->u.a.laco = 1;
    }
    if (v->u.a.laco) {
        e *= v->u.a.dg;
        if (inst == 0 && v->u.a.b > 0.12f)
            v->u.a.b *= 0.9994f;
    }
    if (v->estado == V_SOLTA)
        e *= v->u.a.sol;
    else if (v->estado == V_CORTADA)
        e *= gm.fim;
    if (e < 0.00002f) {
        v->estado = V_LIVRE;
        e = 0.0f;
    }
    v->u.a.env = e;
    v->nivel = e;
    k.a = v->u.a.a;
    k.g = v->u.a.g;
    k.b = v->u.a.b;
    x = (float)(v->nota - 62) * 0.006f;                    /* a tecla da a posicao no palco, de leve */
    k.l = v->g[0];
    k.r = v->g[1];
    if (v->rampa < 1.0f) {
        v->rampa = m_lim(v->rampa + v->sobe, 0.0f, 1.0f);
        e *= v->rampa;
    }
    v->g[0] = e * (1.0f - x);
    v->g[1] = e * (1.0f + x);
    k.dl = (v->g[0] - k.l) * (1.0f / (float)QN);
    k.dr = (v->g[1] - k.r) * (1.0f / (float)QN);
    n_corpo(c->l, c->r, t, v->u.a.s, &k);
    c->som = 1;
    f->custo += CUSTO_GRAVADA;
}

/* ================================================================ eletrico FM */
static float barra_ganho[9];         /* 0: barra fechada */
static uint32_t roda_inc[RODAS], roda_fase[RODAS];
static float roda_c[RODAS], roda_w[RODAS], roda_bend, nota_hz[128];
static inline float roda_hz(int nota) { return nota_hz[nota & 127]; }

static void fm_toca(Voz *v)
{
    float n = (float)v->nota, dur = m_exp2((n - 60.0f) * (1.0f / 24.0f)), vv = v->vel * v->vel;
    memset(&v->u.e, 0, sizeof v->u.e);
    v->u.e.x[0] = (0.75f + 1.9f * vv) * m_exp2((60.0f - n) * (1.0f / 40.0f));
    v->u.e.x[1] = (0.16f + 1.10f * vv) * m_exp2((60.0f - n) * (1.0f / 24.0f));
    v->u.e.a[0] = 0.115f * (0.12f + 0.88f * m_pot(v->vel, 1.3f)) * m_exp2((60.0f - n) * (1.0f / 60.0f));
    v->u.e.a[1] = 0.62f * v->u.e.a[0];
    v->u.e.qa[0] = m_exp(-0.52f * dur * DT);
    v->u.e.qa[1] = m_exp(-1.7f * dur * DT);
    v->u.e.qx[0] = m_exp(-0.75f * dur * DT);
    v->u.e.qx[1] = m_exp(-5.0f * dur * DT);
    v->u.e.corpo.h = 0.45f;
    if (v->magra)
        v->u.e.a[0] *= 1.09f;                              /* a energia da portadora que falta */
    v->ataque = 1;
}

/* voz magra: corpo (sem a portadora vizinha; o chorus do canal continua) e lamina num laco so */
static void fm_magra(Faixa *q, Voz *v, Canal *c)
{
    float f = roda_hz(v->nota) * gm.bend * (4294967296.0f / FS), esc = (4294967296.0f / 256.0f / PI2) * (0.35f + 1.3f * c->brilhoa);
    float solta = v->estado == V_SOLTA ? (v->sol == 1.0f ? 0.985f : m_lim(1.0f - 0.015f / v->sol, 0.5f, 1.0f)) : v->estado == V_CORTADA ? gm.fim : 1.0f, a, x;
    int i, duas;
    if (v->u.e.a[1] < 0.0006f)
        v->u.e.a[1] = 0.0f;
    duas = v->u.e.a[1] > 0.0f;
    v->nivel = 0.0f;
    for (i = 0; i <= duas; i++) {
        Fm *p = i ? &v->u.e.lamina : &v->u.e.corpo;
        a = v->u.e.a[i] * v->u.e.qa[i] * solta;
        x = v->u.e.x[i] * v->u.e.qx[i];
        p->ic = p->im = (uint32_t)f;
        if (i == 0) {
            if (x < 0.30f)                                 /* nunca vira senoide pura */
                x = v->u.e.x[0] < 0.30f ? v->u.e.x[0] : 0.30f;
        } else {
            if (x < 0.09f)                                 /* sem brilho a lamina so repete a fundamental: sai em ~50 ms */
                a *= 0.93f;
            if (f * 14.0f < 4294967296.0f * 0.42f)
                p->im = (uint32_t)(f * 14.0f);
            else
                esc = 0.0f;                                /* a lamina passaria do limite */
        }
        p->g = v->ataque ? 0.0f : v->u.e.a[i] * v->rampa;
        p->dg = (a * m_lim(v->rampa + v->sobe, 0.0f, 1.0f) - p->g) * (1.0f / (float)QN);
        p->x = v->u.e.x[i] * esc;
        p->dx = (x - v->u.e.x[i]) * esc * (1.0f / (float)QN);
        v->u.e.a[i] = a;
        v->u.e.x[i] = x;
        v->nivel += a;
    }
    if (duas)
        n_fmjunta(c->l, c->r, &v->u.e.corpo, &v->u.e.lamina);
    else
        n_fm(c->l, c->r, &v->u.e.corpo);
    v->ataque = 0;
    v->rampa = m_lim(v->rampa + v->sobe, 0.0f, 1.0f);
    c->som = 1;
    q->custo += CUSTO_FMAGRA;
    if (v->nivel < 0.00006f)
        v->estado = V_LIVRE;
}

/* dois blocos: o corpo (1:1, com portadora vizinha na diferenca) e a lamina (1:14), que morre antes e para de custar */
static void fm_quadro(Faixa *q, int iv)
{
    Voz *v = &vz[iv];
    Canal *c = &cn[v->canal];
    float f, x, a, solta, esc = (4294967296.0f / 256.0f / PI2) * (0.35f + 1.3f * c->brilhoa);
    int i;
    if (v->magra) {
        fm_magra(q, v, c);
        return;
    }
    f = roda_hz(v->nota) * gm.bend * (4294967296.0f / FS);
    solta = v->estado == V_SOLTA ? (v->sol == 1.0f ? 0.985f : m_lim(1.0f - 0.015f / v->sol, 0.5f, 1.0f)) : v->estado == V_CORTADA ? gm.fim : 1.0f;
    v->nivel = 0.0f;
    for (i = 0; i < 2; i++) {
        Fm *p = i ? &v->u.e.lamina : &v->u.e.corpo;
        if (v->u.e.a[i] < 0.00004f) {
            v->u.e.a[i] = 0.0f;
            continue;
        }
        a = v->u.e.a[i] * v->u.e.qa[i] * solta;
        x = v->u.e.x[i] * v->u.e.qx[i];
        if (i == 0 && x < 0.30f)                           /* nunca vira senoide pura */
            x = v->u.e.x[i] < 0.30f ? v->u.e.x[i] : 0.30f;
        p->ic = p->im = (uint32_t)f;
        if (i == 1) {
            if (f * 14.0f < 4294967296.0f * 0.42f)
                p->im = (uint32_t)(f * 14.0f);
            else
                esc = 0.0f;                                /* a lamina passaria do limite */
        }
        p->il = (uint32_t)(f * 1.0023f);                   /* 4 cents */
        p->g = v->ataque ? 0.0f : v->u.e.a[i] * v->rampa;
        p->dg = (a * m_lim(v->rampa + v->sobe, 0.0f, 1.0f) - p->g) * (1.0f / (float)QN);
        p->x = v->u.e.x[i] * esc;
        p->dx = (x - v->u.e.x[i]) * esc * (1.0f / (float)QN);
        if (i)
            n_fm(c->l, c->r, p);
        else
            n_fm2(c->l, c->r, p);
        v->u.e.a[i] = a;
        v->u.e.x[i] = x;
        v->nivel += a;
        q->custo += i ? CUSTO_FM : CUSTO_FM2;
    }
    v->ataque = 0;
    v->rampa = m_lim(v->rampa + v->sobe, 0.0f, 1.0f);
    c->som = 1;
    if (v->nivel < 0.00006f)
        v->estado = V_LIVRE;
}

/* ================================================================ orgao */
static int roda_de(int nota)
{
    while (nota < 24) nota += 12;
    while (nota > 114) nota -= 12;                         /* dobra dos agudos, como no gerador real */
    return nota - 24;
}

static void orgao_toca(Voz *v, Canal *c, int sozinha)
{
    int i;
    memset(&v->u.o, 0, sizeof v->u.o);
    for (i = 0; i < 9; i++)                                /* os nove contatos nao fecham juntos: e o clique */
        v->u.o.fecha[i] = (uint8_t)(1u + (m_acaso() >> 24) * (uint32_t)(7.0f - 5.0f * v->vel) / 256u);
    for (i = 0; i < 10; i++)
        v->u.o.r[i] = (uint8_t)roda_de(v->nota + (i < 9 ? t_barra_st[i] : 19));
    v->u.o.mexe = 12;
    if (sozinha) {
        c->perc = 1.0f;
        v->u.o.perc = 1;
    } else
        v->u.o.perc = c->perc > 0.5f;                      /* acorde junto: todas as notas percutem */
}

static void orgao_solta(Voz *v)
{
    int i;
    v->u.o.mexe = 12;
    for (i = 0; i < 9; i++)
        v->u.o.fecha[i] = (uint8_t)(1u + (m_acaso() >> 30));
}

static void orgao_contatos(Voz *v, Canal *c)
{
    int i;
    if (!v->u.o.mexe)
        return;
    v->u.o.mexe--;
    for (i = 0; i < 9; i++)
        if (v->u.o.fecha[i] && --v->u.o.fecha[i] == 0) {
            if (v->estado == V_PRESA || v->estado == V_PEDAL)
                v->u.o.ligada |= (uint16_t)(1u << i);
            else
                v->u.o.ligada &= (uint16_t)~(1u << i);
            c->mudou = 1;
        }
    v->nivel = 0.05f;
    if ((v->estado == V_SOLTA || v->estado == V_CORTADA) && !v->u.o.ligada) {
        for (i = 0; i < 9; i++)
            if (v->u.o.fecha[i])
                return;
        v->estado = V_LIVRE;
        c->mudou = 1;
    }
}

/* a linha tem o comeco repetido depois do fim: ver n_tap */
static void anel_repete(Canal *c)
{
    if (c->w < QN + 8)
        memcpy(&c->at[ATRASO + c->w], &c->at[c->w], (unsigned)(c->w ? 8 : QN) * sizeof(float));
}

NUCLEO void n_rotor(const float *restrict x, float *restrict ag, float *restrict gr, float *restrict lp, float ganho)
{
    float y = lp[0], z = lp[1], s;
    int i;
    CONTA(C_LESLIE);
    for (i = QN; i > 0; i--) {
        s = *x++ * ganho;                                  /* valvula: joelho suave, um pouco torto */
        s = m_lim(s, -1.4f, 1.4f);
        s *= 1.0f + s * (0.05f - 0.17f * s);
        y += 0.108f * (s - y);                             /* divisor em ~800 Hz */
        z += 0.108f * (y - z);
        *ag++ = s - z;
        *gr++ = z;
    }
    lp[0] = y;
    lp[1] = z;
}

#define BARRAS 0x1BFu                /* a barra 6 esta fechada (t_barra) */
static void orgao_quadro(Faixa *q, Canal *c, int ic)
{
    float *x = q->a, *ag = q->b, *gr = q->c;
    int i, j, k, viva = 0;
    uint32_t perc[3] = {0, 0, 0}, l;
    float p1, g, d, a;
    if (c->mudou) {                                        /* as barras: so quando um contato muda */
        c->mudou = 0;
        memset(c->barras, 0, sizeof c->barras);
        c->nperc = 0;
        for (i = 0; i < q->nv; i++) {
            const Voz *v = &vz[q->lista[i]];
            if (v->canal != ic || v->estado == V_LIVRE || !v->u.o.ligada)
                continue;
            for (l = v->u.o.ligada & BARRAS, j = 0; l; l >>= 1, j++)
                if (l & 1u)
                    c->barras[v->u.o.r[j]] += barra_ganho[j];
            if (v->u.o.perc)
                perc[v->u.o.r[9] >> 5] |= 1u << (v->u.o.r[9] & 31);
        }
        for (i = 0; i < q->nv && c->perc > 0.0f && (perc[0] | perc[1] | perc[2]); i++) {
            const Voz *v = &vz[q->lista[i]];
            if (v->canal != ic || v->estado == V_LIVRE || !v->u.o.ligada)
                continue;
            for (l = (v->u.o.ligada & BARRAS) | (v->u.o.perc ? 512u : 0u), j = 0; l; l >>= 1, j++) {
                k = v->u.o.r[j];
                if ((l & 1u) && (perc[k >> 5] >> (k & 31) & 1u) && c->nperc < 128) {
                    c->rperc[c->nperc][0] = (uint8_t)k;
                    c->rperc[c->nperc++][1] = (uint8_t)j;
                }
            }
        }
        memcpy(c->alvo, c->barras, sizeof c->alvo);
    }
    if (c->perc > 0.0f) {
        c->perc = c->perc > 0.004f ? c->perc * (1.0f - DT * 5.2f) : 0.0f;
        for (i = 0; i < c->nperc; i++)
            c->alvo[c->rperc[i][0]] = 0.0f;
        for (i = 0; i < c->nperc; i++)
            c->alvo[c->rperc[i][0]] += c->rperc[i][1] < 9 ? barra_ganho[c->rperc[i][1]] : 0.055f * c->perc;
    }
    memset(x, 0, sizeof q->a);
    for (i = 0; i < RODAS; i++) {
        g = c->roda[i];
        a = c->alvo[i];
        if (g == 0.0f && a == 0.0f)
            continue;
        p1 = g + (a - g) * 0.62f;
        if (a == 0.0f && p1 < 0.00002f)
            p1 = 0.0f;
        n_roda(x, roda_fase[i] + roda_inc[i] * (uint32_t)(QN * q->k), roda_inc[i], roda_c[i], g, (p1 - g) * (1.0f / (float)QN));
        c->roda[i] = p1;
        viva++;
    }
    q->custo += viva * CUSTO_RODA + CUSTO_LESLIE;
    /* caixa rotativa: corneta com Doppler e sombra, tambor so com sombra; dois microfones a 120 graus */
    if (q->moda > 0.55f) c->rapido = 1;
    if (q->moda < 0.45f) c->rapido = 0;
    c->vrot[0] += ((c->rapido ? 6.7f : 0.78f) - c->vrot[0]) * (c->rapido ? 0.0011f : 0.0008f);
    c->vrot[1] += ((c->rapido ? 5.9f : 0.66f) - c->vrot[1]) * 0.00026f;
    for (k = 0; k < 2; k++)
        c->rot[k] += (uint32_t)(c->vrot[k] * DT * 4294967296.0f);
    n_rotor(x, ag, gr, c->pol[0], 2.1f);
    memcpy(&c->at[c->w], ag, sizeof q->b);
    anel_repete(c);
    for (k = 0; k < 2; k++) {
        uint32_t f = c->rot[0] + (k ? 0x55555555u : 0u);
        float am = 0.62f + 0.38f * m_cos(f);
        d = 16.0f - 8.5f * m_cos(f);
        memset(ag, 0, sizeof q->b);
        n_tap(ag, c->at, ((uint32_t)(c->w + ATRASO) << 16) - (uint32_t)(c->d[k] * 65536.0f),
              (uint32_t)(65536 - (int32_t)((d - c->d[k]) * (65536.0f / (float)QN))), 1.0f);
        c->d[k] = d;
        n_soma(k ? c->r : c->l, ag, c->amp[k], (am - c->amp[k]) * (1.0f / (float)QN));
        c->amp[k] = am;
        am = 0.80f + 0.20f * m_cos(c->rot[1] + (k ? 0x55555555u : 0u));
        n_soma(k ? c->r : c->l, gr, c->amp[2 + k], (am - c->amp[2 + k]) * (1.0f / (float)QN));
        c->amp[2 + k] = am;
    }
    c->w = (c->w + QN) & (ATRASO - 1);
    c->som = 1;
}

/* ================================================================ canais: caixa, chorus, mistura */
/* chorus/conjunto: leituras moduladas de uma linha mono; o som direto guarda o estereo das vozes */
static void conjunto(Faixa *q, Canal *c, int n, float hz, float hz2, float ms, float fundo, float g, float seco)
{
    int i, k, quatro = n == 4;
    float d, *dif = q->a;
    if (n == 1)
        memset(dif, 0, sizeof q->a);
    n_meio(&c->at[c->w], c->l, c->r, seco);
    anel_repete(c);
    c->lfo[0] += (uint32_t)(hz * DT * 4294967296.0f);
    c->lfo[1] += (uint32_t)(hz2 * DT * 4294967296.0f);
    if (n == 4) {                                          /* com tres ou quatro camadas, duas leituras em vez de quatro */
        chega(&c->estreito, partes_ligadas() > 2 ? 1.0f : 0.0f, 0.02f);
        if (c->estreito == 1.0f)
            n = 2;
        g *= 1.0f + 0.41f * c->estreito;
    }
    for (k = 0; k < n; k++) {
        uint32_t f = (uint32_t)k * (quatro ? 0x40000000u : 0x80000000u);
        d = ms * (1.0f + 0.13f * (float)k) + fundo * (m_sen(c->lfo[0] + f) + (hz2 > 0.0f ? 0.16f * m_sen(c->lfo[1] + f) : 0.0f));
        d *= 0.001f * FS;
        if (m_abs(d - c->d[k]) > 20.0f)                    /* canal recem-aberto: comeca ja no lugar */
            c->d[k] = d;
        n_tap(n == 1 ? dif : k & 1 ? c->r : c->l, c->at, ((uint32_t)(c->w + ATRASO) << 16) - (uint32_t)(c->d[k] * 65536.0f),
              (uint32_t)(65536 - (int32_t)((d - c->d[k]) * (65536.0f / (float)QN))), k & 2 ? -g * (1.0f - c->estreito) : g);
        c->d[k] = d;
        if (n == 1)                                        /* chorus so na diferenca entre os lados: some em mono */
            for (i = 0; i < QN; i++) {
                c->l[i] += dif[i];
                c->r[i] -= dif[i];
            }
    }
    c->w = (c->w + QN) & (ATRASO - 1);
    q->custo += n * CUSTO_TAP;
}

/* os parciais nascem todos de um lado ou do outro: cruza os lados para caber no fone e no PA mono */
static void abre_lados(Canal *c)
{
    int i;
    for (i = 0; i < QN; i++) {
        float a = c->l[i], b = c->r[i];
        c->l[i] = 0.78f * a + 0.42f * b;
        c->r[i] = 0.78f * b + 0.42f * a;
    }
}

/* caixa do piano: tres passa-tudo curtos (3 a 9 ms) espalham o som so na diferenca entre os lados. Abre a gravacao, que e de
 * um microfone so, e some na soma mono: nenhuma nota fica mais fraca por cancelamento */
static void caixa_piano(Faixa *q, Canal *c)
{
    static const uint16_t tam[3] = {149, 233, 397};
    float *x = q->a, *b = c->at;
    int i, k, p;
    for (i = 0; i < QN; i++)
        x[i] = 0.5f * (c->l[i] + c->r[i]);
    for (k = 0; k < 3; k++) {
        p = n_passa(x, b, (int)c->ap[k], tam[k]);
        c->ap[k] = (int16_t)n_passa(x + RM, b, p, tam[k]);
        b += tam[k];
    }
    n_soma(c->l, x, 0.42f, 0.0f);
    n_soma(c->r, x, -0.42f, 0.0f);
    q->custo += CUSTO_CAIXA;
}

static int tem_piano(int menos)
{
    int i;
    for (i = 0; i < MT_PARTES; i++)
        if (i != menos && pt[i].timbre == T_PIANO)
            return 1;
    return 0;
}

static void canal_quadro(Faixa *q, int ic)
{
    float *mist_l = q->mist[0][q->k], *mist_r = q->mist[1][q->k], *env_l = q->env[0][q->k], *env_r = q->env[1][q->k];
    Canal *c = &cn[ic];
    int t = c->timbre, l, n, apaga = c->apaga;
    float alvo, h, g;
    if (c->parte >= 0) {                                   /* a cauda guarda o ajuste do momento da troca */
        chega(&c->nivela, pt[c->parte].nivel, 0.03f);
        chega(&c->envioa, pt[c->parte].reverb, 0.02f);
        chega(&c->brilhoa, pt[c->parte].brilho, 0.02f);
    }
    if (c->som)
        c->resto = 60;
    else if (c->resto > 0) {
        if (--c->resto == 0) {                             /* silencio: nenhum resto fica decaindo nos filtros nem na linha */
            memset(c->at, 0, sizeof c->at);
            memset(c->hp, 0, sizeof c->hp);
            memset(c->corpo, 0, sizeof c->corpo);
            memset(c->pol, 0, sizeof c->pol);
        }
    }
    else {
        if (c->parte < 0 && !c->nafila)
            c->ativo = 0;
        c->nivel = t_ganho[t] * c->nivela * q->folga;
        c->envio = t_envio[t] * c->envioa * c->envioa;
        return;
    }
    if (c->sopro > 0.00002f || c->soproa > 0.00002f) {
        n_soma(c->l, ruido[q->k], c->soproa, (c->sopro - c->soproa) * (1.0f / (float)QN));
        n_soma(c->r, ruido_d[q->k], c->soproa, (c->sopro - c->soproa) * (1.0f / (float)QN));
        c->soproa = c->sopro;
    }
    switch (t) {
    case T_PIANO:
        if (c->grav < 0)
            abre_lados(c);
        caixa_piano(q, c);
        break;
    case T_ELETRICO: conjunto(q, c, 1, 0.75f, 0.0f, 7.0f, 1.7f, 0.55f, 1.0f); break;
    case T_METAIS:
        if (c->grav >= 0) {
            conjunto(q, c, 1, 0.31f, 0.0f, 13.0f, 1.2f, 0.30f, 1.0f);
            break;
        }
        conjunto(q, c, 2, 0.55f, 0.0f, 9.0f, 1.3f, 0.34f, 1.0f); break;
    case T_ARCOS:
        if (c->grav >= 0) {
            conjunto(q, c, 1, 0.31f, 0.0f, 13.0f, 1.2f, 0.30f, 1.0f);
            break;
        }
        for (l = 0; l < 2; l++) {
            float *b = l ? c->r : c->l;
            n_biq(b, &corpo[0], c->corpo[l][0]);
            n_biq(b, &corpo[1], c->corpo[l][1]);
            n_biq(b, &corpo[2], c->corpo[l][2]);
        }
        q->custo += 6 * CUSTO_BIQ;
        conjunto(q, c, 4, 0.61f, 5.7f, 6.0f, 2.1f, 0.40f, 0.8f);
        break;
    case T_PAD:      conjunto(q, c, 4, 0.33f, 0.0f, 9.5f, 3.6f, 0.44f, 0.8f); break;
    case T_SINO:     abre_lados(c); conjunto(q, c, 1, 0.45f, 0.0f, 8.0f, 1.0f, 0.30f, 1.0f); break;
    case T_SOLO:     conjunto(q, c, 2, 0.40f, 0.0f, 11.0f, 1.5f, 0.25f, 1.0f); break;
    default: break;
    }
    /* brilho nos timbres sem filtro proprio */
    if ((t == T_PIANO || t == T_ORGAO || t == T_SINO || c->grav >= 0) && m_abs(c->brilhoa - 0.5f) > 0.01f) {
        g = m_db((c->brilhoa - 0.5f) * 22.0f);
        n_polo(c->l, &c->pol[1][0], 0.20f, g);
        n_polo(c->r, &c->pol[1][1], 0.20f, g);
        q->custo += 2 * CUSTO_BIQ / 2;
    }
    if (t == T_ELETRICO && q->moda > 0.01f) {              /* tremolo que cruza os lados */
        c->lfo[2] += (uint32_t)(5.2f * DT * 4294967296.0f);
        h = 0.5f * q->moda * m_sen(c->lfo[2]);
    } else
        h = 0.0f;
    /* em camada, quem sustenta sai de baixo do outro */
    alvo = t == T_PIANO || t == T_ELETRICO ? 32.0f : t == T_ORGAO ? 45.0f : t == T_SINO ? 90.0f : t == T_PAD ? 75.0f : 65.0f;
    n = partes_ligadas();
    if (n >= 2) {
        int outro = -1, base = 0, i;
        for (i = 0; i < MT_PARTES; i++)
            if (i != c->parte && pt[i].timbre >= 0 && pt[i].timbre != t) {
                if (outro < 0)
                    outro = pt[i].timbre;
                base |= pt[i].timbre == T_PIANO || pt[i].timbre == T_ELETRICO || pt[i].timbre == T_ORGAO;
            }
        if (outro < 0)
            ;
        else if (n == 2) {
            if (t == T_PAD || t == T_ARCOS || t == T_METAIS)
                alvo = outro == T_PAD && t != T_PAD ? 130.0f : outro == T_ARCOS || outro == T_METAIS ? 90.0f : 185.0f;
            else if (t == T_SINO)
                alvo = 220.0f;
        } else if (t == T_PAD)                             /* tres ou quatro: um so fica com o grave */
            alvo = base ? 190.0f : 85.0f;
        else if (t == T_ARCOS || t == T_METAIS)
            alvo = base ? 230.0f : 150.0f;
        else if (t == T_SINO)
            alvo = 260.0f;
        else if (t == T_ELETRICO && tem_piano(c->parte))
            alvo = 130.0f;
    }
    if (m_abs(c->hz - alvo) > 0.5f) {
        c->hz += (alvo - c->hz) * 0.05f;
        if (m_abs(c->hz - alvo) <= 0.5f)
            c->hz = alvo;
        biq_faz(&c->khp, EQ_PA, c->hz, 0.7f, 0.0f);
    }
    n_biq(c->l, &c->khp, c->hp[0]);
    n_biq(c->r, &c->khp, c->hp[1]);
    alvo = apaga ? 0.0f : t_ganho[t] * c->nivela * q->folga;
    g = t_envio[t] * c->envioa * c->envioa;
    n_mistura(mist_l, env_l, c->l, c->nivel * (1.0f + c->grave), (alvo * (1.0f + h) - c->nivel * (1.0f + c->grave)) / (float)QN,
              c->envio, (g - c->envio) / (float)QN);
    n_mistura(mist_r, env_r, c->r, c->nivel * (1.0f - c->grave), (alvo * (1.0f - h) - c->nivel * (1.0f - c->grave)) / (float)QN,
              c->envio, (g - c->envio) / (float)QN);
    c->grave = h;
    c->nivel = alvo;
    c->envio = g;
    q->custo += CUSTO_CANAL;
    if (apaga) {
        for (l = 0; l < q->nv; l++)
            if (vz[q->lista[l]].canal == ic)
                vz[q->lista[l]].estado = V_LIVRE;
        if (c->grav < 0 && (t == T_SINO || t == T_PIANO))  /* os parciais saem com as vozes: orfaos, soariam na proxima dona da voz */
            for (l = 0; l < par_topo; l++)
                if (pc[l].voz >= 0 && vz[pc[l].voz].estado == V_LIVRE)
                    pc[l].voz = -1;
        c->ativo = 0;
    }
}

/* ================================================================ notas */
static int vivas_no(int ic)
{
    int i, n = 0;
    for (i = 0; i < VOZES; i++)
        n += vz[i].estado != V_LIVRE && vz[i].canal == ic;
    return n;
}

static int soando_no(int ic)                               /* sem contar as que ja estao saindo */
{
    int i, n = 0;
    for (i = 0; i < VOZES; i++)
        n += vz[i].canal == ic && vz[i].estado != V_LIVRE && vz[i].estado != V_CORTADA;
    return n + cn[ic].nafila;
}

static void voz_solta(int i, int novo)
{
    Voz *v = &vz[i];
    int t = cn[v->canal].timbre;
    if (v->estado == V_LIVRE || v->estado == V_CORTADA || v->estado == novo)
        return;
    v->estado = (uint8_t)novo;
    if (gravado(t) >= 0)
        return;                                            /* grav_quadro cuida da soltura */
    if (t == T_PIANO)
        par_abafa(i, novo == V_CORTADA ? 150.0f : (7.0f + 11.0f * m_lim((float)(v->nota - 36) * 0.02f, 0.0f, 1.0f)) / v->sol);
    else if (t == T_SINO)
        par_abafa(i, novo == V_CORTADA ? 150.0f : 3.2f / v->sol);
    else if (t == T_ORGAO)
        orgao_solta(v);
}

/* uma vaga: livre; senao a que esta acabando mais baixo. As ativas passam do limite por custo, nao por vaga */
static int voz_vaga(void)
{
    int i, m = 0;
    float menor = 1e9f;
    for (i = 0; i < VOZES; i++)
        if (vz[i].estado == V_LIVRE)
            return i;
    for (i = 0; i < VOZES; i++) {
        float n = vz[i].nivel + (vz[i].estado == V_CORTADA ? 0.0f : vz[i].estado == V_SOLTA ? 10.0f : 100.0f);
        if (n < menor) {
            menor = n;
            m = i;
        }
    }
    for (i = 0; i < PARCIAIS; i++)
        if (pc[i].voz == m)
            pc[i].voz = -1;
    return m;
}

/* Quem sai quando falta processador, do primeiro ao ultimo:
 *   as ja soltas; o som de uma cena que ja foi trocada; restos quase mudos do pedal; o acorde velho no pedal, se ha acorde novo na mao;
 *   oitavas dobradas das outras camadas (as que sustentam, depois as outras; a camada mais baixa antes); dobras da principal;
 *   por fim notas unicas das outras camadas e as da principal, a quinta antes, a terca e a setima no fim.
 * Nunca saem: a nota mais aguda de cada camada, o baixo da principal (preso ou no pedal, ate entrar outro na mesma regiao) e as duas
 * ultimas vozes de uma camada. */
static int sustenta(int t) { return t != T_PIANO && t != T_ELETRICO && t != T_SINO; }

static int orcamento(void) { return MT_ORCAMENTO + (partes_ligadas() > 2 ? MT_ORC_CAMADAS : 0) - gm.alivio * 60; }

static int custo_voz(int t, int magra)                     /* de uma nota nova */
{
    if (gravado(t) >= 0)
        return CUSTO_GRAVADA;
    if (magra && (t == T_PAD || t == T_ARCOS || t == T_METAIS))
        return CUSTO_MAGRA;
    return t == T_SINO ? (magra ? 12 : 13) * CUSTO_PARCIAL : t == T_PIANO ? 8 * CUSTO_PARCIAL : t == T_ELETRICO ? (magra ? CUSTO_FMAGRA : CUSTO_FM2 + CUSTO_FM) : t == T_ORGAO ? 7 * CUSTO_RODA / 2
         : t == T_PAD ? CUSTO_PAD : t == T_ARCOS ? CUSTO_SERRA : CUSTO_SERRA4;
}

static int custo_de(const Voz *v)                          /* de uma que ja soa */
{
    int t = cn[v->canal].timbre;
    if (cn[v->canal].grav >= 0)
        return CUSTO_GRAVADA;
    if (t == T_ELETRICO)
        return v->magra ? CUSTO_FMAGRA : CUSTO_FM2 + (v->u.e.a[1] > 0.0006f ? CUSTO_FM : 0);
    return custo_voz(t, v->magra);
}

static int custo_canal(int t)
{
    int taps = partes_ligadas() > 2 ? 2 : 4;
    return CUSTO_CANAL + (t == T_ARCOS ? taps * CUSTO_TAP + 6 * CUSTO_BIQ : t == T_PAD ? taps * CUSTO_TAP : t == T_ORGAO ? CUSTO_LESLIE
                          : (t == T_METAIS && gravado(t) < 0) || t == T_SOLO ? 2 * CUSTO_TAP : t == T_PIANO ? CUSTO_CAIXA : CUSTO_TAP);
}

static int principal(void)
{
    int p;
    for (p = 0; p < MT_PARTES; p++)
        if (pt[p].canal >= 0 && pt[p].nivel > 0.0f)
            return pt[p].canal;
    return -1;
}

static void censo_muda(int i, int d)
{
    int k = vz[i].canal, c = vz[i].nota % 12;
    if ((vz[i].estado != V_PRESA && vz[i].estado != V_PEDAL) || vz[i].velha)
        return;
    censo.soa[k] = (uint8_t)(censo.soa[k] + d);
    censo.classe[k][c] = (uint8_t)(censo.classe[k][c] + d);
    if (vz[i].estado == V_PRESA) {
        censo.presas[k] = (uint8_t)(censo.presas[k] + d);
    }
}

static void conta_gente(void)
{
    int i;
    memset(censo.presas, 0, sizeof censo.presas);
    memset(censo.soa, 0, sizeof censo.soa);
    memset(censo.classe, 0, sizeof censo.classe);
    for (i = 0; i < CANAIS; i++)
        censo.cabeca[i] = -1;
    for (i = VOZES - 1; i >= 0; i--)
        if (vz[i].estado != V_LIVRE) {
            censo_muda(i, 1);
            censo.prox[i] = censo.cabeca[vz[i].canal];
            censo.cabeca[vz[i].canal] = (int8_t)i;
        }
    censo.sujo = 0;
    censo.pesado = 0;
    censo.piso = -1.0f;
    censo.princ = principal();
}

/* o valor de cada nota na harmonia: acha a fundamental provavel do que esta na mao, no pedal e na fila */
static void harmonia(void)
{
    static const int8_t valor[12] = {6, 4, 5, 9, 9, 3, 4, 1, 4, 4, 8, 8};
    uint32_t h = 0;
    int i, p, c, melhor = -1, pontos = -1, grave = 999;
    censo.mao = 0;
#define TEM(x) (h >> ((x) % 12) & 1u)
    for (i = 0; i < VOZES; i++)
        if ((vz[i].estado == V_PRESA || vz[i].estado == V_PEDAL) && cn[vz[i].canal].parte >= 0 && !vz[i].velha) {
            h |= 1u << (vz[i].nota % 12);
            if (vz[i].estado == V_PRESA)
                censo.mao |= 1u << (vz[i].nota % 12);
            if (vz[i].nota < grave)
                grave = vz[i].nota;
        }
    for (i = 0; i < nfila; i++)
        for (p = 0; p < MT_PARTES; p++)
            if (fila[i].falta >> p & 1u) {
                h |= 1u << (fila[i].nota[p] % 12);
                censo.mao |= 1u << (fila[i].nota[p] % 12);
                if (fila[i].nota[p] < grave)
                    grave = fila[i].nota[p];
            }
    for (c = 0; c < 12; c++)
        if (TEM(c)) {
            p = 3 * (int)TEM(c + 7) + 3 * (int)(TEM(c + 4) | TEM(c + 3)) + (int)(TEM(c + 10) | TEM(c + 11)) + (c == grave % 12 ? 2 : 0);
            if (p > pontos) {
                pontos = p;
                melhor = c;
            }
        }
    for (c = 0; c < 12 && melhor >= 0; c++) {
        i = (c - melhor + 12) % 12;
        censo.harm[c] = (int8_t)(i == 5 && !TEM(melhor + 3) && !TEM(melhor + 4) ? 9 : valor[i]);
    }
#undef TEM
    for (c = censo.namao = 0; c < 12; c++)
        censo.namao += (int)(censo.mao >> c & 1u);
}

/* i: voz, ou -1 para a que quer nascer (presa, nota dada) */
static float quanto_vale(int k, int i, int nota)
{
    const Canal *c = &cn[k];
    int cl = nota % 12, dobra = censo.classe[k][cl] > (i >= 0 ? 1 : 0), princ = k == censo.princ, preso = i < 0 || vz[i].estado == V_PRESA;
    float vol = 400.0f * c->nivela, idade = i < 0 ? 0.0f : m_lim((float)(gm.agora - vz[i].idade), 0.0f, 9e5f), v;
    int fica = sustenta(c->timbre);
    if (!preso && !fica)
        vol *= m_lim(vz[i].nivel * 20.0f, 0.0f, 1.0f);
    if (c->parte < 0)
        return 1000.0f + 150.0f * (float)(MT_PARTES - 1 - c->era) + (dobra ? 0.0f : 60.0f) + (nota == censo.alta[k] ? 60.0f : 0.0f);
    if (c->nivela == 0.0f && pt[c->parte].nivel == 0.0f)
        return 900.0f;
    if (nota >= censo.alta[k] || (i >= 0 && i == censo.baixo))
        return 1e9f;
    if (!preso && !fica && vz[i].nivel < 0.0015f && idade > 200.0f)
        return 2000.0f + vol;
    v = vol + 2.0f * (float)censo.harm[cl] - (idade > 40.0f ? 60.0f : 0.0f);
    if (!preso && censo.namao >= 3 && !(censo.mao >> cl & 1u))
        return (princ ? 4900.0f : 2500.0f) + v;            /* nota que o acorde na mao nao tem */
    if (princ && !preso && nota < 48 && (censo.baixo < 0 || (int32_t)(vz[censo.baixo].idade - vz[i].idade) <= 100))
        dobra = 0;                                         /* a regiao grave do pedal, enquanto o baixo for o mesmo */
    if (dobra)
        return (princ ? 5000.0f : fica ? 3000.0f : 4000.0f) + (preso ? 500.0f : 0.0f) + 0.95f * v;
    if (censo.soa[k] <= (i >= 0 ? 2 : 1))
        return 1e9f;
    return (princ ? 8000.0f : 6000.0f) + 100.0f * (float)censo.harm[cl] + (preso ? 50.0f : 0.0f) + 0.1f * v;
}

#define ATIVA(i) ((vz[i].estado == V_PRESA || vz[i].estado == V_PEDAL) && !vz[i].velha)
#define DO_CANAL(i, k) for (i = censo.cabeca[k]; i >= 0; i = censo.prox[i])
static void pesa_canal(int k)
{
    int i, solta = -1, alta = -1, b = -1;
    DO_CANAL(i, k)
        if (ATIVA(i)) {
            int n = vz[i].nota;
            if (vz[i].estado == V_PRESA && n > alta)
                alta = n;
            if (n > solta)
                solta = n;
            if (b < 0 || n < vz[b].nota)
                b = i;
        }
    censo.alta[k] = (int16_t)(alta < 0 ? solta : alta);
    if (k == censo.princ) {                                /* um baixo novo perto do velho, tocado depois, toma o lugar dele */
        if (b >= 0)
            DO_CANAL(i, k)
                if (ATIVA(i) && vz[i].nota <= vz[b].nota + 5 && (int32_t)(vz[i].idade - vz[b].idade) > 100)
                    b = i;
        censo.baixo = b;
    }
    DO_CANAL(i, k)
        if (vz[i].estado == V_PRESA || vz[i].estado == V_PEDAL)
            censo.vale[i] = vz[i].velha ? 1500.0f : quanto_vale(k, i, vz[i].nota);
}

static void pesa_tudo(void)
{
    int i;
    if (censo.pesado) {                                    /* so o que mudou */
        for (i = 0; censo.sujo; i++, censo.sujo >>= 1)
            if (censo.sujo & 1u)
                pesa_canal(i);
        return;
    }
    censo.sujo = 0;
    censo.pesado = 1;
    censo.baixo = -1;
    harmonia();
    for (i = 0; i < CANAIS; i++)
        if (cn[i].ativo)
            pesa_canal(i);
}

/* depois de conta_gente. ic e nota: a voz que quer nascer (ic -1: nenhuma). 1: saiu alguem; 0: nao ha quem possa sair; 2: a que quer
 * nascer e a que menos faria falta: melhor nem nascer */
static int rouba(int faixa, int ic, int nota)
{
    int i, k, m = -1;
    float menor = 1e8f, v, eu = 1e9f;
    pesa_tudo();
    if (ic >= 0) {
        eu = quanto_vale(ic, -1, nota);
        if (eu <= censo.piso)
            return 2;
    }
    for (i = 0; i < VOZES; i++) {
        if (vz[i].estado == V_LIVRE || vz[i].estado == V_CORTADA || (faixa >= 0 && cn[vz[i].canal].faixa != faixa))
            continue;
        v = vz[i].estado == V_SOLTA ? vz[i].nivel : censo.vale[i];
        if (v < menor) {
            menor = v;
            m = i;
        }
    }
    if (eu <= menor && eu < 1e8f) {
        if (faixa < 0)
            censo.piso = menor < 1e8f ? menor : 1e8f;      /* daqui para baixo, neste bloco, ninguem mais precisa procurar */
        return 2;
    }
    if (m < 0)
        return 0;
    k = vz[m].canal;
    censo.carga[cn[k].faixa] -= custo_de(&vz[m]);
    censo.vivas--;
    if (vz[m].estado == V_SOLTA)
        voz_solta(m, V_CORTADA);
    else {
        censo_muda(m, -1);
        voz_solta(m, V_CORTADA);
        censo.sujo |= 1u << k;
    }
    if (cn[k].parte < 0 && !cn[k].nafila && !cn[k].apaga && !soando_no(k)) {
        cn[k].apaga = 1;                                   /* a cauda ficou sem vozes: o canal dela tambem custa, e sai junto */
        censo.carga[cn[k].faixa] -= custo_canal(cn[k].timbre);
    }
    return 1;
}

/* reparte os canais entre as faixas (o mais caro primeiro, sempre na mais leve) e diz a carga de cada uma. Os timbres de parciais
 * andam juntos: dividem a mesma lista. extra: custo de uma nota que vai entrar no canal ic. Devolve as vozes ativas */
static int reparte(int carga[2], int ic, int extra)
{
    int peso[CANAIS], i, k, n = 0, m, par = -1;
    for (i = 0; i < CANAIS; i++)
        peso[i] = !cn[i].ativo ? -1 : ((cn[i].parte >= 0 && pt[cn[i].parte].nivel > 0.0f) || cn[i].resto > 0 || i == ic) ? custo_canal(cn[i].timbre) : 0;
    if (ic >= 0)
        peso[ic] += extra;
    for (i = 0; i < VOZES; i++)
        if (vz[i].estado != V_LIVRE && vz[i].estado != V_CORTADA) {
            n++;
            peso[vz[i].canal] += custo_de(&vz[i]);
        }
    for (i = 0; i < CANAIS; i++)
        if (peso[i] >= 0 && cn[i].grav < 0 && (cn[i].timbre == T_SINO || cn[i].timbre == T_PIANO)) {
            if (par < 0)
                par = i;
            else {
                peso[par] += peso[i];
                peso[i] = -2;
            }
        }
    carga[0] = CUSTO_FIXO;
    carga[1] = 0;
    for (;;) {
        for (i = 0, m = -1; i < CANAIS; i++)
            if (peso[i] >= 0 && (m < 0 || peso[i] > peso[m]))
                m = i;
        if (m < 0)
            break;
        k = gm.roda && carga[1] < carga[0];
        carga[k] += peso[m];
        cn[m].faixa = (uint8_t)k;
        peso[m] = -1;
    }
    for (i = 0; i < CANAIS; i++)
        if (peso[i] == -2)
            cn[i].faixa = cn[par].faixa;
    return n;
}

/* abre lugar para uma voz nova; 0: ela nao deve nascer */
static int cabe(int ic, int nota, int custo)
{
    int volta, r, f = cn[ic].faixa;
    for (volta = 0; volta < 24; volta++) {
        if (censo.vivas < VOZES - 8 && censo.carga[f] + custo <= orcamento())
            return 1;
        if (gm.roda && !censo.repartiu) {                  /* dois nucleos: antes de tirar alguem, equilibra de novo */
            censo.repartiu = 1;
            censo.vivas = reparte(censo.carga, ic, custo);
            f = cn[ic].faixa;
            censo.carga[f] -= custo;
            continue;
        }
        r = rouba(censo.vivas < VOZES - 8 && gm.roda ? f : -1, ic, nota);
        if (r != 1)
            return r == 0;
    }
    return 1;
}

/* devolve a voz que nasceu, ou -1 */
static int toca(int ic, int p, int origem, int tecla, int nota, float vel)
{
    Canal *c = &cn[ic];
    int t = c->timbre, i, n, magra, custo;
    float ata = pt[p].ata;
    Voz *v;
    if (pt[p].curva)
        vel = pt[p].curva == MT_CURVA_FIXA ? 100.0f / 127.0f : m_lim(m_pot(vel, pt[p].curva == MT_CURVA_LEVE ? 0.62f : 1.5f), 0.02f, 1.0f);
    if (e_serra(t) && serra_de(t)->mono) {                 /* solo: ligadura se ja ha voz presa */
        for (i = 0; i < VOZES; i++)
            if (vz[i].canal == ic && (vz[i].estado == V_PRESA || vz[i].estado == V_PEDAL)) {
                v = &vz[i];
                if (v->estado == V_PRESA) {
                    v->u.s.altalvo = (float)nota;
                    v->nota = (int16_t)nota;
                    v->tecla = (uint8_t)tecla;
                    v->origem = (uint8_t)origem;
                    v->adiada = 0;
                    return i;
                }
                voz_solta(i, V_SOLTA);
            }
    } else if (censo.soa[ic])
        DO_CANAL(i, ic)                                    /* repeticao: a anterior sai com o abafador */
            if (vz[i].tecla == tecla && vz[i].origem == origem &&
                (vz[i].estado == V_PRESA || vz[i].estado == V_PEDAL)) {
                censo_muda(i, -1);
                voz_solta(i, V_SOLTA);
                censo.sujo |= 1u << ic;
            }
    magra = partes_ligadas() > 2 && t != T_SOLO;
    custo = custo_voz(t, magra);
    if (!cabe(ic, nota, custo))
        return -1;
    n = censo.presas[ic];
    i = voz_vaga();
    v = &vz[i];
    if (v->estado != V_LIVRE) {                            /* tomada de quem ainda saia: deixa a corrente do canal antigo antes de entrar noutra */
        int8_t *e = &censo.cabeca[v->canal];
        while (*e >= 0 && *e != i)
            e = &censo.prox[*e];
        if (*e == i)
            *e = censo.prox[i];
        if (v->estado != V_CORTADA) {
            censo_muda(i, -1);
            censo.carga[cn[v->canal].faixa] -= custo_de(v);
            censo.vivas--;
        }
        censo.sujo |= 1u << v->canal;
    }
    v->estado = V_PRESA;
    v->canal = (uint8_t)ic;
    v->origem = (uint8_t)origem;
    v->tecla = (uint8_t)tecla;
    v->nota = (int16_t)nota;
    v->vel = vel;
    v->idade = gm.agora;
    v->adiada = v->velha = v->ataque = v->natq = 0;
    v->magra = (uint8_t)magra;
    v->nivel = 0.05f;
    v->sol = pt[p].sol;
    v->rampa = 1.0f;
    v->sobe = 0.0f;
    if (ata > 1.001f && (gravado(t) >= 0 || !e_serra(t))) {                     /* quem ja entra na hora ganha uma rampa, de ate 420 ms */
        v->rampa = 0.0f;
        v->sobe = DT / (0.060f * (ata - 1.0f));
    }
    v->g[0] = v->g[1] = 0.0f;
    censo_muda(i, 1);
    censo.sujo |= 1u << ic;
    censo.prox[i] = censo.cabeca[ic];
    censo.cabeca[ic] = (int8_t)i;
    censo.carga[c->faixa] += custo;
    censo.vivas++;
    par_onde = 0;
    if (gravado(t) >= 0)
        grav_toca(v, gravado(t));
#ifndef __PI32V2__
    else if (t == T_PIANO)
        piano_toca(i, nota, vel);
#endif
    else if (t == T_SINO)
        sino_toca(i, nota, vel);
    else if (t == T_ELETRICO) {
        fm_toca(v);
    } else if (t == T_ORGAO)
        orgao_toca(v, c, n == 0);
    else
        serra_toca(v, serra_de(t), ata);
    if (v->sobe > 0.0f && gravado(t) < 0 && (t == T_SINO || t == T_PIANO))
        v->natq = v->ataque = (uint8_t)m_lim(1.0f / v->sobe, 4.0f, 250.0f);
    return i;
}

/* ---- a fila */
#ifdef MT_CONTA
unsigned mt_atraso[2];               /* testes: a maior espera, em trechos, da camada principal e das outras */
#endif
static void fila_tira(Espera *e, int p)
{
    e->falta &= (uint8_t)~(1u << p);
    if (cn[e->canal[p]].nafila)
        cn[e->canal[p]].nafila--;
}

static void fila_arruma(void)
{
    int i, j;
    for (i = j = 0; i < nfila; i++)
        if (fila[i].falta) {
            if (i != j)
                fila[j] = fila[i];
            j++;
        }
    nfila = j;
}

static int fila_nasce(Espera *e, int p)
{
    int i, antes = censo.vivas;
    i = toca(e->canal[p], p, e->origem, e->tecla, e->nota[p], e->vel);
    fila_tira(e, p);
    if (i < 0)
        return 0;
#ifdef MT_CONTA
    if (gm.agora - e->quando > (p == e->princ ? mt_atraso[0] : mt_atraso[1]))
        mt_atraso[p != e->princ] = gm.agora - e->quando;
#endif
    if (e->adiada) {                                       /* ja foi solta: soa o mesmo tempo que ficou presa */
        vz[i].adiada = e->adiada;
        vz[i].solta_em = gm.agora + e->dura;
    }
    return antes >= censo.vivas ? 2 : 1;                   /* quem precisou tirar alguem custa por dois */
}

/* o solo e uma voz so, quase sempre ligadura: nasce antes de todos */
static int solos_nascem(int partos)
{
    int i, p, tinha = partos, contado = 0;
    for (p = 0; p < MT_PARTES; p++)
        for (i = 0; i < nfila && partos > 0; i++)
            if ((fila[i].falta >> p & 1u) && cn[fila[i].canal[p]].timbre == T_SOLO) {
                if (!contado++) {
                    censo.vivas = reparte(censo.carga, -1, 0);
                    conta_gente();
                }
                partos -= fila_nasce(&fila[i], p);
            }
    if (contado)
        fila_arruma();
    return tinha - partos;
}

static int vai_faltar(void)
{
    int i, p, n = 0, c = 0, magra = partes_ligadas() > 2;
    for (i = 0; i < nfila; i++)
        for (p = 0; p < MT_PARTES; p++)
            if (fila[i].falta >> p & 1u) {
                n++;
                c += custo_voz(cn[fila[i].canal[p]].timbre, magra);
            }
    return n && (censo.vivas + n > VOZES - 8 || censo.carga[0] + censo.carga[1] + c > orcamento());
}

/* a ordem de quem mais faria falta: a principal inteira; das outras, a nota mais aguda e uma de cada classe; o que sobra (dobras) segue
 * pelo caminho comum. Em cada camada, o toque mais velho antes */
static int partos_escolhe(int partos)
{
    int i, j, p, passo, turma, alta, k;
    uint32_t visto;
    for (passo = 0; passo < 2; passo++)
        for (p = 0; p < MT_PARTES; p++)
            for (i = 0; i < nfila && partos > 0; i += turma) {
                uint32_t t = fila[i].quando;
                k = -1;
                for (turma = 0, alta = -1, visto = 0; i + turma < nfila && fila[i + turma].quando == t; turma++) {
                    j = i + turma;
                    if ((fila[j].falta >> p & 1u) && (fila[j].princ == p) == (passo == 0)) {
                        k = fila[j].canal[p];
                        if (alta < 0 || fila[j].nota[p] > fila[alta].nota[p])
                            alta = j;
                    }
                }
                if (alta < 0)
                    continue;
                for (j = 0; j < 12; j++)
                    visto |= (uint32_t)(censo.classe[k][j] != 0) << j;
                visto |= 1u << (fila[alta].nota[p] % 12);
                partos -= fila_nasce(&fila[alta], p);
                for (j = i; j < i + turma && partos > 0; j++)
                    if ((fila[j].falta >> p & 1u) && (fila[j].princ == p) == (passo == 0) && !(visto >> (fila[j].nota[p] % 12) & 1u)) {
                        visto |= 1u << (fila[j].nota[p] % 12);
                        partos -= fila_nasce(&fila[j], p);
                    }
                for (j = i; j < i + turma && partos > 0 && passo == 0; j++)
                    if ((fila[j].falta >> p & 1u) && fila[j].princ == p)
                        partos -= fila_nasce(&fila[j], p);
            }
    return partos;
}

/* faz nascer ate `partos` vozes. Primeiro a camada principal (a primeira ligada), ate dez notas, qualquer que seja a fila; depois as
 * outras, o toque mais velho primeiro, e nele a nota mais grave e a mais aguda de cada camada antes do meio. Devolve quantas nasceram */
static int partos_faz(int partos)
{
    int i, p, passo, turma, tinha = partos, a;
    uint32_t prazo = gm.teto < PARTOS ? 2u * PRAZO : PRAZO;
    if (vai_faltar()) {                                    /* nem tudo cabe: nasce antes o que nao sairia depois */
        pesa_tudo();
        if (partos > PARTOS - 1) {                         /* escolher custa: o bloco paga com uma voz a menos */
            tinha -= partos - (PARTOS - 1);
            partos = PARTOS - 1;
        }
        partos = partos_escolhe(partos);
    }
    for (i = 0, a = partos < 10 ? partos : 10; i < nfila && a > 0; i++) {
        p = fila[i].princ;
        if (fila[i].falta >> p & 1u) {
            passo = fila_nasce(&fila[i], p);
            a -= passo;
            partos -= passo;
        }
    }
    for (i = 0; i < nfila; i += turma) {
        uint32_t t = fila[i].quando;
        int j;
        for (turma = 0; i + turma < nfila && fila[i + turma].quando == t; turma++)
            ;
        for (passo = 0; passo < 2 && partos > 0; passo++)
            for (p = 0; p < MT_PARTES && partos > 0; p++) {
                int lo = -1, hi = -1;
                if (!passo) {
                    for (j = i; j < i + turma; j++)
                        if ((fila[j].falta >> p & 1u) && fila[j].princ != p) {
                            if (lo < 0 || fila[j].nota[p] < fila[lo].nota[p]) lo = j;
                            if (hi < 0 || fila[j].nota[p] > fila[hi].nota[p]) hi = j;
                        }
                    if (lo >= 0)
                        partos -= fila_nasce(&fila[lo], p);
                    if (hi != lo && partos > 0)
                        partos -= fila_nasce(&fila[hi], p);
                } else
                    for (j = i; j < i + turma && partos > 0; j++)
                        if (fila[j].falta >> p & 1u)
                            partos -= fila_nasce(&fila[j], p);
            }
        if (gm.agora - t >= prazo)                         /* passou do prazo com a casa cheia: nao entra atrasada */
            for (j = i; j < i + turma; j++)
                for (p = 0; p < MT_PARTES; p++)
                    if ((fila[j].falta >> p & 1u) && (p != fila[j].princ || gm.agora - t >= 2u * PRAZO))
                        fila_tira(&fila[j], p);
    }
    fila_arruma();
    return tinha - partos;
}

static int som_da(int parte, int nota)
{
    int n = nota + 12 * pt[parte].oitava + gm.tom;
    while (n < 21) n += 12;
    while (n > 108) n -= 12;
    return n;
}

/* solo: a voz i volta para a ultima tecla que continua presa. 0: nao ha nenhuma */
static int solo_volta(int i)
{
    Canal *c = &cn[vz[i].canal];
    int de;
    if (!c->npilha)
        return 0;
    de = c->pilha[c->npilha - 1][0];
    vz[i].nota = (int16_t)(vz[i].nota + de - vz[i].tecla);
    vz[i].u.s.altalvo = (float)vz[i].nota;
    vz[i].tecla = (uint8_t)de;
    vz[i].origem = c->pilha[c->npilha - 1][1];
    return 1;
}

void mt_nota(int origem, int nota, int vel)
{
    int i, p, j, frente = 0;
    origem = origem ? 1 : 0;
    if (nota < 0 || nota > 127)
        return;
    if (vel > 0) {
        float v = m_lim((float)vel * (1.0f / 127.0f), 0.02f, 1.0f);
        Espera *e;
        if (nfila == FILA) {                               /* nem os dois teclados inteiros chegam aqui */
            for (p = 0; p < MT_PARTES; p++)
                if (fila[0].falta >> p & 1u)
                    fila_tira(&fila[0], p);
            fila_arruma();
        }
        e = &fila[nfila];
        e->quando = gm.agora;
        e->vel = v;
        e->origem = (uint8_t)origem;
        e->tecla = (uint8_t)nota;
        e->falta = e->adiada = e->princ = 0;
        for (p = 0; p < MT_PARTES; p++) {
            Canal *c;
            if (pt[p].canal < 0)
                continue;
            c = &cn[pt[p].canal];
            if (pt[p].nivel <= 0.0f || !(pt[p].origem >> origem & 1))
                continue;                                  /* camada muda ou de outro teclado: nem nasce */
            if (c->timbre == T_SOLO) {                     /* pilha de teclas presas */
                for (i = j = 0; i < c->npilha; i++)
                    if (c->pilha[i][0] != nota || c->pilha[i][1] != origem) {
                        c->pilha[j][0] = c->pilha[i][0];
                        c->pilha[j++][1] = c->pilha[i][1];
                    }
                if (j == 16) {
                    memmove(c->pilha[0], c->pilha[1], 30);
                    j = 15;
                }
                c->pilha[j][0] = (uint8_t)nota;
                c->pilha[j][1] = (uint8_t)origem;
                c->npilha = (uint8_t)(j + 1);
            }
            e->nota[p] = (uint8_t)som_da(p, nota);
            e->canal[p] = (uint8_t)pt[p].canal;
            if (!frente && c->timbre != T_SOLO) {          /* o solo nasce antes de todos, a parte */
                e->princ = (uint8_t)p;
                frente = 1;
            }
            e->falta |= (uint8_t)(1u << p);
            c->nafila++;
        }
        if (e->falta)
            nfila++;
        return;
    }
    for (p = 0; p < CANAIS; p++) {                         /* solo: volta para a tecla que continua presa */
        Canal *c = &cn[p];
        if (!c->ativo || c->timbre != T_SOLO)
            continue;
        for (i = j = 0; i < c->npilha; i++)
            if (c->pilha[i][0] != nota || c->pilha[i][1] != origem) {
                c->pilha[j][0] = c->pilha[i][0];
                c->pilha[j++][1] = c->pilha[i][1];
            }
        c->npilha = (uint8_t)j;
        for (i = 0; i < VOZES && j > 0; i++)
            if (vz[i].estado == V_PRESA && !vz[i].adiada && vz[i].canal == p && vz[i].tecla == nota && vz[i].origem == origem)
                solo_volta(i);
    }
    for (i = 0; i < nfila; i++)                            /* ainda por nascer: solta depois de soar */
        if (fila[i].tecla == nota && fila[i].origem == origem && !fila[i].adiada) {
            uint32_t d = gm.agora - fila[i].quando;
            fila[i].adiada = gm.pedal[origem] ? 2 : 1;
            fila[i].dura = (uint8_t)(d < 4u ? 4u : d > 200u ? 200u : d);
        }
    for (i = 0; i < VOZES; i++)
        if (vz[i].tecla == nota && vz[i].estado == V_PRESA && !vz[i].adiada && vz[i].origem == origem) {
            if (gm.pedal[origem])
                vz[i].estado = V_PEDAL;
            else
                voz_solta(i, V_SOLTA);
        }
}

void mt_pedal(int origem, int ligado)
{
    int i;
    origem = origem ? 1 : 0;
    gm.pedal[origem] = ligado != 0;
    if (!ligado) {
        for (i = 0; i < nfila; i++)
            if (fila[i].adiada && fila[i].origem == origem)
                fila[i].adiada = 1;
        for (i = 0; i < VOZES; i++)
            if (vz[i].origem == origem) {
                if (vz[i].estado == V_PEDAL)
                    voz_solta(i, V_SOLTA);
                else if (vz[i].estado == V_PRESA && vz[i].adiada)
                    vz[i].adiada = 1;
            }
    }
}

/* ================================================================ partes */
static void canal_abre(int ic, int parte, int timbre)
{
    Canal *c = &cn[ic];
    int i;
    memset(c, 0, sizeof *c);
    c->ativo = 1;
    c->timbre = (int8_t)timbre;
    c->grav = (int8_t)gravado(timbre);
    c->parte = (int8_t)parte;
    c->nivela = pt[parte].nivel;
    c->envioa = pt[parte].reverb;
    c->brilhoa = pt[parte].brilho;
    c->nivel = t_ganho[timbre] * c->nivela * gm.folga;
    c->envio = t_envio[timbre] * c->envioa * c->envioa;
    c->vrot[0] = 0.78f;
    c->vrot[1] = 0.66f;
    c->clique = 1.0f;
    c->hz = 50.0f;
    c->estreito = partes_ligadas() > 2 ? 1.0f : 0.0f;
    biq_faz(&c->khp, EQ_PA, c->hz, 0.7f, 0.0f);
    for (i = 0; i < 4; i++) {
        c->d[i] = 300.0f;
        c->amp[i] = 0.6f;
    }
    if (timbre == T_ORGAO)
        c->d[0] = c->d[1] = 16.0f;
}

static void fila_larga(int ic)                             /* o canal vai fechar: esquece o que nasceria nele */
{
    int i, p;
    for (i = 0; i < nfila; i++)
        for (p = 0; p < MT_PARTES; p++)
            if ((fila[i].falta >> p & 1u) && fila[i].canal[p] == ic)
                fila_tira(&fila[i], p);
    fila_arruma();
}

void mt_parte(int parte, int timbre)
{
    int i, livre = -1, menos = -1, n, menor = 999;
    if (parte < 0 || parte >= MT_PARTES || timbre >= MT_TIMBRES)
        return;
    if (timbre < 0)
        timbre = -1;
    if (pt[parte].timbre == timbre)
        return;
    pt[parte].timbre = (int8_t)timbre;
    if (pt[parte].canal >= 0) {
        cn[pt[parte].canal].parte = -1;
        cn[pt[parte].canal].era = (uint8_t)parte;
        cn[pt[parte].canal].ordem = ++gm.ordem;
        cn[pt[parte].canal].npilha = 0;
        pt[parte].canal = -1;
    }
    if (timbre < 0)
        return;
    for (i = 0; i < CANAIS; i++)                           /* o mesmo timbre ainda soa numa cauda: retoma */
        if (cn[i].ativo && cn[i].parte < 0 && cn[i].timbre == timbre) {
            cn[i].parte = (int8_t)parte;
            cn[i].apaga = 0;
            for (n = 0; n < VOZES; n++)
                if (vz[n].canal == i)
                    vz[n].velha = 1;
            pt[parte].canal = (int8_t)i;
            return;
        }
    for (;;) {                                             /* caudas demais: a mais velha sai em ~5 ms, sem estalo */
        int velha = -1;
        for (i = n = 0; i < CANAIS; i++)
            if (cn[i].ativo && cn[i].parte < 0 && soando_no(i)) {
                n++;
                if (velha < 0 || cn[i].ordem < cn[velha].ordem)
                    velha = i;
            }
        if (n <= CAUDAS)
            break;
        fila_larga(velha);
        for (i = 0; i < VOZES; i++)
            if (vz[i].canal == velha)
                voz_solta(i, V_CORTADA);
    }
    for (i = 0; i < CANAIS; i++) {
        if (!cn[i].ativo) {
            livre = i;
            break;
        }
        if (cn[i].parte < 0 && (n = vivas_no(i) + cn[i].nafila) < menor) {
            menor = n;
            menos = i;
        }
    }
    if (livre < 0) {                                       /* tres cenas trocadas no mesmo instante: a que tem menos vozes */
        livre = menos;
        fila_larga(livre);
        for (i = 0; i < VOZES; i++)
            if (vz[i].estado != V_LIVRE && vz[i].canal == livre)
                vz[i].estado = V_LIVRE;
        for (i = 0; i < PARCIAIS; i++)
            if (pc[i].voz >= 0 && vz[pc[i].voz].estado == V_LIVRE)
                pc[i].voz = -1;
    }
    canal_abre(livre, parte, timbre);
    pt[parte].canal = (int8_t)livre;
}

/* ================================================================ controles */
int mt_timbres(void) { return MT_TIMBRES; }
const char *mt_nome(int t) { return t >= 0 && t < MT_TIMBRES ? nomes[t] : ""; }
void mt_nivel(int p, float v) { if (p >= 0 && p < MT_PARTES) pt[p].nivel = m_lim(v, 0.0f, 1.0f); }
void mt_oitava(int p, int o) { if (p >= 0 && p < MT_PARTES) pt[p].oitava = (int8_t)(o < -3 ? -3 : o > 3 ? 3 : o); }
void mt_brilho(int p, float v) { if (p >= 0 && p < MT_PARTES) pt[p].brilho = m_lim(v, 0.0f, 1.0f); }
void mt_reverb(int p, float v) { if (p >= 0 && p < MT_PARTES) pt[p].reverb = m_lim(v, 0.0f, 1.0f); }
void mt_ataque(int p, float v) { if (p >= 0 && p < MT_PARTES) pt[p].ata = m_exp2(6.0f * (m_lim(v, 0.0f, 1.0f) - 0.5f)); }
void mt_solta(int p, float v) { if (p >= 0 && p < MT_PARTES) pt[p].sol = m_exp2(6.0f * (m_lim(v, 0.0f, 1.0f) - 0.5f)); }
void mt_origem(int p, int q) { if (p >= 0 && p < MT_PARTES) pt[p].origem = (uint8_t)(q & MT_DE_AMBAS); }
void mt_curva(int p, int c) { if (p >= 0 && p < MT_PARTES) pt[p].curva = (uint8_t)(c < 0 || c >= MT_CURVAS ? MT_CURVA_IGUAL : c); }
void mt_tom(int s) { gm.tom = s < -24 ? -24 : s > 24 ? 24 : s; }
void mt_bend(float s)
{
    if (!(s > -24.0f))                                     /* tambem o que nao e numero */
        s = -24.0f;
    if (s != gm.semitons)
        gm.bend = m_razao(m_lim(gm.semitons = s, -24.0f, 24.0f));
}
void mt_mod(float v) { gm.mod = m_lim(v, 0.0f, 1.0f); }

void mt_eq(float grave, float medio, float agudo)
{
    float v[3];
    int i;
    v[0] = m_lim(grave, -15.0f, 15.0f);
    v[1] = m_lim(medio, -15.0f, 15.0f);
    v[2] = m_lim(agudo, -15.0f, 15.0f);
    for (i = 0; i < 3; i++) {
        /* uma vez ligada, a banda fica (em 0 dB e transparente): nada salta */
        gm.eq[i] = (uint8_t)(gm.eq[i] || m_abs(v[i]) > 0.05f);
        biq_faz(&gm.keq[i], i == 0 ? EQ_GRAVE : i == 1 ? EQ_SINO : EQ_AGUDO, i == 0 ? 130.0f : i == 1 ? 850.0f : 4200.0f,
                i == 1 ? 0.7f : 0.71f, v[i]);
    }
}

void mt_dupla(int (*roda)(void (*f)(uint32_t), uint32_t arg), int (*espera)(void))
{
    gm.roda = roda && espera ? roda : 0;
    gm.espera = espera;
}

int mt_vozes(void)
{
    int i, n = 0;
    for (i = 0; i < VOZES; i++)
        n += vz[i].estado != V_LIVRE;
    return n;
}

static void tudo_zera(void)                                /* silencio, sem mexer nos ajustes */
{
    int i;
    memset(vz, 0, sizeof vz);
    nfila = 0;
    gm.folego = 3 * PARTOS;
    par_topo = 0;
    memset(&lm, 0, sizeof lm);
    lm.g = lm.precisa = 1.0f;
    for (i = 0; i < PARCIAIS; i++)
        pc[i].voz = -1;
    memset(rv.mem, 0, sizeof rv.mem);
    memset(rv.pre, 0, sizeof rv.pre);
    memset(rv.bax, 0, sizeof rv.bax);
    memset(rv.ent, 0, sizeof rv.ent);
    memset(rv.corte, 0, sizeof rv.corte);
    rv.ult[0] = rv.ult[1] = rv.energia = 0.0f;
    rv.parado = 1;
    rv.limpa = 0;
    memset(gm.seq, 0, sizeof gm.seq);
    gm.pedal[0] = gm.pedal[1] = 0;
    for (i = 0; i < CANAIS; i++)
        cn[i].ativo = 0;
    for (i = 0; i < MT_PARTES; i++)
        if (pt[i].timbre >= 0) {
            pt[i].canal = (int8_t)i;
            canal_abre(i, i, pt[i].timbre);
        } else
            pt[i].canal = -1;
}

void mt_silencio(void) { gm.calar = 1; }

/* um bloco quase estourou. Se nele nasceram vozes, o caro foi o ataque: tirar quem ja soa nao ajudaria, entao so se espalham mais os
 * proximos ataques. Senao, e uma vez isolada (cache fria, por exemplo) nao corta nada; repetindo em 0,3 s, sai a voz mais fraca e o
 * orcamento encolhe. Volta ao normal em segundos */
void mt_alivia(void)
{
    uint32_t faz = gm.agora - gm.quando;
    if (gm.nasceram > 2) {
        gm.teto = gm.teto > 10 ? gm.teto - 2 : 8;
        return;
    }
    gm.quando = gm.agora;
    if (faz > 400u)
        return;
    if (mt_vozes() > 4) {
        conta_gente();
        rouba(-1, -1, 0);
    }
    gm.alivio = gm.alivio > 18 ? 20 : gm.alivio + 2;
}
#ifdef MT_CONTA
float mt_limite(void) { return lm.g; }                     /* testes: quanto o limitador deixa passar */
int mt_fila(void) { return nfila; }
int mt_presas(int p)                                       /* testes: notas presas ou no pedal que a camada ainda toca */
{
    int i, n = 0;
    for (i = 0; i < VOZES; i++)
        n += pt[p].canal >= 0 && vz[i].canal == pt[p].canal && (vz[i].estado == V_PRESA || vz[i].estado == V_PEDAL);
    return n;
}
int mt_conta_zera(void) { return C_ZERA_N; }
int mt_custo(void) { return gm.custo; }                    /* testes: o que o governador acha que gasta */
#endif

static const Tabelas tabelas = {senos, barra_ganho, roda_w, nota_hz, am_cod, am_peso, roda_fase, t_barra, RODAS};
typedef char seno_tem_4096[SENO_B == 12 ? 1 : -1];

void mt_inicia(const uint8_t *banco, uint32_t tamanho)
{
    int i;
    /* sem banco (ou com um que nao serve) o piano e os metais voltam a ser sintetizados */
    bc = banco && tamanho > 16u && ((const uint32_t *)(const void *)banco)[0] == 0x31544E53u ? banco : 0;
    if (bc)
        zonas_copia();
    m_semente = 0x37534E54u;
    memset(ruido_s, 0, sizeof ruido_s);
    memset(cn, 0, sizeof cn);
    memset(&gm, 0, sizeof gm);
    memset(&rv, 0, sizeof rv);
    mt_tabelas(&tabelas);
    rv_inicia();
    serra_inicia();
    for (i = 0; i < MT_PARTES; i++) {
        pt[i].timbre = pt[i].canal = -1;
        pt[i].oitava = 0;
        pt[i].nivel = 0.8f;
        pt[i].brilho = 0.5f;
        pt[i].reverb = 0.5f;
        pt[i].ata = pt[i].sol = 1.0f;
        pt[i].origem = MT_DE_AMBAS;
        pt[i].curva = MT_CURVA_IGUAL;
    }
    gm.bend = gm.benda = gm.folga = 1.0f;
    roda_bend = 0.0f;
    gm.pmax = 200;
    gm.pteto = PARCIAIS;
    gm.teto = PARTOS;
    gm.corte = 0.00001f;
    mt_eq(0.0f, 0.0f, 0.0f);
    biq_faz(&corpo[0], EQ_SINO, 480.0f, 1.3f, 3.5f);       /* ar da caixa */
    biq_faz(&corpo[1], EQ_SINO, 1150.0f, 1.6f, -3.0f);     /* o vale nasal */
    biq_faz(&corpo[2], EQ_SINO, 2900.0f, 1.1f, 5.0f);      /* o cavalete: brilho de arco */
    tudo_zera();
}

/* ================================================================ render */
/* o que as faixas so leem: valores de cada trecho, ruido, giro das rodas e a divisao */
static void prepara(int nt)
{
    static const float folga[MT_PARTES + 1] = {1.0f, 1.0f, 1.0f, 0.95f, 0.95f};
    int i, k, serras = 0, rodas = 0, carga[2], outros;
    float alvo = folga[partes_ligadas()];
    lote.n = nt;
    lote.agora = gm.agora;
    for (k = 0; k < nt; k++) {
        gm.agora++;
        if (gm.alivio && (gm.agora & 255u) == 0u)
            gm.alivio--;
        if (gm.teto < PARTOS && (gm.agora & 1023u) == 0u)
            gm.teto++;
        chega(&gm.moda, gm.mod, 0.02f);
        chega(&gm.folga, alvo, 0.01f);
        lote.moda[k] = gm.moda;
        lote.folga[k] = gm.folga;
    }
    if (nfila && !gm.calar) {
        uint32_t fim = gm.agora;
        gm.agora = lote.agora;
        gm.folego -= solos_nascem(gm.teto < gm.folego ? gm.teto : gm.folego);
        gm.agora = fim;
    }
    for (i = 0; i < CANAIS; i++)
        if (cn[i].ativo) {
            serras |= e_serra(cn[i].timbre) && gravado(cn[i].timbre) < 0;
            rodas |= cn[i].timbre == T_ORGAO;
        }
    if (serras)
        for (k = 0; k < nt; k++) {                         /* ruido escurecido acima de ~2,8 kHz, um por lado */
            n_ruido(ruido[k]);
            n_ruido(ruido_d[k]);
            n_svf(ruido[k], ruido_s[0], 0.8037f, 0.1632f, 0.2031f);
            n_svf(ruido_d[k], ruido_s[1], 0.8037f, 0.1632f, 0.2031f);
        }
    if (rodas && roda_bend != gm.bend)                     /* o motor das rodas: um so para todos os canais; o bend muda o giro */
        for (i = 0, roda_bend = gm.bend; i < RODAS; i++) {
            float w = m_lim(roda_w[i] * gm.bend, 0.0f, 0.45f);
            roda_inc[i] = (uint32_t)(w * 4294967296.0f);
            roda_c[i] = m_2cos(w * PI2);
        }
    for (i = 0; i < VOZES; i++)                            /* notas curtas que nasceram ja soltas */
        if (vz[i].adiada && vz[i].estado == V_PRESA && (int32_t)(lote.agora - vz[i].solta_em) >= 0) {
            if (cn[vz[i].canal].timbre == T_SOLO && solo_volta(i))
                ;                                          /* outra tecla continua presa: a voz volta para ela */
            else if (vz[i].adiada == 2 && gm.pedal[vz[i].origem])
                vz[i].estado = V_PEDAL;
            else
                voz_solta(i, V_SOLTA);
            vz[i].adiada = 0;
        }
    censo.vivas = reparte(censo.carga, -1, 0);
    gm.nasceram = 0;
    gm.folego = gm.folego + 6 > 3 * PARTOS ? 3 * PARTOS : gm.folego + 6;
    if (nfila && !gm.calar) {
        uint32_t fim = gm.agora;
        gm.agora = lote.agora;                             /* as notas nascem no comeco do lote */
        censo.repartiu = 0;
        par_nada = 0.0f;
        conta_gente();
        k = (gm.teto * nt + TRECHOS - 1) / TRECHOS;        /* um acorde inteiro tem folego; numa rajada sem fim, seis por bloco */
        gm.nasceram = partos_faz(k < gm.folego ? k : gm.folego);
        gm.folego -= gm.nasceram;
        gm.agora = fim;
    }
    carga[0] = censo.carga[0];
    carga[1] = censo.carga[1];
    lote.faixas = 1;
    fx[0].nv = fx[1].nv = 0;
    fx[0].nc = fx[1].nc = 0;
    for (i = 0; i < CANAIS; i++)
        if (cn[i].ativo) {
            Faixa *f = &fx[cn[i].faixa];
            f->canais[f->nc++] = (uint8_t)i;
            if (cn[i].faixa)
                lote.faixas = 2;
        }
    outros = 0;
    for (i = k = 0; i < VOZES; i++) {                      /* ~5 ms; muitas de uma vez saem em 2 ou 0,7 ms, sob o ataque das novas */
        int f = cn[vz[i].canal].faixa, t = cn[vz[i].canal].timbre;
        if (vz[i].estado == V_LIVRE)
            continue;
        k += vz[i].estado == V_CORTADA;
        fx[f].lista[fx[f].nv++] = (uint8_t)i;
        if (gravado(t) < 0 && (t == T_SINO || t == T_PIANO))
            outros += custo_voz(t, vz[i].magra);
    }
    gm.fim = k > 6 ? 0.0f : k > 3 ? 0.13f : 0.48f;
    /* os parciais ficam com o que sobra na faixa mais pesada (eles inclusive) */
    outros = (carga[1] > carga[0] ? carga[1] : carga[0]) - outros;
    gm.pmax = (orcamento() - outros - CUSTO_CANAL) / CUSTO_PARCIAL;
    gm.pmax = gm.pmax < 56 ? 56 : gm.pmax > 210 ? 210 : gm.pmax;
    gm.pteto = (orcamento() + (partes_ligadas() > 2 ? 0 : 300) - outros) / CUSTO_PARCIAL;
    gm.pteto = gm.pteto < 90 ? 90 : gm.pteto > PARCIAIS ? PARCIAIS : gm.pteto;
    if (partes_ligadas() > 2) {                            /* em camadas, os parciais mais fracos ficam por baixo dos outros */
        gm.pmax = gm.pmax > 90 ? 90 : gm.pmax;
        gm.pteto = gm.pteto > 110 ? 110 : gm.pteto;
    }
}

/* uma faixa inteira: vozes, orgao, parciais e canais de todos os trechos. Pode rodar no segundo nucleo */
static void faixa_faz(uint32_t qual)
{
    Faixa *f = &fx[qual];
    int i, j, k, l, n, q, parciais;
    f->custo = 0;
    for (k = 0; k < lote.n; k++) {
        f->k = k;
        f->agora = lote.agora + (uint32_t)k + 1u;
        f->moda = lote.moda[k];
        f->folga = lote.folga[k];
        n_piso(f->mist[0][k]);
        n_piso(f->mist[1][k]);
        memset(f->env[0][k], 0, sizeof f->env[0][k]);
        memset(f->env[1][k], 0, sizeof f->env[1][k]);
        for (j = parciais = 0; j < f->nc; j++) {
            i = f->canais[j];
            if (cn[i].ativo) {
                n_piso(cn[i].l);
                n_piso(cn[i].r);
                cn[i].som = 0;
                cn[i].sopro = 0.0f;
                parciais |= cn[i].grav < 0 && (cn[i].timbre == T_SINO || cn[i].timbre == T_PIANO);
            }
        }
        for (j = 0; j < f->nv; j++) {
            int t;
            i = f->lista[j];
            t = cn[vz[i].canal].timbre;
            if (vz[i].estado == V_LIVRE)
                continue;
            if (cn[vz[i].canal].grav >= 0)
                grav_quadro(f, i);
            else if (e_serra(t))
                serra_quadro(f, i);
            else if (t == T_ELETRICO)
                fm_quadro(f, i);
            else if (t == T_ORGAO)
                orgao_contatos(&vz[i], &cn[vz[i].canal]);
        }
        for (q = 0; q < f->nc; q++) {
            i = f->canais[q];
            if (cn[i].ativo && cn[i].timbre == T_ORGAO) {
                for (j = n = 0; j < f->nv && !n; j++)
                    n = vz[f->lista[j]].canal == i && vz[f->lista[j]].estado != V_LIVRE;
                for (l = 0; l < RODAS && !n; l++)
                    n = cn[i].roda[l] != 0.0f;
                if (n)
                    orgao_quadro(f, &cn[i], i);
            }
        }
        if (parciais)
            par_quadro(f);
        for (j = 0; j < f->nc; j++)
            if (cn[f->canais[j]].ativo)
                canal_quadro(f, f->canais[j]);
    }
}

static void lote_faz(int nt)
{
    int i, l, k, la = 0;
    if (gm.calar)
        nt = 1;
    prepara(nt);
    if (lote.faixas > 1)
        la = gm.roda(faixa_faz, 1u);
    faixa_faz(0);
    if (lote.faixas > 1 && (!la || gm.espera() != 0))
        faixa_faz(1);
    gm.benda = gm.bend;
    for (i = 0; i < RODAS; i++)
        roda_fase[i] += roda_inc[i] * (uint32_t)(QN * nt);
    gm.custo = CUSTO_FIXO + (fx[0].custo + (lote.faixas > 1 ? fx[1].custo : 0)) / nt;
    gm.tfila = gm.nfila = nt * QN;
    for (k = 0; k < nt; k++) {
        float *ml = fx[0].mist[0][k], *mr = fx[0].mist[1][k], *el = fx[0].env[0][k], *er = fx[0].env[1][k];
        int32_t *o = gm.fila + 2 * QN * k;
        if (lote.faixas > 1) {
            n_soma(ml, fx[1].mist[0][k], 1.0f, 0.0f);
            n_soma(mr, fx[1].mist[1][k], 1.0f, 0.0f);
            n_soma(el, fx[1].env[0][k], 1.0f, 0.0f);
            n_soma(er, fx[1].env[1][k], 1.0f, 0.0f);
        }
        rv_quadro(el, er, ml, mr);
        for (i = 0; i < 3; i++)
            if (gm.eq[i])
                for (l = 0; l < 2; l++)
                    n_biq(l ? mr : ml, &gm.keq[i], gm.seq[i][l]);
        if (gm.calar) {                                    /* panico: um trecho de rampa ate zero, depois limpa tudo */
            for (i = 0; i < QN; i++) {
                float g = 1.0f - (float)(i + 1) / (float)QN;
                lm.l[i] *= g;
                lm.r[i] *= g;
            }
            lm_quadro(o, ml, mr);
            tudo_zera();
            gm.calar = 0;
            return;
        }
        lm_quadro(o, ml, mr);
    }
}

void mt_render(int32_t *o, int quadros)
{
    while (quadros > 0) {
        int n;
        if (gm.nfila == 0) {
            n = (quadros + QN - 1) / QN;
            lote_faz(n > TRECHOS ? TRECHOS : n);
        }
        n = gm.nfila < quadros ? gm.nfila : quadros;
        memcpy(o, gm.fila + 2 * (gm.tfila - gm.nfila), (unsigned)n * 8u);
        o += 2 * n;
        gm.nfila -= n;
        quadros -= n;
    }
}

#ifndef __PI32V2__
#define MT_DENTRO
#include "partida.c"
#endif
