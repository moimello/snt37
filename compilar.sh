#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 autores do SNT37
# Compila o SNT37 (docs/BUILD.md):
#   ./compilar.sh              o firmware do SMK-37 Pro: app/build/smk37/snt37-smk37.fwsc
#   ./compilar.sh --simulador  o simulador no computador: app/build/smk37/host/snt37-smk37_host
#   ... --provisorio           com o motor de som provisorio (app/provisorio), sem o de motor/
# JIELI_TOOLCHAIN: o compilador da JieLi para Linux; AC79_SDK: o SDK AC79 (tres arquivos dele entram no pacote).
set -e
cd "$(dirname "$0")"
alvo=""; som=../motor
for a in "$@"; do
    case "$a" in
        --simulador) alvo="--host" ;;
        --provisorio) som=provisorio ;;
        *) echo "compilar.sh: opcao desconhecida: $a" >&2; exit 2 ;;
    esac
done
[ "$som" = ../motor ] && [ ! -f motor/motor.c ] && { echo "aviso: motor/motor.c ainda nao existe; usando o provisorio"; som=provisorio; }
ln -sfn "$som" app/som
rm -rf app/build/smk37/o2 app/build/smk37/host/o2
BOARD=smk37 MODEL=pro exec "${PYTHON:-python3}" base/tools/build.py app $alvo
