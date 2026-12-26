#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 autores do SNT37
"""O banco de timbres (motor/banco.bin) como vetor constante, que fica e e lido na flash.

  gera_banco.py BANCO.bin SAIDA.h        (sem o arquivo: um banco vazio, para o motor provisorio)"""
import sys
from pathlib import Path

orig, saida = Path(sys.argv[1]), Path(sys.argv[2])
d = orig.read_bytes() if orig.exists() else b""
n = len(d)
d += bytes(-len(d) % 4) or b""
w = [str(int.from_bytes(d[i:i + 4], "little")) + "u" for i in range(0, len(d), 4)] or ["0u"]
saida.write_text(f"/* gerado de {orig.name}: {n} B */\n#define BANCO_TAMANHO {n}u\n"
                 f"static const uint32_t BANCO[{len(w)}] = {{\n" + ",\n".join(",".join(w[i:i + 16]) for i in range(0, len(w), 16)) + "};\n")
print(f"banco de timbres: {n} B")
