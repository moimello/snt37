# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 autores do SNT37
"""O que some quando falta processador: o baixo no pedal, as notas da harmonia, a camada principal, a cena nova.
Uso: python3 testes/som_falta.py [--motor PASTA]   (outra versao do motor, para comparar)"""
import sys
from scipy.signal import butter, sosfilt
from som_comum import *
PASTA = Path(sys.argv[sys.argv.index("--motor") + 1]) if "--motor" in sys.argv else None
m = abre(motor=PASTA); livre = abre(motor=PASTA, folga=True); ruins = []
def ok(nome, cond, txt):
    print(("ok   " if cond else "FALHA"), nome, "-", txt, flush=True)
    if not cond: ruins.append(nome)
Q4 = [(PIANO, ELETRICO, ARCOS, PAD), (PIANO, METAIS, ARCOS, PAD), (ORGAO, PIANO, METAIS, ARCOS), (PIANO, PAD, ARCOS, SINO)]
nome = lambda ts: "+".join(CURTO[t] for t in ts)
def cena2(m):                                         # a cena "adoracao" de fabrica
    inicia(m)
    for p, (t, n, b, r) in enumerate(zip((PIANO, PAD, ARCOS, SINO), (108, 72, 58, 32), (64, 56, 58, 56), (34, 64, 58, 72))):
        m.mt_parte(p, t); m.mt_nivel(p, (n / 127) ** 2); m.mt_brilho(p, .5 if b == 64 else b / 128); m.mt_reverb(p, r / 127)

# S1: baixo no pedal
def baixo(m, novo=None):
    cena2(m); rende(m, .1); m.mt_pedal(0, 1)
    for k in (36, 43): m.mt_nota(0, k, 90)
    x = [rende(m, .3)]
    for k in (36, 43): m.mt_nota(0, k, 0)
    arp = (55, 60, 64, 67, 72, 76, 79, 84, 88, 91, 96, 84, 72, 60)
    for i in range(14):
        if novo and i == 7: m.mt_nota(0, novo, 90)
        m.mt_nota(0, arp[i % 14], 80); x.append(rende(m, .28)); m.mt_nota(0, arp[i % 14], 0); x.append(rende(m, .02))
        if novo and i == 7: m.mt_nota(0, novo, 0)
    fica = soando(m, 0); m.mt_pedal(0, 0); rende(m, 6); return np.concatenate(x), fica, m.mt_vozes()
so = butter(6, 120, "lp", fs=FS, output="sos"); g = lambda x, t: 10 * np.log10(np.mean(sosfilt(so, x.mean(1))[int(t * FS):int((t + .4) * FS)] ** 2) + 1e-12)
a, fica, v = baixo(m); b, _, _ = baixo(livre); d = [g(a, t) - g(b, t) for t in (.5, 1, 1.5, 2, 2.5, 3, 3.5, 4)]
ok("baixo no pedal", max(map(abs, d)) <= 3 and 36 in fica and v == 0, "do2 e sol2 no pedal, arpejo na direita: abaixo de 120 Hz contra o motor sem limite, de 0,5 a 4 s: " + " ".join("%+.1f" % q for q in d) + f" dB; no piano ficam {fica}")
_, fica, v = baixo(m, 38); ok("baixo novo", 38 in fica and v == 0, f"entra re2: ficam {fica} (o do2 pode ceder)")

# S2: harmonia. Uma perda e evitavel quando a camada fica sem uma nota do acorde e alguma camada ainda tem oitava dobrada
AC = {"maior": (48, 55, 60, 64, 67, 72, 76), "menor": (45, 52, 57, 60, 64, 69, 72), "7": (43, 50, 55, 59, 62, 65, 67, 71), "7M": (48, 55, 59, 60, 64, 67, 71, 72),
      "m7": (50, 57, 60, 62, 65, 69, 72, 74), "sus4": (43, 50, 55, 60, 62, 67, 72), "9": (48, 55, 58, 60, 64, 67, 70, 74), "baixo invertido": (40, 48, 55, 60, 64, 67, 72, 76)}
tot = evit = 0; quais = []
for ts in Q4:
    for ac, ns in AC.items():
        zera(m, *ts)
        for k in ns: m.mt_nota(0, k, 100)
        rende(m, .4); s = [soando(m, p) for p in range(4)]; extra = any(len(q) > len({n % 12 for n in q}) for q in s)
        f = sum(len({n % 12 for n in ns} - {n % 12 for n in q}) for q in s); tot += f; evit += f if extra else 0
        if f and extra: quais.append(f"{nome(ts)} {ac} {[len(q) for q in s]}")
        for k in ns: m.mt_nota(0, k, 0)
ok("harmonia", evit == 0, f"8 acordes x 4 combinacoes: {tot} notas da harmonia faltando em alguma camada, {evit} evitaveis" + ("; ex.: " + "; ".join(quais[:3]) if quais else ""))

# S3: a principal por ultimo
DEZ = (48, 52, 55, 60, 64, 67, 72, 76, 79, 84)
for ts in Q4 + [(ORGAO, PIANO, ARCOS, PAD), (ARCOS, PIANO, ORGAO, METAIS), (PAD, PIANO, ELETRICO, ARCOS)]:
    zera(m, *ts)
    for k in DEZ: m.mt_nota(0, k, 100)
    rende(m, .5); s = [soando(m, p) for p in range(4)]; extras = [len(q) - len({n % 12 for n in q}) for q in s]
    ok(f"principal {nome(ts)}", (len(s[0]) == 10 or sum(extras[1:]) == 0 or (len(s[0]) == 9 and sum(extras[1:]) == 1)) and min(len({n % 12 for n in q}) for q in s) == 3 and max(DEZ) in s[0], f"dez teclas: {[len(q) for q in s]} notas, {extras} dobras")

# S4: nivel zero
zera(m, *Q4[0]); m.mt_nivel(3, 0.); m.mt_nivel(2, 0.)
for k in DEZ[:8]: m.mt_nota(0, k, 100)
rende(m, .4); s = [len(soando(m, p)) for p in range(4)]; m.mt_nivel(3, .5); rende(m, .2); s1 = len(soando(m, 3)); m.mt_nota(0, 84, 100); rende(m, .2); s2 = len(soando(m, 3))
ok("nivel zero", s == [8, 8, 0, 0] and s1 == 0 and s2 == 1, f"oito teclas com duas camadas em zero: {s}; sobe o fader: {s1}, e na nota seguinte {s2}")

# S5: a cena velha cede
falta = 0; det = []
for velha, nova, solta in [(a_, b_, s_) for s_ in (0, 1) for a_, b_ in ((Q4[0], Q4[2]), (Q4[2], Q4[1]), (Q4[1], (ELETRICO, PIANO, ARCOS, PAD)), (Q4[3], Q4[2]))]:
    sozinha = []
    for com in (0, 1):
        zera(m, *velha); m.mt_pedal(0, 1)
        if com:
            for k in (48, 55, 60, 64, 67): m.mt_nota(0, k, 100)
            rende(m, 1)
            if solta:
                for k in (48, 55, 60, 64, 67): m.mt_nota(0, k, 0)
        for p in range(4): m.mt_parte(p, nova[p])
        ns = (50, 57, 62, 65, 69)
        for k in ns: m.mt_nota(0, k, 100)
        rende(m, .3); sozinha.append([len(set(soando(m, p)) & set(ns)) for p in range(4)]); classes = min(len({n % 12 for n in set(soando(m, p)) & set(ns)}) for p in range(4))
        rende(m, .1)
    f = max(0, sum(sozinha[0]) - sum(sozinha[1])); falta += f + 10 * (classes < 3); det.append(f"{sozinha[1]} de {sozinha[0]}")
ok("cena nova", falta <= 1, f"acorde novo com a cena velha no pedal: {falta} notas a menos em 8 trocas, nenhuma da harmonia ({'; '.join(det)})")

# S6: solo na fila
zera(m, SOLO, PAD); m.mt_nota(0, 60, 100); r = m.mt_vozes(); q = m.mt_fila(); rende(m, .1); m.mt_nota(0, 60, 0); rende(m, 5)
ok("solo na fila", r == 0 and q == 1 and m.mt_vozes() == 0, f"antes do bloco: {r} vozes, {q} na fila")
print("\n%d falhas %s" % (len(ruins), ruins)); sys.exit(bool(ruins))
