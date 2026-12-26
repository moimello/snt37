#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 autores do SNT37
"""Junta a pagina de instalacao em site/publicar/ (pronta para um servidor de arquivos com https, como o GitHub Pages).

  python3 site/monta.py        depois de ./compilar.sh

Faz tambem site/instalar-snt37.html: a mesma pagina num arquivo so, com o pacote dentro, que abre direto do disco no
Chrome ou no Edge, sem servidor.

Recusa um pacote que nao seja do SMK-37 Pro, sem o gravador da base ou feito com o motor provisorio."""
import base64
import hashlib
import html
import json
import re
import shutil
import sys
from pathlib import Path

SITE = Path(__file__).resolve().parent
RAIZ = SITE.parent
SAI = SITE / "publicar"
FONTES = ("BarlowSemiCondensed-Medium.ttf", "BarlowSemiCondensed-Bold.ttf", "Barlow-OFL.txt")


def identidade(b):
    """um byte de marca depois de cada um dos 20 primeiros blocos de 0x2F (base/tools/fm1pkg_make.py, ufw)"""
    return "".join(chr((m - i - 1) & 0xFF) for i in range(20) if (m := b[i * 0x30 + 0x2F]) != 0x7D)


def arquivo_unico(meta, pacote):
    """junta letras, modulos e pacote no html; cada modulo vira uma funcao, para os nomes de um nao baterem nos do outro"""
    b64 = lambda b: base64.b64encode(b).decode()
    pag = (SAI / "index.html").read_text(encoding="utf-8")
    for f in FONTES[:2]:
        assert f"url({f})" in pag
        pag = pag.replace(f"url({f})", f"url(data:font/ttf;base64,{b64((SAI / f).read_bytes())})")
    js = ""
    for f in ("fm1ota.js", "fm1pkg.js", "decide.js"):
        s = (SAI / f).read_text(encoding="utf-8")
        assert not re.search(r"^import ", s, re.M), f
        nomes = re.findall(r"^export (?:async )?(?:function|class|const) (\w+)", s, re.M)
        s = re.sub(r"^export ", "", s, flags=re.M)
        assert nomes and not re.search(r"^export", s, re.M), f
        js += f"// ---- {f}\nconst {{ {', '.join(nomes)} }} = (() => {{\n{s}\nreturn {{ {', '.join(nomes)} }};\n}})();\n"
    js += "// ---- instala.js\n" + re.sub(r"^import .*\n", "", (SAI / "instala.js").read_text(encoding="utf-8"), flags=re.M)
    assert "</script" not in js.lower()
    marca = '<script type="module" src="instala.js"></script>'
    assert pag.count(marca) == 1
    pag = pag.replace(marca, f'<script type="text/plain" id="pacote-junto" data-meta="{html.escape(json.dumps(meta), quote=True)}">'
                             f'{b64(pacote)}</script>\n<script type="module">\n{js}</script>')
    (SITE / "instalar-snt37.html").write_text(pag, encoding="utf-8")


def main():
    p = RAIZ / "app/build/smk37/snt37-smk37.fwsc"
    if not p.exists():
        sys.exit("falta o pacote: ./compilar.sh")
    b = p.read_bytes()
    prod = identidade(b)
    if not re.fullmatch(r"SMK-37 Pro_3701\d\d", prod):
        sys.exit(f"identidade inesperada: {prod!r}")
    if b"FELUCCA-LOADER-1" not in b:
        sys.exit("o pacote nao tem o gravador da base")
    if (RAIZ / "app/som").resolve().name == "provisorio" and "--teste" not in sys.argv:
        sys.exit("este pacote foi feito com o motor provisorio: nao e para publicar (--teste para testar assim mesmo)")
    v = re.search(r'#define APP_VERSION "([^"]+)"', (RAIZ / "app/app.h").read_text()).group(1)
    shutil.rmtree(SAI, ignore_errors=True)
    SAI.mkdir()
    for f in ("index.html", "instala.js", "decide.js"):
        shutil.copy(SITE / f, SAI / f)
    for f in ("fm1ota.js", "fm1pkg.js"):
        shutil.copy(RAIZ / "base/web" / f, SAI / f)
    for f in FONTES:
        shutil.copy(RAIZ / "base/assets/fonts" / f, SAI / f)
    nome = f"snt37-{v}.fwsc"
    (SAI / nome).write_bytes(b)
    meta = {"versao": v, "produto": prod, "arquivo": nome, "sha256": hashlib.sha256(b).hexdigest()}
    (SAI / "pacote.json").write_text(json.dumps(meta, indent=1) + "\n")
    arquivo_unico(meta, b)
    (SAI / ".nojekyll").write_text("")
    print(f"site/publicar: SNT37 {v}, {prod}, {len(b)} bytes")


if __name__ == "__main__":
    main()
