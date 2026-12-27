/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 autores do SNT37 */
/* A copia do aparelho: a pagina le, por SysEx, a parte nao cifrada da flash (0x9D000 ate o fim: ajustes, calibracao de
 * fabrica em 0xC1000, dados unicos da unidade). SO LEITURA: daqui so se chama plat_flash_read; nao ha pedido que apague ou
 * grave, nem caminho de restauracao (testes/app_copia.c confere os dois lados: o que o arquivo chama e o que a flash ve).
 *
 *   pedido    F0 7D 53 4E op etiqueta e0 e1 e2 n0 n1 soma F7       endereco e tamanho em partes de 7 bits, a menor antes;
 *                                                                 soma: dos bytes de op ate n1, em 7 bits
 *   resposta  F0 7D 53 4E op+40h etiqueta situacao e0 e1 e2 n0 n1 [dados, e o CRC-32 deles, em 7 bits] F7
 *     op 1  quem e: protocolo, inicio e fim da faixa, bloco maximo, calibracao aceita, versao do app
 *     op 2  le n bytes (1 .. 128) do endereco
 *     op 3  CRC-32 de um setor de 4096 bytes, lido de novo da flash: a segunda passagem
 *   situacao  0 certo; 1 recusado; 2 ha som: pare de tocar; 3 a leitura falhou
 * Pedido quebrado nao tem resposta. So com a porta no computador, e so em silencio: cada leitura para as interrupcoes. */
#define COPIA_DE 0x9D000u
#define COPIA_ATE 0x100000u
#define COPIA_BLOCO 128u
#define COPIA_SETOR 4096u
#define COPIA_PEDIDO 11u                 /* bytes entre F0 e F7, contando 7D 53 4E */
enum { COPIA_QUEM = 1, COPIA_LE, COPIA_CONFERE };
enum { COPIA_CERTO, COPIA_RECUSADO, COPIA_SOM, COPIA_FALHOU };
static uint32_t copia_t;                 /* o ultimo pedido (0: nenhum): enquanto dura, o app nao grava nada */

static int copia_andando(void) { return copia_t && plat_ms() - copia_t < 3000u; }

static uint32_t copia_crc(uint32_t c, const uint8_t *p, uint32_t n)   /* CRC-32 (IEEE); comeca e acaba invertido fora daqui */
{
    uint32_t k;
    while (n--) {
        c ^= *p++;
        for (k = 0; k < 8u; k++)
            c = c >> 1 ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return c;
}

static void copia_responde(const uint8_t *q, uint32_t situacao, const uint8_t *d, uint32_t n)
{
    static uint8_t f[13u + ((COPIA_BLOCO + 4u) * 8u + 6u) / 7u];
    uint32_t i, k, m = 0, acc = 0, nb = 0, crc = ~copia_crc(0xFFFFFFFFu, d, n);
    f[m++] = 0xF0;
    for (i = 0; i < 3u; i++)
        f[m++] = q[i];
    f[m++] = (uint8_t)(q[3] | 0x40u);
    f[m++] = q[4];
    f[m++] = (uint8_t)situacao;
    for (i = 5; i < 10u; i++)
        f[m++] = q[i];
    for (i = 0; n && i < n + 4u; i++) {
        k = i < n ? d[i] : crc >> 8u * (i - n) & 255u;
        acc |= k << nb;
        for (nb += 8u; nb >= 7u; nb -= 7u, acc >>= 7)
            f[m++] = (uint8_t)(acc & 127u);
    }
    if (nb)
        f[m++] = (uint8_t)(acc & 127u);
    f[m++] = 0xF7;
    plat_sysex_send(f, m);
}

/* uma mensagem recebida, sem F0 e F7. 1: era nossa (certa ou quebrada, acaba aqui) */
int app_sysex(const uint8_t *q, uint32_t n)
{
    static uint8_t b[COPIA_BLOCO];
    uint32_t i, soma = 0, e, t, c;
    if (n < 3u || q[0] != 0x7Du || q[1] != 0x53u || q[2] != 0x4Eu)
        return 0;
    if (n != COPIA_PEDIDO || !plat_usb_computer())
        return 1;
    for (i = 3; i < 10u; i++)
        soma += q[i];
    if (q[10] != (soma & 127u))
        return 1;
    e = (uint32_t)q[5] | (uint32_t)q[6] << 7 | (uint32_t)q[7] << 14;
    t = (uint32_t)q[8] | (uint32_t)q[9] << 7;
    if (q[3] == COPIA_QUEM && !e && !t) {
        const char *v = APP_VERSION;
        b[0] = 1;                        /* a versao deste protocolo */
        for (i = 0; i < 4u; i++) {
            b[1u + i] = (uint8_t)(COPIA_DE >> 8u * i);
            b[5u + i] = (uint8_t)(COPIA_ATE >> 8u * i);
        }
        b[9] = COPIA_BLOCO;
        b[10] = (uint8_t)plat_calibration();
        for (i = 11; *v && i < 27u; i++)
            b[i] = (uint8_t)*v++;
        copia_t = plat_ms() | 1u;
        copia_responde(q, COPIA_CERTO, b, i);
        return 1;
    }
    if (!(q[3] == COPIA_LE && t >= 1u && t <= COPIA_BLOCO) && !(q[3] == COPIA_CONFERE && t == COPIA_SETOR && !(e % COPIA_SETOR))) {
        copia_responde(q, COPIA_RECUSADO, b, 0);
        return 1;
    }
    if (e < COPIA_DE || e >= COPIA_ATE || t > COPIA_ATE - e) {
        copia_responde(q, COPIA_RECUSADO, b, 0);
        return 1;
    }
    copia_t = plat_ms() | 1u;
    if (!silencio_ms(300u)) {
        copia_responde(q, COPIA_SOM, b, 0);
        return 1;
    }
    if (q[3] == COPIA_LE) {
        i = plat_flash_read(e, b, t) == 0;
        copia_responde(q, i ? COPIA_CERTO : COPIA_FALHOU, b, i ? t : 0u);
        return 1;
    }
    for (c = 0xFFFFFFFFu, i = 0; i < t; i += COPIA_BLOCO) {
        if (plat_flash_read(e + i, b, COPIA_BLOCO) != 0) {
            copia_responde(q, COPIA_FALHOU, b, 0);
            return 1;
        }
        c = copia_crc(c, b, COPIA_BLOCO);
    }
    c = ~c;
    for (i = 0; i < 4u; i++)
        b[i] = (uint8_t)(c >> 8u * i);
    copia_responde(q, COPIA_CERTO, b, 4);
    return 1;
}
