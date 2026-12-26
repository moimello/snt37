#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 autores do SNT37
"""Faz motor/banco.bin: piano e metais gravados, em 4 bits por ponto, com ataque real e laco.

  python3 ferramentas/gera_banco_som.py PASTA_DAS_FONTES motor/banco.bin [--cordas]

PASTA_DAS_FONTES recebe clones parciais (so os arquivos usados), presos ao commit:
  sal/   https://github.com/sfzinstruments/SalamanderGrandPiano  Salamander Grand Piano V3, Alexander Holm, CC BY 3.0
  vsco/  https://github.com/sgossner/VSCO-2-CE                   VS Chamber Orchestra Community Edition, CC0 1.0
O SHA-256 de cada arquivo lido fica em ferramentas/fontes_som.txt; se mudar, a geracao para.
--cordas: em vez dos metais, violinos, violas e violoncelos (so para comparar; nao vai ao aparelho)."""
import ctypes, hashlib, struct, subprocess, sys, tempfile
from fractions import Fraction
from pathlib import Path
import numpy as np
from scipy.signal import resample_poly, find_peaks, firwin, lfilter

AQUI = Path(__file__).resolve().parent
FONTES = {"sal": ("https://github.com/sfzinstruments/SalamanderGrandPiano", "3382bf9496bba2486f5ab0de55a264d1dfc38404"),
          "vsco": ("https://github.com/sgossner/VSCO-2-CE", "52ceb8232052f43e60090dbdccc6eff7d0252ac2")}
LISTA = AQUI / "fontes_som.txt"
usados = {}

def busca(raiz, dep, arqs):
    d = raiz / dep; url, sha = FONTES[dep]
    if not d.exists():
        subprocess.run(["git", "clone", "-q", "--filter=blob:none", "--no-checkout", url, str(d)], check=True)
    falta = [a for a in arqs if not (d / a).exists()]
    if falta: subprocess.run(["git", "-C", str(d), "checkout", sha, "--", *falta], check=True, capture_output=True)

def le(raiz, dep, arq):
    f = raiz / dep / arq
    usados[f"{dep}/{arq}"] = hashlib.sha256(f.read_bytes()).hexdigest()
    p = subprocess.run(["ffprobe", "-v", "error", "-show_entries", "stream=sample_rate,channels", "-of", "csv=p=0", str(f)], capture_output=True, text=True).stdout.strip().split(",")
    r = subprocess.run(["ffmpeg", "-v", "error", "-i", str(f), "-f", "f32le", "-"], capture_output=True, check=True).stdout
    return np.frombuffer(r, "<f4").reshape(-1, int(p[1])).astype(float), int(p[0])

NOMES = {n: i for i, n in enumerate("C C# D D# E F F# G G# A A# B".split())}
hz = lambda n: 440 * 2 ** ((n - 69) / 12)

def taxa(x, de, para):
    f = Fraction(para / de).limit_denominator(2000)
    return resample_poly(x, f.numerator, f.denominator, window=("kaiser", 9.0)), de * f.numerator / f.denominator

def afinacao(x, fs, n, a, b):
    """cents reais da nota no trecho, pelo 1o ao 3o parcial"""
    s = x[int(a * fs):int(b * fs)]; F = abs(np.fft.rfft(s * np.blackman(len(s)), 1 << 19)); f = np.fft.rfftfreq(1 << 19, 1 / fs); r = []
    for h in (1, 2, 3):
        w = abs(f / (h * hz(n)) - 1) < .025; k = F * w; r.append((1200 * np.log2(f[k.argmax()] / (h * hz(n))), k.max()))
    r = np.array(r); return float((r[:, 0] * r[:, 1]).sum() / r[:, 1].sum())

def inicio(x, fs, lim=.02, antes=.002):
    i = int((abs(x) > lim * abs(x).max()).argmax()); return x[max(0, i - int(antes * fs)):]

sys.path.insert(0, str(AQUI.parent / "testes"))
from som_comum import lufs
def ouvido(x, fs, seg):
    """volume percebido (ITU-R BS.1770) do comeco da gravacao"""
    y, _ = taxa(x[:int(seg * fs)], fs, 44100); return lufs(np.stack([y, y], 1), porta=False)

# ------------------------------------------------------------------ piano
# nota gravada, taxa, ataque real (s), laco (s, arredondado a periodos)
PIANO = [("D#2", 39, 22050, 2.30, .50), ("A2", 45, 22050, 2.20, .50), ("D#3", 51, 22050, 2.05, .45), ("A3", 57, 22050, 1.95, .45), ("D#4", 63, 26460, 1.60, .40),
         ("A4", 69, 29400, 1.35, .33), ("D#5", 75, 29400, 1.15, .28), ("A5", 81, 29400, 1.05, .22), ("D#6", 87, 31500, .90, .18), ("A6", 93, 31500, .75, .15)]
def piano(raiz):
    zs = []
    for i, (nome, n, fs, ta, tl) in enumerate(PIANO):
        n0 = NOMES[nome[:-1]] + 12 * (int(nome[-1]) + 1); assert n0 == n
        x, fo = le(raiz, "sal", f"Samples/{nome}v13.flac")
        x = x[:, 0] if np.abs(x[:, 0]).sum() > np.abs(x[:, 1]).sum() else x[:, 1]     # um microfone so: a soma dos dois faz pente
        x = inicio(x[:int(9 * fo)], fo); y, fr = taxa(x, fo, fs)
        c = afinacao(y, fr, n, .15, 1.4); f0 = hz(n + c / 100)
        # analise no ponto do laco: parciais (frequencia, amplitude, fase em ta)
        A = int(ta * fr); W = int(min(.5, ta * .8) * fr) // 2; s = y[A - W:A + W]; jan = np.blackman(len(s)); N = 1 << 19
        F = np.fft.rfft(np.roll(np.pad(s * jan, (0, N - len(s))), -W)) * 2 / jan.sum(); f = np.fft.rfftfreq(N, 1 / fr); M = abs(F)
        pk, _ = find_peaks(M, height=M.max() * 10 ** (-66 / 20), distance=int(.25 * f0 / (fr / N)))
        # so parciais da nota: k f0 sqrt(1 + B k^2), com B medido
        B = 0.; ks = []
        for _ in range(3):
            ks = [(p, int(round(f[p] / f0 / np.sqrt(1 + B * (f[p] / f0) ** 2)))) for p in pk]
            v = [((f[p] / f0 / k) ** 2 - 1, k * k, M[p]) for p, k in ks if 3 <= k <= 14 and abs(f[p] / f0 / k / np.sqrt(1 + B * k * k) - 1) < .02]
            if len(v) > 2: B = float(np.median([a / b for a, b, _ in v]))
        L = int(round(round(tl * f0) * fr / f0)); T = L / fr; xf = int(.22 * fr); t = (np.arange(L + xf) - xf) / fr; syn = np.zeros(L + xf); np_ = 0
        for p, k in ks:
            if k < 1 or abs(f[p] / (k * f0 * np.sqrt(1 + B * k * k)) - 1) > .012: continue
            g = round(f[p] * T) / T; syn += M[p] * np.cos(2 * np.pi * g * t + np.angle(F[p])); np_ += 1
        # queda: do patamar no laco ate 2 s depois
        rm = lambda a: np.sqrt(np.mean(y[int(a * fr):int((a + .25) * fr)] ** 2)); q = max(.5, np.log(rm(ta) / max(rm(ta + 2.), 1e-7)) / 2.)
        e = np.exp(-q * t[:xf]); w = np.sin(np.linspace(0, np.pi / 2, xf)) ** 2
        z = np.concatenate([y[:A - xf], y[A - xf:A] * (1 - w) + syn[:xf] * e * w, syn[xf:]])
        zs.append(dict(x=z, fs=fr, nota=n + c / 100, laco=A, queda=q, ate=127 if i == len(PIANO) - 1 else n + 3 - 1 + 1 * 0 + 0, info=f"{np_} parciais no laco, B {B:.1e}, {c:+.0f} cents"))
    # fronteira a meio caminho entre as gravadas
    for a, b in zip(zs, zs[1:]): a["ate"] = int(np.floor((a["nota"] + b["nota"]) / 2))
    # volume: a gravacao varia ate 5 dB entre notas vizinhas; aqui o volume percebido segue uma curva lisa
    k = np.arange(len(zs)) / (len(zs) - 1)
    for z, alvo in zip(zs, -20 - 3.5 * k ** 1.3): z["db"] = alvo - ouvido(z["x"], z["fs"], .7)
    return zs

# ------------------------------------------------------------------ metais e cordas: naipes empilhados
TP = {53: "F2", 57: "A2", 60: "C3", 63: "D#3", 67: "G3", 70: "A#3", 74: "D4", 77: "F4", 81: "A4", 84: "C5"}
TV = dict(TP); TV[65] = "F3"
TB = {34: "A#0", 39: "D#1", 41: "F1", 46: "A#1", 50: "D2", 53: "F2", 60: "C3", 61: "C#3", 63: "D#3", 65: "F3"}
TR = {36: "C1", 39: "D#1", 43: "G1", 46: "A#1", 50: "D2", 53: "F2", 57: "A2", 60: "C3", 74: "D4", 77: "F4"}
TU = {34: "A#0", 39: "D#1", 41: "F1", 46: "A#1", 50: "D2", 53: "F2", 58: "A#2"}
TV_F = lambda s: f"Brass/Trumpet/susvib/Sum_SHTrumpet_susvib_{s}_v2_rr1.wav"
TP_F = lambda s: f"Brass/Trumpet/sus/Sum_SHTrumpet_sus_{s}_v3_rr1.wav"
TB_F = lambda s: f"Brass/Tenor Trombone/sus/tenortbn_sus_{s}_v{2 if s in ('A#0',) else 3}_1.wav"
TR_F = lambda s: f"Brass/F Horn/sus/MOHorn_sus_{s}_v{dict(C3=4, D2=4, D4=1, F4=1).get(s, 3)}_1.wav"
TU_F = lambda s: f"Brass/Tuba/sus/Tuba3_sus_{s}_v3_rr1_Mid.wav"
VC = {36: "C1", 40: "E1", 43: "G1", 47: "B1", 50: "D2", 53: "F2", 57: "A2", 60: "C3", 67: "G3"}
VA = {48: "C2", 52: "E2", 55: "G2", 59: "B2", 62: "D3", 65: "F3", 69: "A3", 72: "C4", 76: "E4", 79: "G4"}
VL = {55: "G2", 59: "B2", 62: "D3", 66: "F#3", 69: "A3", 72: "C4", 76: "E4", 79: "G4", 83: "B4", 86: "D5"}
VC_F = lambda s: f"Strings/Cello Section/susvib/susvib_{s}_v3_1.wav"
VA_F = lambda s: f"Strings/Viola Section/susvib/ViolaEns_susvib_{s}_v2_1.wav"
VL_F = lambda s: f"Strings/Violin Section/susVib/VlnEns_susVib_{s}_v2.wav"
# (nota, [(mapa, arquivo, distancia em semitons para escolher outra gravacao, cents, dB)])
def metais_plano():
    r = []
    for n in (38, 43, 48, 53, 58, 63, 68, 73, 78, 83):
        if n < 50: c = [(TB, TB_F, 0, 3, 0), (TB, TB_F, 5, -5, -3), (TU, TU_F, 0, 0, -5), (TR, TR_F, 0, 4, -6)]
        elif n < 60: c = [(TB, TB_F, 0, 3, 0), (TP, TP_F, 0, -4, -3), (TV, TV_F, 0, 5, -3), (TR, TR_F, 0, -2, -5)]
        elif n < 68: c = [(TV, TV_F, 0, 4, 0), (TP, TP_F, 0, -4, -1), (TB, TB_F, 0, 1, -1), (TR, TR_F, 0, -6, -7)]
        else: c = [(TV, TV_F, 0, 4, 0), (TP, TP_F, 0, -4, -1), (TV, TV_F, 3, -8, -4), (TB, TB_F, 0, 7, -6)] if n < 72 else [(TV, TV_F, 0, 4, 0), (TP, TP_F, 0, -4, -1), (TV, TV_F, 3, -8, -4)]
        r.append((n, c))
    return r
def cordas_plano():
    r = []
    for n in (38, 43, 48, 53, 58, 63, 68, 73, 78, 84):
        c = [(VC, VC_F, 0, 0, 0)] if n < 48 else [(VC, VC_F, 0, 3, -2), (VA, VA_F, 0, -3, 0)] if n < 57 else [(VL, VL_F, 0, 3, 0), (VA, VA_F, 0, -4, -2), (VC, VC_F, 0, 0, -6)] if n < 66 else [(VL, VL_F, 0, 3, 0), (VA, VA_F, 0, -4, -4)]
        r.append((n, c))
    return r
def naipe(raiz, plano, fs, ta, tl, xfs, tira):
    zs = []; base = fs
    for n, comp in plano:
        fs = 29400 if n >= 68 else base                     # os agudos precisam da banda
        soma = np.zeros(int((ta + tl + .1) * fs))
        for mapa, arq, outra, cents, db in comp:
            q = sorted(mapa, key=lambda k: abs(k - n + .1)); k = q[0] if not outra else [w for w in q if w != q[0]][0]
            x, fo = le(raiz, "vsco", arq(mapa[k])); x = x.mean(1); c = afinacao(x, fo, k, .4, 1.6)
            # muda o tom por reamostragem: a taxa de origem finge ser outra
            r = 2 ** ((n + cents / 100 - k - c / 100) / 12); x = inicio(x[:int(5 * fo)], fo, tira, .004); y, _ = taxa(x, fo * r, fs); y = y[:len(soma)]
            e = np.sqrt(np.mean(y[int(.1 * fs):int(.8 * fs)] ** 2)); soma[:len(y)] += y / e * 10 ** (db / 20)
        A = int(ta * fs); L = int(tl * fs); X = int(xfs * fs); y = soma
        # nivel constante no laco; o laco escolhe o comprimento em que a emenda mais se parece
        j = int(.12 * fs); env = np.sqrt(np.convolve(y ** 2, np.ones(j) / j, "same")); g = env[A] / np.maximum(env, env[A] * .2); m = np.clip((np.arange(len(y)) - (A - X)) / X, 0, 1); y = y * (g * m + 1 - m)
        def corr(l): a, b = y[A - X:A], y[A + l - X:A + l]; return (a * b).sum() / np.sqrt((a * a).sum() * (b * b).sum())
        L = max(range(int(L * .82), L), key=corr); c = corr(L); w = np.linspace(0, 1, X)
        gan = 1 / np.sqrt(w ** 2 + (1 - w) ** 2 + 2 * w * (1 - w) * max(0, c)); z = y[:A + L].copy(); z[-X:] = (z[-X:] * (1 - w) + y[A - X:A] * w) * gan
        zs.append(dict(x=z, fs=fs, nota=float(n), laco=A, queda=0., info=f"{len(comp)} gravacoes, emenda {c:.2f}"))
    for a, b in zip(zs, zs[1:]): a["ate"] = int(np.floor((a["nota"] + b["nota"]) / 2))
    zs[-1]["ate"] = 127
    for z in zs: z["db"] = -20 - ouvido(z["x"][int(.1 * z["fs"]):], z["fs"], .7)
    return zs

# ------------------------------------------------------------------ codificacao e arquivo
def compila():
    so = Path(tempfile.mkdtemp()) / "c.so"; subprocess.run(["gcc", "-O2", "-ffp-contract=off", "-shared", "-fPIC", str(AQUI / "codifica.c"), "-o", str(so)], check=True); return ctypes.CDLL(str(so))
def previsor(x):
    x = x / abs(x).max(); r = np.array([(x[:len(x) - k] * x[k:]).sum() for k in range(5)]); r[0] *= 1 + 1e-6
    R = np.array([[r[abs(i - j)] for j in range(4)] for i in range(4)]); a = np.linalg.solve(R, r[1:]); return (a * .995 ** np.arange(1, 5)).astype(np.float32)
def codifica(lib, z):
    """tenta alguns previsores e fica com o de menor erro"""
    x = z["x"]; pico = abs(x).max(); x = (x / pico * .9).astype(np.float32); melhor = None; n = len(x) + (len(x) & 1); x = np.pad(x, (0, n - len(x)), mode="wrap") if n != len(x) else x
    k = int(z["fs"] * .3)
    for a in (previsor(x[:k]), previsor(x[k:]), previsor(x), np.float32([1.8, -.82, 0, 0]), np.float32([.93, 0, 0, 0])):
        cod = np.zeros(n, np.uint8); est = np.zeros(5, np.float32); r = np.zeros(n, np.float32)
        P = lambda v: v.ctypes.data_as(ctypes.c_void_p); lib.codifica(P(x), n, P(a), ctypes.c_float(.002), z["laco"], P(cod), P(est), P(r))
        # erro medido em janelas de 20 ms, contra o proprio nivel: os trechos fracos contam igual
        w = int(.02 * z["fs"]); m = n // w * w; s = (x[:m].reshape(-1, w) ** 2).mean(1) + 1e-10; e = ((x - r)[:m].reshape(-1, w) ** 2).mean(1) + 1e-12; sn = float(np.mean(10 * np.log10(s / e)))
        if melhor is None or sn > melhor[0]: melhor = (sn, a, cod, est, r, float(np.min(10 * np.log10(s / e))))
    z.update(sn=melhor[0], pior=melhor[5], lpc=melhor[1], cod=melhor[2], est=melhor[3], n=n, ganho=pico / .9 * 10 ** (z["db"] / 20), passo0=.002); return z

# zona: 80 bytes; ver motor/amostras.h
ZONA = struct.Struct("<IIIfffff4f5fBBH4x")
def monta(lib, insts):
    cab = 8 + 8 * len(insts); nz = sum(len(i) for i in insts); dados = b""; zonas = b""; tab = b""; o = (cab + nz * ZONA.size + 15) & ~15; ini = 0
    for zs in insts:
        tab += struct.pack("<HHI", ini, len(zs), 0); ini += len(zs)
        for z in zs:
            codifica(lib, z); c = z["cod"]; b = (c[0::2] | (c[1::2] << 4)).tobytes(); b += bytes(-len(b) % 4)
            zonas += ZONA.pack(o + len(dados), z["n"], z["laco"], z["nota"], z["fs"], z["ganho"], z["queda"], z["passo0"], *z["lpc"], *z["est"], z["ate"], 0, 0); dados += b
            print(f"  nota {z['nota']:6.2f} ate {z['ate']:3}  {z['fs']:7.0f} Hz  {z['n'] / z['fs']:.2f} s (laco {(z['n'] - z['laco']) / z['fs']:.2f})  {len(b):6} B  sinal/erro {z['sn']:.0f} dB (pior {z['pior']:.0f})  queda {z['queda']:.1f}/s  {z['info']}")
    r = b"SNT1" + struct.pack("<I", len(insts)) + tab + zonas; return r + bytes(o - len(r)) + dados

if __name__ == "__main__":
    raiz, saida = Path(sys.argv[1]), Path(sys.argv[2]); cordas = "--cordas" in sys.argv; raiz.mkdir(exist_ok=True)
    busca(raiz, "sal", [f"Samples/{p[0]}v13.flac" for p in PIANO] + ["LICENSE", "README.md"])
    plano = cordas_plano() if cordas else metais_plano()
    busca(raiz, "vsco", ["LICENSE"] + sorted({arq(s) for _, c in plano for mapa, arq, *_ in c for s in mapa.values()}))
    lib = compila(); a = piano(raiz); b = naipe(raiz, plano, 22050, *((.30, 1.0, .30, .03) if cordas else (.22, 1.05, .22, .05)))
    d = monta(lib, [a, b]); saida.write_bytes(d); print(f"{saida}: {len(d)} B, SHA-256 {hashlib.sha256(d).hexdigest()}")
    if not cordas:
        txt = "".join(f"{h}  {n}\n" for n, h in sorted(usados.items())); cab = "# SHA-256 das gravacoes usadas por gera_banco_som.py (commits no proprio script)\n"
        if LISTA.exists() and LISTA.read_text() != cab + txt and "--aceita" not in sys.argv: sys.exit("as fontes mudaram: confira e use --aceita")
        LISTA.write_text(cab + txt)
