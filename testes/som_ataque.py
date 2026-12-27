# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 autores do SNT37
"""O custo do ATAQUE: o pior bloco de 128 quadros quando muitas notas comecam juntas em quatro camadas. Falha acima de 85 % de um nucleo.
Nucleos: como em som_custo.py. Controle: quantas vezes cada LINHA do motor rodou naquele bloco (gcov, sem otimizacao: nao depende do gcc nem
da maquina) vezes os ciclos dessa linha no codigo que o clang da JieLi gera, vezes AJUSTE.
AJUSTE foi achado com o aparelho, motor da 0.3: 5 notas x 4 sobre o pedal, pico medido de 104 %; 8 notas x 4, 125 %.
Uso: JIELI_TOOLCHAIN=... python3 testes/som_ataque.py [--motor PASTA] [--calibra]   (outra versao do motor, para comparar)"""
import json, gzip, os, re, shutil, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
OUTRO = Path(sys.argv[sys.argv.index("--motor") + 1]).resolve() if "--motor" in sys.argv else None
CALIBRA = "--calibra" in sys.argv
sys.argv = sys.argv[:1]
import som_custo as S
from som_custo import *

TETO, AJUSTE = 85., 0.42
BLOCO = MHZ / FS * 128
COMB = [(PIANO, ELETRICO, ARCOS, PAD), (PIANO, METAIS, ARCOS, PAD), (ORGAO, PIANO, METAIS, ARCOS), (PIANO, SINO, ARCOS, PAD)]
nome = lambda ts: "+".join(CURTO[t] for t in ts)
NUCLEO = re.compile(r"n_\w+$|serra_salto$|le_seno$|le_perto$")

def linhas_chip(motor):
    """(arquivo, linha) -> ciclos de uma passada, fora dos nucleos. Sem embutir funcoes: cada linha tem uma copia so"""
    d = Path(tempfile.mkdtemp())
    subprocess.run([str(S.TC / "pi32v2/bin/clang"), "-target", "pi32v2", "-mcpu=r3", "-mfprev1", "-ffp-contract=off", "-O2", "-g", "-fno-inline", "-fno-unroll-loops",
                    "-integrated-as", "-fno-builtin", "-std=gnu99", "-w", "-Dalways_inline=noinline", "-c", str(motor / "motor.c"), "-o", str(d / "g.o")], check=True)
    dis = subprocess.run([str(S.TC / "common/bin/objdump"), "-d", "-line-numbers", "-mcpu=r3", str(d / "g.o")], capture_output=True, text=True).stdout
    r, fn, onde, ant = {}, "", None, ""
    for l in dis.splitlines():
        if re.match(r"^\w+:$", l): fn, onde, ant = l[:-1], None, ""; continue
        m = re.match(r"^(/\S+):(\d+)$", l)
        if m: onde = (Path(m[1]).name, int(m[2])); continue
        m = re.match(r"^\s+([0-9a-f]+):\s+(?:[0-9a-f]{2} )+\s*\t(.*)$", l)
        if m and onde and not NUCLEO.match(fn):
            r[onde] = r.get(onde, 0) + S.ciclo(m[2], ant.rstrip().endswith("#") and "(f)" in ant); ant = m[2]
    return r

def controle(pasta, gcno, L):
    """ciclos de controle de um bloco"""
    shutil.copy(gcno, pasta / gcno.name)
    s = subprocess.run(["gcov", "-t", "--json-format", "motor.gcda"], cwd=pasta, capture_output=True).stdout
    t = 0.
    for f in json.loads(s)["files"]:
        a = Path(f["file"]).name
        for l in f["lines"]:
            if not NUCLEO.match(l.get("function_name", "")): t += l["count"] * L.get((a, l["line_number"]), 0)
    shutil.rmtree(pasta); return t

def corre(exe, L, LC, banco, cen, blocos, n, velhas, ts, mede=True):
    d = Path(tempfile.mkdtemp()); o = subprocess.run([exe, str(banco), str(d) if mede else "-", str(cen), str(blocos), str(n), str(velhas), *map(str, ts)], capture_output=True, text=True).stdout.splitlines()
    r = np.array([l.split()[1:] for l in o if l[0] == "B"], float); c = pesa(r[:, :31], L) * 128; k = np.zeros(len(c))
    if mede:
        g = Path(exe).parent / "motor.gcno"
        with ThreadPoolExecutor(os.cpu_count()) as ex: k = np.array(list(ex.map(lambda i: controle(d / str(i), g, LC), range(len(c)))))
        # o seno e o limite chamados de dentro dos nucleos ja estao nos nucleos
        k -= r[:, INDICE["n_roda"]] * 2 * SENO + r[:, INDICE["n_rotor"]] * QN * LIM
    shutil.rmtree(d); return 100 * c / BLOCO, 100 * k / BLOCO, r[:, 31], r[:, 32], [int(v) for v in o[-1].split()[1:]]

if __name__ == "__main__":
    motor = OUTRO or RAIZ / "motor"; S.RAIZ = motor.parent if OUTRO else RAIZ
    tem = (motor / "nucleos.h").read_text()
    if "n_fmjunta" not in tem: S.NOMES.remove("n_fmjunta"); S.INDICE.pop("n_fmjunta")
    L = lacos(compila()); LC = linhas_chip(motor)
    corpo = lambda f: sum(v for (a, l), v in LC.items() if a == "mat.h" and f[0] <= l <= f[1])
    mat = (motor / "mat.h").read_text().splitlines()
    def faixa(f): i = next(k for k, l in enumerate(mat) if re.search(rf"\b{f}\(", l) and "static" in l); j = i if mat[i].rstrip().endswith("}") else next(k for k in range(i, 999) if mat[k] == "}"); return i + 1, j + 1
    SENO, LIM = corpo(faixa("m_sen")), corpo(faixa("m_lim"))
    d = Path(tempfile.mkdtemp()); exe = str(d / "a")
    subprocess.run(["gcc", "-O0", "-g", "--coverage", "-ffp-contract=off", "-w", "-DMT_CONTA", "-c", str(motor / "motor.c"), "-o", str(d / "motor.o")], check=True)
    subprocess.run(["gcc", "-O1", "-w", f"-I{motor}", str(RAIZ / "testes/som_ataque.c"), str(d / "motor.o"), "--coverage", "-o", exe], check=True)
    banco = RAIZ / "motor/banco.bin"; geral = ruins = 0
    if CALIBRA:
        for n, real in ((5, 104), (8, 125)):
            c, k, *_ = corre(exe, L, LC, banco, 0, 3, n, 1, COMB[0]); i = (c + k).argmax(); print(f"{n} notas x 4 no pedal: nucleos {c[i]:.0f}% + controle {k[i]:.0f}%; medido {real}% -> ajuste {(real - c[i]) / k[i]:.2f}")
        sys.exit()
    for ts in COMB:
        for velhas in (0, 1):
            v = []
            for n in (5, 8, 10): c, k, *_ = corre(exe, L, LC, banco, 0, 8, n, velhas, ts); v.append(c + AJUSTE * k)
            pior = max(x.max() for x in v); ruim = pior > TETO; ruins += ruim; geral = max(geral, pior)
            print("FALHA" if ruim else "ok   ", f"acorde {nome(ts)}, {'com o pedal cheio' if velhas else 'do silencio'}: pior bloco com 5, 8, 10 notas: " + ", ".join("%.0f%%" % x.max() for x in v) + "; regime %.0f%%" % v[2][-1], flush=True)
    for ts in COMB:
        c, k, *_ = corre(exe, L, LC, banco, 1, 160, 0, 1, ts); c = c + AJUSTE * k; _, _, vz2, fila, fim = corre(exe, L, LC, banco, 1, 3445, 0, 1, ts, mede=False)
        ruim = c.max() > TETO or fila.max() > 60 or fim[0] or fim[1] > 16 or fim[2] > 8; ruins += ruim; geral = max(geral, c.max())
        print("FALHA" if ruim else "ok   ", f"rajada {nome(ts)}: pior bloco {c.max():.0f}% (media {c.mean():.0f}%); 10 s: fila ate {fila.max():.0f} notas, vozes ate {vz2.max():.0f}, espera ate {fim[1] * .7256:.1f} ms na principal e {fim[2] * .7256:.1f} nas outras, presas no fim {fim[0]}", flush=True)
    print("pior de todos: %.0f%%; %d falhas" % (geral, ruins)); sys.exit(bool(ruins))
