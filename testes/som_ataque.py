# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 autores do SNT37
"""O custo do ATAQUE: o pior bloco de 128 quadros quando muitas notas comecam juntas em quatro camadas. Falha acima de 85 % de um nucleo.
O modelo e o de som_custo.py, com o controle contado bloco a bloco (callgrind). Conferencia com o aparelho, motor da 0.3 antes da fila de
nascimentos: 5 notas x 4 sobre o pedal, modelo 102 %, medido 104 %; 8 notas x 4, modelo 126 %, medido 125 %.
Uso: JIELI_TOOLCHAIN=... python3 testes/som_ataque.py [--motor PASTA]   (outra versao do motor, para comparar)"""
import glob, os, re, shutil, subprocess, sys, tempfile
from pathlib import Path
OUTRO = Path(sys.argv[sys.argv.index("--motor") + 1]) if "--motor" in sys.argv else None
sys.argv = sys.argv[:1]
import som_custo as S
from som_custo import *

TETO = 85.
BLOCO = MHZ / FS * 128
COMB = [(PIANO, ELETRICO, ARCOS, PAD), (PIANO, METAIS, ARCOS, PAD), (ORGAO, PIANO, METAIS, ARCOS), (PIANO, SINO, ARCOS, PAD)]
nome = lambda ts: "+".join(CURTO[t] for t in ts)

def perfil(arq, nomes):
    """instrucoes do motor fora dos nucleos num arquivo do callgrind"""
    soma, fl, fn, pula = 0, "", "", False
    for l in open(arq):
        m = re.match(r"(fl|fi|fe|fn)=\((\d+)\)(?: (.*))?$", l)
        if m:
            k = ("fn" if m[1] == "fn" else "fl", m[2])
            if m[3]: nomes[k] = m[3]
            if m[1] == "fn": fn = nomes.get(k, "")
            else: fl = nomes.get(k, "")
        elif l.startswith("calls="): pula = True
        elif l[0].isdigit() or l[0] in "+-*":
            if pula: pula = False; continue
            if "/motor/" in fl and not re.match("n_|serra_salto|le_seno|le_perto", fn): soma += int(l.split()[-1])
    return soma

def corre(exe, L, banco, cen, n, velhas, ts, mede=True):
    d = Path(tempfile.mkdtemp()); args = [exe, str(banco), str(cen), str(n), str(velhas), *map(str, ts)]
    if mede: args = ["valgrind", "--tool=callgrind", "--instr-atstart=no", f"--callgrind-out-file={d}/o", *args]
    s = subprocess.run(args, capture_output=True, text=True).stdout.splitlines()
    r = np.array([l.split()[1:] for l in s if l[0] == "B"], float); c = pesa(r[:, :31], L) * 128
    if mede:
        nomes = {}; q = sorted(glob.glob(f"{d}/o.*"), key=lambda a: int(a.rsplit(".", 1)[1]))
        c = c + np.array([perfil(a, nomes) for a in q[:len(c)]]) * CTRL
    shutil.rmtree(d); return 100 * c[1:] / BLOCO, r[1:, 31], r[1:, 32], [int(v) for v in s[-1].split()[1:]]

if __name__ == "__main__":
    motor = OUTRO or RAIZ / "motor"; S.RAIZ = motor.parent if OUTRO else RAIZ
    if OUTRO:                                              # versoes antigas nao tem todos os nucleos
        tem = (motor / 'nucleos.h').read_text()
        for x in ['n_fmjunta']:
            if x not in tem: S.NOMES.remove(x); S.INDICE.pop(x)
    L = lacos(compila()); d = Path(tempfile.mkdtemp()); exe = str(d / "a"); ruins = 0
    subprocess.run(["gcc", "-O2", "-g", "-fno-tree-vectorize", "-DMT_CONTA", f"-I{motor}", str(RAIZ / "testes/som_ataque.c"), str(motor / "motor.c"), "-o", exe], check=True)
    banco = RAIZ / "motor/banco.bin"; geral = 0
    for ts in COMB:
        for velhas in (0, 1):
            v = [corre(exe, L, banco, 0, n, velhas, ts)[0] for n in (5, 8, 10)]; pior = max(x.max() for x in v); ruim = pior > TETO; ruins += ruim; geral = max(geral, pior)
            print("FALHA" if ruim else "ok   ", f"acorde {nome(ts)}, {'com o pedal cheio' if velhas else 'do silencio'}: pior bloco com 5, 8, 10 notas: " + ", ".join("%.0f%%" % x.max() for x in v) + "; regime %.0f%%" % v[2][-1], flush=True)
    for ts in COMB:
        c, vz, _, _ = corre(exe, L, banco, 1, 320, 1, ts); _, vz2, fila, fim = corre(exe, L, banco, 1, 3445, 1, ts, mede=False)
        ruim = c.max() > TETO or fila.max() > 60 or fim[0] or fim[1] > 12 or fim[2] > 8; ruins += ruim; geral = max(geral, c.max())
        print("FALHA" if ruim else "ok   ", f"rajada {nome(ts)}: pior bloco {c.max():.0f}% (media {c.mean():.0f}%); 10 s: fila ate {fila.max():.0f} notas, vozes ate {vz2.max():.0f}, espera ate {fim[1] * .7256:.1f} ms na principal e {fim[2] * .7256:.1f} nas outras, presas no fim {fim[0]}", flush=True)
    print("pior de todos: %.0f%%; %d falhas" % (geral, ruins)); sys.exit(bool(ruins))
