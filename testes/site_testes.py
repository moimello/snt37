#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 autores do SNT37
"""A pagina de instalacao num navegador de verdade, com um aparelho falso (site_aparelho.js) no lugar do MIDI.

  python3 site/monta.py [--teste] && python3 testes/site_testes.py        (precisa de playwright e do Chrome)"""
import base64
import functools
import http.server
import json
import struct
import sys
import threading
from pathlib import Path

from playwright.sync_api import sync_playwright

AQUI = Path(__file__).resolve().parent
PUB = AQUI.parent / "site/publicar"
SAIDA = AQUI / "saida"
meta = json.loads((PUB / "pacote.json").read_text())


def enc(d, k=0xFFFF):
    o = bytearray()
    for b in d:
        o.append(b ^ (k & 255))
        k = ((k << 1) ^ (0x1021 if k & 0x8000 else 0)) & 0xFFFF
    return bytes(o)


def flash_bin():
    """o flash.bin de dentro do pacote, lido aqui sem usar o codigo da pagina"""
    b = (PUB / meta["arquivo"]).read_bytes()
    img = b"".join(b[i * 48:i * 48 + 47] for i in range(20)) + b[960:]
    for i in range(struct.unpack_from("<H", enc(img[:64]), 8)[0]):
        e = enc(img[64 + i * 80:144 + i * 80])
        if struct.unpack_from("<H", e)[0] == 0:
            off, n = struct.unpack_from("<II", e, 8)
            return img[off:off + n]
    raise SystemExit("sem flash.bin")


class Mudo(http.server.SimpleHTTPRequestHandler):
    def log_message(self, *a):
        pass


def main():
    fb = flash_bin()
    srv = http.server.ThreadingHTTPServer(("127.0.0.1", 0), functools.partial(Mudo, directory=str(PUB)))
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    url = f"http://127.0.0.1:{srv.server_port}/"
    if "--unico" in sys.argv:                                  # a mesma prova no arquivo unico, aberto do disco
        url = (PUB.parent / "instalar-snt37.html").as_uri()
    falhas = []

    def confere(nome, cond, extra=""):
        print(f"  {'certo ' if cond else 'FALHOU'} {nome} {'' if cond else extra}")
        if not cond:
            falhas.append(nome)

    with sync_playwright() as pw:
        nav = pw.chromium.launch(executable_path="/usr/bin/google-chrome", args=["--no-sandbox"])

        def abre(ident, larg=1100, **cfg):
            pg = nav.new_page(viewport={"width": larg, "height": 900})
            pg.add_init_script("window.__cfg = " + json.dumps({"identidade": ident, "depois": meta["produto"], **cfg}))
            pg.add_init_script(path=str(AQUI / "site_aparelho.js"))
            pg.goto(url)
            pg.wait_for_function("!document.getElementById('conectar').disabled")
            return pg

        def titulo(pg):
            return pg.text_content("#v-titulo")

        def conecta(pg, espera):
            pg.click("#conectar")
            pg.wait_for_function("t => document.getElementById('v-titulo').textContent.startsWith(t)", arg=espera, timeout=30000)

        def aceita(pg):
            for c in pg.query_selector_all("#cuidados input"):
                c.check()

        def memoria(pg):
            """o que ficou na flash do aparelho falso contra o pacote, byte a byte"""
            f = base64.b64decode(pg.evaluate("btoa(Array.from({length: 256}, (_, i) => String.fromCharCode(...__ap.flash.subarray(i * 4096, i * 4096 + 4096))).join(''))"))
            a = base64.b64decode(pg.evaluate("btoa(Array.from({length: 256}, (_, i) => String.fromCharCode(...__ap.antes.subarray(i * 4096, i * 4096 + 4096))).join(''))"))
            return f, a

        def instalado(pg, nome):
            f, a = memoria(pg)
            dif = [i for i in range(0x4000, 0x9D000) if f[i] != fb[i]]
            confere(f"{nome}: a area do app e igual ao pacote, byte a byte ({0x9D000 - 0x4000} bytes)", not dif, f"{len(dif)} diferentes")
            confere(f"{nome}: cabeca, cenas, calibracao e recursos intactos",
                    f[:0x4000] == a[:0x4000] and f[0x9D000:0xBB000] == a[0x9D000:0xBB000] and f[0xC0000:] == a[0xC0000:]
                    and not pg.evaluate("__ap.fora.length"))
            confere(f"{nome}: a area de preparo ficou vazia", f[0xBB000:0xC0000] == b"\xff" * 0x5000)

        # 1. do original V016
        pg = abre("SMK-37 Pro_016")
        pg.screenshot(path=str(SAIDA / "site_1_inicio.png"), full_page=True)
        conecta(pg, "Original V016")
        confere("sem os cuidados marcados, nao instala", pg.is_disabled("#instalar"))
        aceita(pg)
        pg.screenshot(path=str(SAIDA / "site_2_conectado.png"))
        pg.click("#instalar")
        pg.wait_for_function("/^[5-9]\\d%/.test(document.getElementById('v-titulo').textContent)", timeout=120000)
        pg.screenshot(path=str(SAIDA / "site_3_gravando.png"))
        pg.wait_for_function("document.getElementById('v-titulo').textContent === 'Instalado'", timeout=120000)
        pg.screenshot(path=str(SAIDA / "site_4_instalado.png"))
        instalado(pg, "do V016")
        confere("os pedidos do gravador sao os que a barra espera", pg.evaluate("__ap.pedidos") in range(2480, 2540), str(pg.evaluate("__ap.pedidos")))
        # de novo, ja instalado: nada muda na flash
        conecta(pg, "Já instalado")
        pg.close()

        # por cima da 0.1, da 0.2 e da 0.3
        for ident, espera in (("SMK-37 Pro_370100", "SNT37 0.1"), ("SMK-37 Pro_370102", "SNT37 0.2"), ("SMK-37 Pro_370103", "SNT37 0.3")):
            pg = abre(ident)
            conecta(pg, espera)
            confere(f"{ident}: titulo exato, pronto para a 0.3.1", titulo(pg) == espera and "0.3.1" in pg.text_content("#v-texto"))
            confere(f"{ident}: diz que as cenas continuam", "continuam" in pg.text_content("#v-texto"))
            aceita(pg)
            pg.click("#instalar")
            pg.wait_for_function("document.getElementById('v-titulo').textContent === 'Instalado'", timeout=120000)
            instalado(pg, f"por cima da {espera[-3:]}")
            pg.close()

        # 2. o cabo sai no meio da gravacao; retomar
        pg = abre("SMK-37 Pro_016", cortaNo=1700)
        conecta(pg, "Original V016")
        aceita(pg)
        pg.click("#instalar")
        pg.wait_for_function("document.getElementById('v-titulo').textContent === 'Cabo solto'", timeout=120000)
        pg.screenshot(path=str(SAIDA / "site_5_cabo_solto.png"))
        f, _ = memoria(pg)
        confere("cabo solto: parou no meio da gravacao", f[0x4000:0x5000] == fb[0x4000:0x5000] and f[0x9C000:0x9D000] != fb[0x9C000:0x9D000])
        pg.evaluate("__religa()")
        conecta(pg, "Atualização pela metade")
        confere("retomar nao pede os cuidados de novo", pg.is_enabled("#instalar") and pg.text_content("#instalar") == "Retomar")
        pg.click("#instalar")
        pg.wait_for_function("document.getElementById('v-titulo').textContent === 'Instalado'", timeout=120000)
        instalado(pg, "retomado")
        pg.close()

        # 3. o cabo sai na primeira parte: nada foi gravado na area do app
        pg = abre("SMK-37 Pro_016", cortaNo=8)
        conecta(pg, "Original V016")
        aceita(pg)
        pg.click("#instalar")
        pg.wait_for_function("document.getElementById('v-titulo').textContent === 'Cabo solto'", timeout=60000)
        f, a = memoria(pg)
        confere("cabo solto na conferencia: o app antigo continua inteiro", f[:0xBB000] == a[:0xBB000])
        pg.close()

        # 4. quem nao pode receber
        for ident, espera in (("FM-1_015", "Outro modelo"), ("SMK-37 Elite_016", "Outro modelo"), ("MKE-P37_016", "Outro modelo"),
                              ("SMK-37 Pro_011", "Firmware antigo"), ("ota-FM-1_900", "Outro modelo"), ("ota-SMK-37 Elite_900", "Outro modelo")):
            pg = abre(ident)
            conecta(pg, espera)
            aceita(pg)
            confere(f"{ident}: recusado, sem comando de atualizacao", pg.is_hidden("#instalar") and pg.evaluate("__ap.atualizacoes + __ap.pedidos") == 0)
            pg.close()

        # 5. quem pode
        for ident, espera in (("SMK-37 Pro_017", "Original V017"), ("SMK-37 Pro_000", "Modo seguro"), ("SMK-37 Pro_480103", "Outro firmware"),
                              ("SMK-37 Pro_370199", "SNT37 mais novo"), ("ota-SMK-37 Pro_016", "Atualização pela metade")):
            pg = abre(ident)
            conecta(pg, espera)
            confere(f"{ident}: reconhecido", pg.is_visible("#instalar"))
            pg.close()

        # 6. pacote trocado no caminho
        pg = nav.new_page()
        pg.add_init_script("window.__cfg = {identidade: 'SMK-37 Pro_016'}")
        pg.add_init_script(path=str(AQUI / "site_aparelho.js"))
        ruim = bytearray((PUB / meta["arquivo"]).read_bytes())
        ruim[300000] ^= 1
        pg.route("**/*.fwsc", lambda r: r.fulfill(body=bytes(ruim)))
        if url.startswith("file:"):                            # aqui o pacote vai dentro: troca uma letra dele numa copia
            t = (PUB.parent / "instalar-snt37.html").read_text(encoding="utf-8")
            k = t.index('id="pacote-junto"') + 300000
            ruim = SAIDA / "unico_ruim.html"
            ruim.write_text(t[:k] + ("B" if t[k] == "A" else "A") + t[k + 1:], encoding="utf-8")
            pg.goto(ruim.as_uri())
        else:
            pg.goto(url)
        pg.wait_for_function("document.getElementById('v-titulo').textContent === 'Pacote ruim'")
        confere("um byte trocado no pacote: a pagina nao conecta", pg.is_disabled("#conectar"))
        pg.close()

        # 7. celular: a pagina cabe
        pg = abre("SMK-37 Pro_016", larg=390)
        confere("cabe em 390 px", pg.evaluate("document.documentElement.scrollWidth") <= 390)
        pg.screenshot(path=str(SAIDA / "site_6_estreito.png"), full_page=True)
        nav.close()
    print("pagina: tudo certo" if not falhas else f"pagina: {len(falhas)} falharam")
    return bool(falhas)


if __name__ == "__main__":
    sys.exit(main())
