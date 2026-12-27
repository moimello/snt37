#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 autores do SNT37
"""As letras das telas do SNT37: Barlow Semi Condensed (SIL OFL 1.1, em base/assets/fonts) em mapas de 4 bits.

  gera_fontes.py SAIDA.h

Cada letra guarda so o retangulo que tem tinta (as grandes ficam ~40 % menores). O formato e lido por app/letras.c:
linhas de cima para baixo, dois pontos por byte, o da esquerda no meio byte alto.

As letras de 45 e de 33 pontos so tem os caracteres que o app escreve com elas: os nomes dos timbres (do motor) e, na de 45,
os titulos e valores dos avisos, lidos aqui do proprio codigo. Um texto novo entra sozinho; um caractere que nenhuma letra
desenha faz a compilacao falhar."""
import re
import sys
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

FONTES = Path(__file__).resolve().parents[2] / "base" / "assets" / "fonts"
ACENTOS = "ÀÁÂÃÇÉÊÍÓÔÕÚÜàáâãçéêíóôõúü"
LETRAS = "".join(map(chr, range(33, 127))) + "§ª°º·" + ACENTOS
SEM_RAROS = "".join(c for c in LETRAS if c not in '"$%&\'*<=>?@[\\]^_`{|}~§#;')
APP = Path(__file__).resolve().parents[1]
ESCAPES = {"n": "\n", '"': '"', "\\": "\\", "0": "\0"}


def cordas(c):
    """as cordas de um pedaco de C, sem os comentarios"""
    c = re.sub(r'("(?:[^"\\]|\\.)*")|/\*.*?\*/|//[^\n]*', lambda m: m.group(1) or " ", c, flags=re.S)
    achou = re.findall(r'"((?:[^"\\]|\\.)*)"', c)
    # so escapes simples e \\xNN (CP1252), que e como os nomes dos timbres podem vir
    return [re.sub(r"\\x([0-9a-fA-F]{2})|\\(.)", lambda m: chr(int(m.group(1), 16)) if m.group(1) else ESCAPES[m.group(2)], s) for s in achou]


def textos():
    """(nomes dos timbres, textos que podem sair na letra de 45, todos os textos do app)"""
    motor = "\n".join(p.read_text(encoding="utf-8") for p in sorted((APP / "som").glob("*.[ch]")))
    m = re.findall(r"\bnomes\s*\[[^=;]*=\s*\{(.*?)\}\s*;", motor, re.S)
    assert len(m) == 1, "nao achei a lista de nomes dos timbres no motor"
    nomes = cordas(m[0])
    assert len(nomes) == 8, nomes
    grandes, todos = ["SNT37", "desligado", "0123456789+-% dB"], []
    for f in ("controles.c", "porta.c", "tela.c", "app.c"):
        c = (APP / f).read_text(encoding="utf-8")
        c = re.sub(r"\n#ifdef PLAT_HOST\n.*?\n#e(?:ndif|lse)", "\n", c, flags=re.S)
        c = re.sub(r"\n#include[^\n]*", "", c)
        todos += cordas(c)
        for ch in re.findall(r"\b(?:aviso|mostra|mostra_num|mostra_cam)\(.*?;", c, re.S):
            grandes += cordas(ch)
        for t in re.findall(r"\bTIT\[.*?;", c, re.S):
            grandes += cordas(t)
    return nomes, nomes + grandes, nomes + todos


NOMES, GRANDES, TODOS = textos()
sem_espaco = lambda ts: "".join(sorted(set("".join(ts)) - set(" \n\0")))
falta = set(sem_espaco(TODOS)) - set(LETRAS)
if falta:
    sys.exit(f"gera_fontes.py: nenhuma letra desenha {sorted(falta)}")

TAMANHOS = [                                      # nome no C, arquivo, altura em pontos, letras
    ("LT_ENORME", "Bold", 76, "0123456789+-"),
    ("LT_GRANDE", "Bold", 45, sem_espaco(GRANDES)),
    ("LT_CAMADA", "Bold", 33, sem_espaco(NOMES)),
    ("LT_MEDIA", "SemiBold", 27, SEM_RAROS + "%?<>"),
    ("LT_LISTA", "SemiBold", 21, SEM_RAROS + "%"),
    ("LT_PEQUENA", "SemiBold", 19, LETRAS),
]


def main(saida):
    out = ["/* gerado por app/ferramentas/gera_fontes.py: Barlow Semi Condensed (SIL OFL 1.1) */"]
    soma = 0
    for nome, peso, pt, letras in TAMANHOS:
        f = ImageFont.truetype(str(FONTES / f"BarlowSemiCondensed-{peso}.ttf"), pt)
        alto, baixo = f.getmetrics()
        tabela, dados = [], bytearray()
        for c in sorted(set(letras), key=lambda c: ord(c)):
            assert ord(c) < 256
            im = Image.new("L", (pt * 2, alto + baixo), 0)
            ImageDraw.Draw(im).text((8, 0), c, font=f, fill=255, features=["tnum"])
            x0, y0, x1, y1 = im.getbbox() or (8, 0, 8, 0)
            px, w = im.crop((x0, y0, x1, y1)).tobytes(), x1 - x0
            tabela.append((ord(c), x0 - 8, y0, w, y1 - y0, round(f.getlength(c, features=["tnum"])), len(dados)))
            for y in range(y1 - y0):
                linha = [min(15, (v + 8) // 17) for v in px[y * w:(y + 1) * w]] + [0]
                dados += bytes(linha[i] << 4 | linha[i + 1] for i in range(0, w, 2))
        cap = ImageDraw.Draw(Image.new("L", (9, 9))).textbbox((0, 0), "H", font=f)
        out.append(f"static const uint8_t {nome}_D[{len(dados)}] = {{")
        out += ["    " + ",".join(map(str, dados[i:i + 32])) + "," for i in range(0, len(dados), 32)]
        out.append("};")
        out.append(f"static const letra_t {nome}_T[{len(tabela)}] = {{")
        out += ["    " + ", ".join("{%d,%d,%d,%d,%d,%d,%d}" % t for t in tabela[i:i + 6]) + "," for i in range(0, len(tabela), 6)]
        out.append("};")
        out.append(f"static const letras_t {nome} = {{{len(tabela)}, {round(f.getlength(' '))}, {cap[1]}, {cap[3] - cap[1]}, "
                   f"{nome}_T, {nome}_D}};")
        soma += len(dados) + 10 * len(tabela)
    Path(saida).write_text("\n".join(out) + "\n")
    print(f"letras do SNT37: {soma} B")


if __name__ == "__main__":
    main(sys.argv[1])
