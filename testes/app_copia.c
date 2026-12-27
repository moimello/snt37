// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 autores do SNT37
// A copia do aparelho (app/copia.c) sobre o driver de flash de verdade da base (base/bsp/chip/fm1_flash.h), com um chip NOR
// simulado no barramento: conta cada comando que chega a ele. Nenhuma mensagem, certa, torta ou inventada, pode mandar
// outra coisa que nao seja leitura (0Bh), nem ler fora de 0x9D000..0xFFFFF.
// Com -DBIBLIOTECA: so a resposta a uma mensagem, para o teste da pagina (testes/site_testes.py) falar com este codigo.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ---- o chip e os registradores que o driver usa
static uint8_t nor[0x100000];
static uint32_t lidos_fora, comandos[256], reg[8];
static struct { int dentro, n, cmd; uint32_t end; } spi;
static uint8_t spi_troca(uint8_t tx)
{
    uint8_t r = 0xFF;
    if (spi.n == 0) {
        spi.cmd = tx;
        comandos[tx]++;
        spi.end = 0;
    } else if (spi.cmd == 0x0B) {
        if (spi.n <= 3)
            spi.end = spi.end << 8 | tx;
        else if (spi.n >= 5) {
            uint32_t a = spi.end + (uint32_t)spi.n - 5u;
            if (a < 0x9D000u || a >= 0x100000u)
                lidos_fora++;
            r = nor[a & 0xFFFFFu];
        }
    }
    spi.n++;
    return r;
}
// ---- o driver: as mesmas funcoes de leitura, apagar e gravar, com o barramento trocado
#define BOARD_SMK37 1
#include "fm1_flash_map.h"
static int apagou, gravou;
static void cs(int alto) { spi.n = 0; spi.dentro = !alto; }
#define fl_cs cs
static void fl_tx(uint8_t b) { (void)spi_troca(b); }
static uint8_t fl_rx(void) { return spi_troca(0xFF); }
static void fl_addr(uint32_t a) { fl_tx((uint8_t)(a >> 16)); fl_tx((uint8_t)(a >> 8)); fl_tx((uint8_t)a); }
typedef struct { int x; } fl_saved_t;
static int fl_enter(fl_saved_t *s) { (void)s; return 0; }
static void fl_exit(const fl_saved_t *s) { (void)s; }
#define RAMFN
#include "fl_read.h"                     /* fl_read_ram, tirada de fm1_flash.h por app_testes.py, sem mudar nada */
static int flash_ok = 1;
static int st_read(uint32_t off, void *dst, uint32_t n) { return fl_read_ram(off, dst, n); }
int plat_store_save(uint32_t o, const void *s, uint32_t n) { (void)o, (void)s, (void)n; return ++gravou; }
int plat_data_erase(uint32_t o) { (void)o; return ++apagou; }
int plat_data_write(uint32_t o, const void *s, uint32_t n) { (void)o, (void)s, (void)n; return ++gravou; }
#include "plat_read.h"                   /* FL_READ_OK e plat_flash_read, tirados de plat_fm1.c do mesmo jeito */

// ---- o app em volta
#define APP_VERSION "0.4"
static uint32_t relogio = 100000, som_ha = 100000;
static int computador = 1, calibrado = 1;
uint32_t plat_ms(void) { return relogio; }
int plat_usb_computer(void) { return computador; }
int plat_calibration(void) { return calibrado; }
static int silencio_ms(uint32_t ms) { return som_ha > ms; }
static uint8_t resposta[512];
static uint32_t resposta_n, respostas;
void plat_sysex_send(const uint8_t *f, uint32_t n)
{
    memcpy(resposta, f, n);
    resposta_n = n;
    respostas++;
}
#include "../app/copia.c"

#ifdef BIBLIOTECA
void lib_flash(const uint8_t *f) { memcpy(nor, f, sizeof nor); }
void lib_som(int ha) { som_ha = ha ? 0 : 100000; }
int lib_sysex(const uint8_t *q, int n, uint8_t *r)   // q: com F0 e F7
{
    resposta_n = 0;
    if (n < 2 || !app_sysex(q + 1, (uint32_t)n - 2u))
        return -1;
    memcpy(r, resposta, resposta_n);
    return (int)resposta_n;
}
int lib_escritas(void)
{
    int i, n = apagou + gravou + (int)lidos_fora;
    for (i = 0; i < 256; i++)
        n += i != 0x0B ? (int)comandos[i] : 0;
    return n;
}
#else
static int erros;
static void ve(const char *n, int certo)
{
    if (!certo) {
        printf("FALHOU %s\n", n);
        erros++;
    }
}
static uint32_t pede(uint32_t op, uint32_t e, uint32_t t)   // -> situacao, ou 99 sem resposta
{
    uint8_t q[11] = {0x7D, 0x53, 0x4E, (uint8_t)op, 5, e & 127, e >> 7 & 127, e >> 14 & 127, t & 127, t >> 7 & 127, 0};
    uint32_t i, s = 0;
    for (i = 3; i < 10; i++)
        s += q[i];
    q[10] = s & 127;
    respostas = 0;
    ve("a mensagem e nossa", app_sysex(q, sizeof q) == 1);
    if (!respostas)
        return 99;
    ve("a resposta repete o pedido", resposta[0] == 0xF0 && resposta[resposta_n - 1] == 0xF7 && resposta[4] == (op | 0x40) &&
       resposta[5] == 5 && !memcmp(resposta + 7, q + 5, 5));
    ve("cabe na fila da USB (64 pacotes de 3 bytes)", resposta_n <= 192);
    for (i = 1; i + 1 < resposta_n; i++)
        ve("so bytes de 7 bits", resposta[i] < 128);
    return resposta[6];
}
static uint32_t abre(uint8_t *d)         // desfaz os 7 bits; -> quantos bytes, com o CRC conferido (0: CRC errado)
{
    uint32_t i, n = 0, acc = 0, nb = 0, c;
    for (i = 12; i + 1 < resposta_n; i++) {
        acc |= (uint32_t)resposta[i] << nb;
        if ((nb += 7) >= 8)
            d[n++] = (uint8_t)acc, acc >>= 8, nb -= 8;
    }
    if (n < 5)
        return 0;
    c = ~copia_crc(0xFFFFFFFFu, d, n - 4);
    return c == (d[n - 4] | d[n - 3] << 8 | d[n - 2] << 16 | (uint32_t)d[n - 1] << 24) ? n - 4 : 0;
}
static uint32_t semente = 1;
static uint32_t sorte(void) { semente = semente * 1664525u + 1013904223u; return semente >> 8; }
int main(void)
{
    static uint8_t antes[sizeof nor];
    uint8_t d[300], q[300];
    uint32_t i, k, e, n;
    for (i = 0; i < sizeof nor; i++)
        nor[i] = (uint8_t)sorte();
    memcpy(antes, nor, sizeof nor);
    ve("CRC-32 conhecido", (uint32_t)~copia_crc(0xFFFFFFFFu, (const uint8_t *)"123456789", 9) == 0xCBF43926u);
    ve("quem e", pede(1, 0, 0) == 0 && abre(d) == 14 && d[0] == 1 && d[9] == 128 && d[10] == 1 && !memcmp(d + 11, "0.4", 3));
    for (e = 0x9D000; e < 0x100000; e += 128)     // a faixa inteira, byte a byte
        ve("leitura certa", pede(2, e, 128) == 0 && abre(d) == 128 && !memcmp(d, nor + e, 128));
    for (e = 0x9D000; e < 0x100000; e += 4096) {
        uint32_t c = ~copia_crc(0xFFFFFFFFu, nor + e, 4096);
        ve("CRC do setor", pede(3, e, 4096) == 0 && abre(d) == 4 && c == (d[0] | d[1] << 8 | d[2] << 16 | (uint32_t)d[3] << 24));
    }
    ve("ultimo byte", pede(2, 0xFFFFF, 1) == 0 && abre(d) == 1 && d[0] == nor[0xFFFFF]);
    {   // fora da faixa e tamanhos errados
        static const uint32_t R[][3] = {{2, 0x9CFFF, 1}, {2, 0x9CF80, 128}, {2, 0, 128}, {2, 0x4000, 16}, {2, 0xFFFFF, 2}, {2, 0xFFFC0, 128},
            {2, 0x100000, 1}, {2, 0x1FFFFF, 1}, {2, 0x9D000, 0}, {2, 0x9D000, 129}, {2, 0x9D000, 16383}, {3, 0x9C000, 4096}, {3, 0x9D001, 4096},
            {3, 0x9D000, 4095}, {3, 0x9D000, 0}, {3, 0x100000, 4096}, {3, 0xFF000, 8192}, {0, 0x9D000, 128}, {4, 0x9D000, 128}, {1, 1, 0}, {63, 0x9D000, 1}};
        uint32_t antes_cmd = comandos[0x0B];
        for (i = 0; i < sizeof R / sizeof R[0]; i++)
            if (pede(R[i][0], R[i][1], R[i][2]) != 1) {
                printf("FALHOU recusa %u: op %u %x+%u\n", i, R[i][0], R[i][1], R[i][2]);
                erros++;
            }
        ve("recusa nao chega a flash", comandos[0x0B] == antes_cmd);
    }
    ve("a plataforma tambem recusa", plat_flash_read(0x9CFFF, d, 2) && plat_flash_read(0, d, 1) && plat_flash_read(0xFFFFF, d, 2) &&
       plat_flash_read(0x9D000, d, 257) && plat_flash_read(0x9D000, d, 0) && plat_flash_read(0xFFFFFFFFu, d, 1) && plat_flash_read(0x9D000, d, 0xFFFFFFFFu));
    som_ha = 0;
    ve("com som, espera", pede(2, 0x9D000, 16) == 2 && pede(3, 0x9D000, 4096) == 2 && pede(1, 0, 0) == 0);
    som_ha = 100000;
    computador = 0;
    ve("com teclado na porta, calada", pede(2, 0x9D000, 16) == 99);
    computador = 1;
    // mensagens inventadas: soltas, com o nosso comeco, e certas com um ou mais bytes trocados, cortadas ou esticadas
    for (k = 0; k < 6000000u; k++) {
        n = sorte() % 24u;
        for (i = 0; i < n; i++)
            q[i] = (uint8_t)sorte() & (sorte() & 7u ? 127u : 255u);
        if (sorte() & 7u) {
            q[0] = 0x7D, q[1] = 0x53, q[2] = 0x4E, q[3] = (uint8_t)(sorte() % 6u);
            if (sorte() & 7u) {
                uint32_t s = 0;
                n = 11;
                if (sorte() & 1u)
                    q[7] = 32 + sorte() % 36u;   // perto da faixa: 0x80000 .. 0x110000
                for (i = 3; i < 10; i++)
                    s += q[i];
                q[10] = s & 127;
                if (!(sorte() & 7u))
                    q[sorte() % 11u] ^= 1u << sorte() % 8u;
                if (!(sorte() & 15u))
                    n = sorte() % 200u;
            }
        }
        som_ha = sorte() & 15u ? 100000 : 0;
        relogio += sorte() % 50u;
        (void)app_sysex(q, n);
    }
    for (i = 0; i < 256; i++)
        if (i != 0x0B && comandos[i]) {
            printf("FALHOU comando %02x chegou a flash %u vezes\n", i, comandos[i]);
            erros++;
        }
    ve("nada lido fora da faixa", !lidos_fora);
    ve("nenhuma chamada de apagar ou gravar", !apagou && !gravou);
    ve("a flash ficou igual", !memcmp(antes, nor, sizeof nor));
    if (!erros)
        printf("copia: certo (%u leituras, 6000000 mensagens inventadas)\n", comandos[0x0B]);
    return erros != 0;
}
#endif
