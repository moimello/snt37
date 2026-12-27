// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 autores do SNT37
// F11: a volta ao original, ate onde da para ver sem o pacote da M-VAVE. O lado do SNT37 (base/bsp/chip/ota.c) recebe um pacote de
// mentira com a forma do oficial: as mesmas somas do gravador oficial, o mesmo tamanho, e o comeco da flash igual ou diferente do do aparelho.
// O que o gravador oficial faz depois disso, e o que o original faz com a memoria que encontra, so o aparelho mostra.
#define main ota_test_main
#include "../base/tests/ota_test.c"
#undef main
static void u16p(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void u32p(uint8_t *p, uint32_t v) { u16p(p, v), u16p(p + 2, v >> 16); }
static void acerta(uint8_t *p, uint32_t n, uint32_t livre, uint32_t quer)   // dois bytes em p[livre] fazem a soma dar "quer"
{
    uint32_t v;
    for (v = 0; v < 65536u; v++) {
        u16p(p + livre, v);
        if (ota_crc16(p, n, 0) == quer)
            return;
    }
    printf("nao achei\n");
    exit(1);
}
int main(void)
{
    enum { FL = 0x400, OTA = FL + 0x9D000 };
    uint8_t *h, *e, *o, antes[0x4000];
    uint32_t i;
    int bad = 0, rc;
    logical_len = OTA + OTA_LDR_LEN + 0x20u;
    h = logical = calloc(1, logical_len + 64);
    for (i = 0; i < 0x9D000; i++)
        h[FL + i] = (uint8_t)(i * 2654435761u >> 24);
    o = h + OTA;                                      // o gravador: cabecalho de fora, cabecalho de dentro, corpo
    u16p(o + 2, OTA_LDR_DCRC);
    u32p(o + 4, 0x20);
    u32p(o + 8, OTA_LDR_LEN);
    o[12] = 0x41;
    acerta(o + 2, 30, 28, OTA_LDR_HCRC);
    u16p(o, OTA_LDR_HCRC);
    u32p(o + 0x20 + 8, 0x01C0A800u);
    u16p(o + 0x20, ota_crc16(o + 0x22, 30, 0));
    acerta(o + 0x20, OTA_LDR_LEN, OTA_LDR_LEN - 2u, OTA_LDR_DCRC);
    u16p(h + 8, 2);                                   // cabecalho do pacote e as duas entradas
    e = h + 0x40;
    u32p(e + 8, FL), u32p(e + 12, 0x9D000);
    u16p(e + 0x50, 100), u32p(e + 0x58, OTA), u32p(e + 0x5C, OTA_LDR_LEN + 0x20u);
    ota_jl_enc(e, 0x50), ota_jl_enc(e + 0x50, 0x50);
    u16p(h + 2, ota_crc16(e, 0xA0, 0));
    u16p(h, ota_crc16(h + 2, 0x3E, 0));
    ota_jl_enc(h, 0x40);

    reset_dev();
    memset(nor + 0x9D000, 0x5A, T_AREA - 0x9D000);
    memset(nor + 0xC0000, 0xA5, 0x40000);
    memcpy(antes, nor, sizeof antes);
    rc = ota_session();
    bad += check("comeco igual: o pacote oficial e aceito", rc == 0 && committed);
    bad += check("o gravador oficial sobe com o nome que a M-VAVE espera", !memcmp(committed_parm + 8, "ota-SMK-37 Pro_016", 18) && !committed_parm[26]);
    bad += check("preparar so mexe na area de preparo", bad_erase == 0 && !memcmp(antes, nor, sizeof antes) && nor[0x9D000] == 0x5A &&
                 nor[T_AREA - 1u] == 0x5A && nor[0xC0000] == 0xA5 && nor[0xFFFFF] == 0xA5);
    reset_dev();
    nor[0x123] ^= 1;
    rc = ota_session();
    bad += check("comeco diferente: recusado, nada preparado", rc == -5 && !committed && area_erased());
    reset_dev();
    corrupt_at = h + OTA + 0x1000;
    rc = ota_session();
    bad += check("gravador estragado no caminho: recusado", rc != 0 && !committed && area_erased());
    return bad != 0;
}
