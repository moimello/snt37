# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 autores do SNT37
"""Custo do motor sem aparelho. Nucleos: soma dos ciclos de cada instrucao do laco no codigo gerado pelo clang da JieLi,
vezes as execucoes contadas no computador. Tabela medida num FM-1 e publicada em github.com/jvitkauskas/pi32v2-isa
(docs/LLVM.md e hw/fm1-2026-11-15-excprobe): inteiro 1, carga 2 (+1 de espera), escrita 2, float 2, divisao 4,
multiplicacao inteira 3, desvio tomado 8, carga ou escrita em par com float 0.
Controle (fora dos nucleos): instrucoes contadas pelo callgrind x CTRL. As falhas de cache ao ler amostras (32 B, ~540 ciclos) entram a parte."""
import os, re, subprocess, sys, tempfile
from pathlib import Path
from som_comum import *

CTRL, QN, MHZ = 1.8, 32, 320e6
TC = Path(sys.argv[1] if len(sys.argv) > 1 else os.environ.get("JIELI_TOOLCHAIN", "jieli-linux-toolchains"))
NOMES = "n_par2 n_parg n_roda n_serra2 n_svf n_svfsoma n_fm n_fm2 n_soma n_mistura n_ruido n_biq n_tap n_rotor n_borboleta n_rvle n_pico n_polo".split()
INDICE = dict(zip(NOMES, range(18)))
NOMES += ["n_decod", "n_interp", "n_corpo"]; INDICE.update(n_decod=20, n_interp=21, n_corpo=22); NOMES.append("n_svfdois"); INDICE["n_svfdois"] = 26; NOMES += ["n_rvreto", "n_rvpoe", "n_meio"]; INDICE.update(n_rvreto=27, n_rvpoe=28, n_meio=29); NOMES.append("n_fmjunta"); INDICE["n_fmjunta"] = 30
VOLTAS = dict(n_par2=8, n_parg=8, n_serra2=8, n_svf=16, n_svfsoma=16, n_biq=16, n_tap=8, n_mistura=16, n_roda=16, n_soma=16, n_borboleta=8, n_rvle=16, n_passa=16, n_decod=1, n_interp=8, n_corpo=16, n_svfdois=16, n_fm=16, n_rvreto=4, n_rvpoe=4, n_meio=16, n_fmjunta=16)

def compila():
    d = Path(tempfile.mkdtemp())
    r = subprocess.run([str(TC / "pi32v2/bin/clang"), "-target", "pi32v2", "-mcpu=r3", "-mfprev1", "-ffp-contract=off", "-O2",
                    "-integrated-as", "-fno-builtin", "-ffunction-sections", "-std=gnu99", "-Wall", "-Wdouble-promotion",
                    f"-I{TC}/pi32v2/include", "-c", str(RAIZ / "motor/motor.c"), "-o", str(d / "m.o")], check=True, capture_output=True, text=True)
    print("avisos do clang da JieLi:", r.stderr.strip() or "nenhum")
    print(subprocess.run(["size", str(d / "m.o")], capture_output=True, text=True).stdout)
    fora = subprocess.run([str(TC / "common/bin/objdump"), "-t", "-mcpu=r3", str(d / "m.o")], capture_output=True, text=True).stdout
    print("simbolos de fora:", sorted({l.split()[-1] for l in fora.splitlines() if "*UND*" in l and l.split()[-1][0] in "m_"}))
    return subprocess.run([str(TC / "common/bin/objdump"), "-d", "-mcpu=r3", str(d / "m.o")], capture_output=True, text=True).stdout

def ciclo(t, par):
    if "(f)" in t or "tof(" in t or "ftoi" in t:
        c = 4 if " / " in t else 2
    elif re.search(r"goto|call", t): c = 1 if "goto" in t and "ifs" in t else 8
    elif re.match(r"\s*(if|\})", t): c = 2 if "if" in t else 0
    elif re.search(r"= *(d|h|b)?\[|= \{?.*\[r.*\+\]", t) and "[" in t.split("=", 1)[1]: c = 3
    elif t.strip().startswith(("[", "h[", "b[", "d[")): c = 2
    elif re.search(r"r\d+ \* ", t): c = 3
    else: c = 1
    return 0 if par and c <= 3 else c

def lacos(dis):
    fn, cur = {}, None
    for l in dis.splitlines():
        if re.match(r"^\w+:$", l): cur = fn.setdefault(l[:-1], []); continue
        m = re.match(r"^\s+([0-9a-f]+):\s+(?:[0-9a-f]{2} )+\s*\t(.*)$", l)
        if m and cur is not None:
            par = bool(cur) and cur[-1][1].rstrip().endswith("#") and ("(f)" in cur[-1][1])
            cur.append((int(m[1], 16), m[2], ciclo(m[2], par)))
    r = {}
    for n in NOMES + ["n_saida", "n_passa"]:
        ins, maior = fn[n], 0
        tot = sum(c for *_, c in ins)
        for a, t, c in ins:
            m = re.search(r"goto -\d+ <\w+\+0x([0-9A-F]+)", t)
            if m:
                corpo = sum(k for x, _, k in ins if int(m[1], 16) <= x <= a) + 7
                if n == "n_serra2" and maior: continue         # o primeiro laco e o da amostra; os outros sao os saltos
                maior = max(maior, corpo)
        if n == "n_decod":                                 # so o caminho de quatro pontos por volta, o comum
            ini = min(int(m[1], 16) for _, t, _ in ins for m in [re.search(r"goto -\d+ <\w+\+0x([0-9A-F]+)", t)] if m)
            fim = max(int(m[1], 16) for x, t, _ in ins for m in [re.search(r"ifs? .*goto \d+ <\w+\+0x([0-9A-F]+)", t)] if m and x >= ini and x < ini + 60)
            maior = (sum(k for x, _, k in ins if ini <= x < fim) + 7) / 4; r[n] = (maior, 80); continue
        r[n] = (maior, tot - maior + 7)
    return r

def ciclos(n, L):
    laco, fixo = L[n]
    return laco * VOLTAS.get(n, QN) + fixo

HARN = r'''
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "motor.h"
int mt_custo(void);
extern unsigned long mt_conta[];
#define N 31
static int32_t b[256];
static unsigned long f1[N], ant[N], antf[N];
static int duplo;
__attribute__((noinline)) int segundo(void (*f)(uint32_t), uint32_t a) { int i; unsigned long c[N]; memcpy(c, mt_conta, sizeof c); f(a); for (i = 0; i < N; i++) f1[i] += mt_conta[i] - c[i]; return 1; }
static int espera(void) { return 0; }
/* notas banco pedal duplo timbres... ; pedal 0 sem, 1 sempre embaixo, 2 trocado a cada acorde */
int main(int c, char **v) {
  static const int ac[] = {48,55,60,64,67,72,76,79,84,88}, tr[] = {0, -3, 2, -5, 0, 4};
  static uint32_t bc[200000]; FILE *f = fopen(v[2], "rb"); unsigned nb = f ? (unsigned)fread(bc, 1, sizeof bc, f) : 0;
  int n = atoi(v[1]), ped = atoi(v[3]), i, k, j, vz = 0, gov = 0;
  duplo = atoi(v[4]);
  mt_inicia((const uint8_t *)bc, nb); mt_eq(2, -1, 2);
  if (duplo) mt_dupla(segundo, espera);
  for (i = 5; i < c; i++) { mt_parte(i - 5, atoi(v[i])); mt_nivel(i - 5, 0.6f); }
  mt_pedal(0, ped != 0);
  mt_render(b, 128);
  memset(f1, 0, sizeof f1); memcpy(ant, mt_conta, sizeof ant);
  for (k = 0; k < 6; k++) {
    if (ped == 2) mt_pedal(0, 0);
    for (i = 0; i < n; i++) mt_nota(0, ac[i] + tr[k], 100);
    for (i = 0; i < 344; i++) {
      if (ped == 2 && i == 20) mt_pedal(0, 1);
      mt_render(b, 128); gov += mt_custo(); if (mt_vozes() > vz) vz = mt_vozes();
      printf("B"); for (j = 0; j < N; j++) printf(" %lu", mt_conta[j] - ant[j]); for (j = 0; j < N; j++) printf(" %lu", f1[j] - antf[j]); puts("");
      memcpy(ant, mt_conta, sizeof ant); memcpy(antf, f1, sizeof antf);
    }
    for (i = 0; i < n; i++) mt_nota(0, ac[i] + tr[k], 0);
  }
  printf("V %d %d\n", vz, gov / 2064);
  return 0; }
'''

def controle(exe, args, so=None):
    # instrucoes fora dos nucleos e da impressao; so: apenas dentro desta funcao
    d = tempfile.mktemp(); s = subprocess.run(["valgrind", "--tool=callgrind", f"--callgrind-out-file={d}", *([f"--toggle-collect={so}"] if so else []), exe, *map(str, args)], capture_output=True, text=True).stdout
    a = subprocess.run(["callgrind_annotate", "--threshold=100", d], capture_output=True, text=True).stdout; fora = 0
    for l in a.splitlines():
        m = re.match(r"^\s*([\d,]+) \(\s*[\d.]+%\)\s+(\S+):(\S+) \[", l)
        if m and re.search(r"motor/", m[2]) and not re.match("n_|serra_salto|le_seno", m[3]): fora += int(m[1].replace(",", ""))
    return s, fora

def pesa(c, L):
    # ciclos por amostra de cada bloco, a partir das contagens (blocos x contadores)
    t = np.zeros(len(c))
    for nome, i in INDICE.items():
        if nome == "n_pico": t += c[:, i] / 2 * (ciclos("n_pico", L) + ciclos("n_saida", L))
        elif nome == "n_decod": t += c[:, 20] * L[nome][0] + c[:, 19] * L[nome][1]
        else: t += c[:, i] * ciclos(nome, L)
    return (t + c[:, 24] / 32 * 24 + c[:, 25] / 16 * 28 + c[:, 23] * 40 + c[:, 20] / 64 * 540) / 128

def cena(exe, L, n, ped, duplo, ts):
    args = (n, RAIZ / "motor/banco.bin", ped, duplo, *ts)
    s, fora = controle(exe, args)
    r = np.array([l.split()[1:] for l in s.splitlines() if l[0] == "B"], float); vz = s.splitlines()[-1].split()[1]; gov = int(s.splitlines()[-1].split()[2]); q = len(r) * 128
    tudo, um = pesa(r[:, :31], L), pesa(r[:, 31:], L); c = fora * CTRL / q
    if not duplo: return tudo.mean() + c, tudo.max() + c, vz, gov
    c1 = controle(exe, args, "segundo")[1] * CTRL / q
    m = np.maximum(tudo - um + c - c1, um + c1); return m.mean(), m.max(), vz

if __name__ == "__main__":
    L = lacos(compila())
    print("nucleo        ciclos/volta  ciclos/amostra")
    for n in L: print(f"{n:12} {L[n][0]:6.0f}      {L[n][0] if n == 'n_decod' else ciclos(n, L) / QN:7.1f}")
    d = Path(tempfile.mkdtemp()); (d / "h.c").write_text(HARN)
    subprocess.run(["gcc", "-O2", "-g", "-fno-tree-vectorize", "-DMT_CONTA", f"-I{RAIZ}/motor", str(d / "h.c"), str(RAIZ / "motor/motor.c"), "-o", str(d / "h")], check=True)
    pct = lambda v: 100 * v * FS / MHZ
    print("\n% de um nucleo a 320 MHz, ESTIMADO (media / pior bloco de 128)\ncamadas                          notas  pedal     um nucleo        dois nucleos (o mais carregado)   vozes")
    q4 = (PIANO, ELETRICO, ARCOS, PAD)
    cenas = [(ts, 8, 2) for ts in ((PIANO,), (ELETRICO,), (ORGAO,), (METAIS,), (ARCOS,), (PAD,), (SINO,), (PIANO, PAD), (PIANO, ARCOS), (ORGAO, METAIS))]
    cenas += [(q4[:3], 6, 2)] + [(q4, n, p) for n in (4, 6, 8) for p in (0, 2, 1)] + [((PIANO, METAIS, ARCOS, PAD), 6, 2), ((ORGAO, PIANO, METAIS, ARCOS), 6, 2), ((PIANO, SINO, ARCOS, PAD), 6, 2)]
    for ts, n, ped in cenas:
        a = cena(str(d / "h"), L, n, ped, 0, ts); b = cena(str(d / "h"), L, n, ped, 1, ts) if len(ts) > 1 else None
        print(f"{'+'.join(CURTO[t] for t in ts):32} {n:3}    {('sem', 'fixo', 'troca')[ped]:6} {pct(a[0]):5.0f}% /{pct(a[1]):4.0f}%   " + (f"{pct(b[0]):8.0f}% /{pct(b[1]):4.0f}%  " if b else " " * 23) + f"      {a[2]}" + (f" / {b[2]}" if b else "") + f"   governador {pct(a[3]):.0f}%", flush=True)
