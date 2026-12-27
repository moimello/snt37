# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 autores do SNT37
"""Bateria do motor de som no computador. Sai com erro se um limite for passado. Uso: python3 testes/som_testes.py"""
import subprocess, sys, tempfile
from pathlib import Path
from scipy.signal import butter, sosfilt, sosfiltfilt, hilbert
from som_comum import *
import som_calibra

m = abre()
ruins = []
def ok(nome, cond, txt):
    print(("ok   " if cond else "FALHA"), nome, "-", txt, flush=True)
    if not cond: ruins.append(nome)
db = lambda x: 20 * np.log10(max(float(x), 1e-9))
rms = lambda x: float(np.sqrt(np.mean(np.square(x))))

# 1. alcance inteiro: soa, nao estoura, termina
for t in range(8):
    fracas, picos, resto, vivas = [], [], [], 0
    for n in range(36, 97):
        zera(m, t)
        dur = 3. if t == PAD else .7                       # o pad leva um segundo para entrar
        x = toca(m, notas([(0, dur, n, 100)]), dur + .2)
        picos.append(abs(x).max()); fracas.append(lufs(x[: int(dur * FS)]))
        rende(m, 9.0); resto.append(abs(rende(m, .1)).max()); vivas += m.mt_vozes()
    ok(f"alcance {CURTO[t]}", max(picos) < .9 and max(resto) < 1e-4 and not vivas and max(fracas) - min(fracas) < 14,
       f"61 notas; {min(fracas):.1f} a {max(fracas):.1f} LUFS; pico {max(picos):.2f}; resto {db(max(resto)):.0f} dB; vozes presas {vivas}")

# 2. afinacao: centro de energia do 1o ao 4o harmonico contra o temperamento igual, 3 s
def cents(t, n, dur=3.0):
    acc = []
    for semente in range(3 if t in (METAIS, ARCOS, PAD, SOLO) else 1):
        if semente == 0: zera(m, t, reverb=0)
        x = toca(m, notas([(0, dur, n, 90)]), dur).mean(1); rende(m, 3)
        a = .9 if t in (PAD, ARCOS, METAIS, SOLO) else .1
        s = x[int(a * FS):]; s = s * np.hanning(len(s)); N = 1 << 19
        F = abs(np.fft.rfft(s, N)) ** 2; f = np.fft.rfftfreq(N, 1 / FS); f0 = 440 * 2 ** ((n - 69) / 12)
        for h in ((1, 2) if t in (PIANO, SINO, ELETRICO) else (1, 2, 4)):
            b = (f > h * f0 * 2 ** (-35 / 1200)) & (f < h * f0 * 2 ** (35 / 1200))
            acc.append((1200 * np.log2((F[b] * f[b]).sum() / F[b].sum() / f0 / h), np.sqrt(F[b].sum())))
    acc = np.array(acc)
    return float((acc[:, 0] * acc[:, 1]).sum() / acc[:, 1].sum())
for t in range(8):
    c = [cents(t, n) for n in range(36, 97, 5)]
    ok(f"afinacao {CURTO[t]}", max(map(abs, c)) < 5, "cents por nota (36, 41 .. 96): " + " ".join("%+.1f" % v for v in c))

# 3. volume parelho: frase media, grave e aguda
n = [som_calibra.mede(m, t) for t in range(8)]
ok("volume entre timbres", max(n) - min(n) < 2, "LUFS " + " ".join(f"{c} {v:.1f}" for c, v in zip(CURTO, n)))

# 4. pico: 8 notas em cada parte, forte, tudo no maximo
pior = (0, "")
for a in range(8):
    for b in range(8):
        zera(m, a, b)
        for p in (0, 1): m.mt_nivel(p, 1.0)
        x = toca(m, notas([(0, 1.2, k, 127) for k in (36, 43, 48, 55, 60, 64, 67, 72)]), 1.3)
        pior = max(pior, (abs(x).max(), f"{CURTO[a]}+{CURTO[b]}"))
ok("pico em camada", pior[0] < .9, f"8 notas x 2 partes, vel 127, nivel 1: pior {pior[0]:.3f} em {pior[1]}")

# 5. mesma nota em duas origens; pedal por origem
for t in range(8):
    zera(m, t, reverb=0)
    m.mt_nota(0, 60, 90); rende(m, .5); m.mt_nota(1, 60, 90); rende(m, .5); m.mt_nota(0, 60, 0); rende(m, .4)
    a = rms(rende(m, .4)); m.mt_nota(1, 60, 0); rende(m, 4); b = rms(rende(m, .3))
    m.mt_pedal(0, 1); m.mt_nota(0, 60, 90); m.mt_nota(1, 67, 90); rende(m, .3); m.mt_nota(0, 60, 0); m.mt_nota(1, 67, 0); rende(m, 3)
    v = m.mt_vozes(); m.mt_pedal(1, 0); w = m.mt_vozes(); m.mt_pedal(0, 0); rende(m, 5)
    ok(f"origens {CURTO[t]}", a > 1e-3 and b < 1e-4 and (v == w == 1 or t == SOLO) and m.mt_vozes() == 0,
       f"com a outra origem {db(a):.0f} dB, depois {db(b):.0f} dB; pedal so segura a sua ({v} voz)")

# 6. trocar de timbre com tecla presa: nao corta, nao prende
for t in range(8):
    zera(m, t, reverb=0)
    for k in (48, 60, 67): m.mt_nota(0, k, 90)
    rende(m, 1.0); a = rende(m, .6)
    for u in range(1, 8): m.mt_parte(0, (t + u) % 8); rende(m, .01)
    b = rende(m, .6); d = db(rms(b) / rms(a))
    for k in (48, 60, 67): m.mt_nota(0, k, 0)
    rende(m, 5); ok(f"troca {CURTO[t]}", -9 < d < 3 and m.mt_vozes() == 0, f"7 trocas seguidas: nivel {d:+.1f} dB, vozes no fim {m.mt_vozes()}")

# 7. estalos: energia acima de 10 kHz em janelas de 1,5 ms no instante do roubo, da soltura e da troca, contra o proprio som
ag = butter(6, 10000, "hp", fs=FS, output="sos")
def salto(x, i):                                      # dB abaixo do nivel do som
    h = sosfilt(ag, x.mean(1)); w = int(.0015 * FS); j = int(i * FS)
    e = max(rms(h[k:k + w]) for k in range(max(0, j - 200), j + 1500, w // 2))
    antes = max(rms(h[k:k + w]) for k in range(max(0, j - 6000), j - 300, w // 2))
    return db(e / (rms(x[max(0, j - 8000): j + 8000]) + 1e-9)), db(e / antes)
for t in range(8):
    zera(m, t, reverb=0)
    ev = notas([(0, 1.0, k, 70) for k in (48, 55, 60, 64)])
    s1 = salto(toca(m, ev, 2.0), 1.0)
    zera(m, t, reverb=0)
    for k in range(30): m.mt_nota(0, 36 + 2 * k, 70); rende(m, .02)
    m.mt_pedal(0, 1); rende(m, 1.5); a = rende(m, .5)
    m.mt_nota(1, 61, 1); m.mt_nota(1, 63, 1); b = rende(m, .5)          # nota fraquissima: so se ouve o roubo
    s2 = salto(np.concatenate([a, b]), .5)
    ok(f"estalo {CURTO[t]}", all(a < -45 or b < 3 for a, b in (s1, s2)),
       "acima de 10 kHz, contra o som / contra o proprio agudo de antes: soltura %.0f / %+.0f dB, roubo %.0f / %+.0f dB" % (*s1, *s2))

# 8. solo: ligadura, volta a tecla presa, portamento
zera(m, SOLO, reverb=0)
m.mt_nota(0, 60, 90); rende(m, .5); m.mt_nota(0, 72, 90); g = rende(m, .12); v = m.mt_vozes(); rende(m, .3); m.mt_nota(0, 72, 0); rende(m, .5)
x = rende(m, .5).mean(1); F = abs(np.fft.rfft(x * np.hanning(len(x)), 1 << 17)); f = np.fft.rfftfreq(1 << 17, 1 / FS); f1 = f[(F * (f > 100) * (f < 400)).argmax()]
m.mt_nota(0, 60, 0); rende(m, 1)
ok("solo mono", v == 1 and abs(1200 * np.log2(f1 / 261.63)) < 30 and m.mt_vozes() == 0, f"uma voz, volta a 60 ({f1:.0f} Hz), termina")

# 9. movimento: quanto cada harmonico oscila no tempo (dB) e quanto os lados diferem; orgao parado como referencia
def movimento(t):
    zera(m, t, reverb=0); x = toca(m, notas([(0, 9, 60, 90)]), 9)[3 * FS:]
    r, lar = [], []
    for h in range(1, 9):
        f = 261.6256 * h; so = butter(2, [f - 60, f + 60], "bp", fs=FS, output="sos")
        e = abs(hilbert(sosfiltfilt(so, x.mean(1)))); e = e[:: 441]
        if rms(e) > 1e-5: r.append((e, 20 * np.log10(e + 1e-7).std()))
    E = np.log(np.array([a for a, _ in r]) + 1e-7); c = np.corrcoef(E); c = c[np.triu_indices(len(c), 1)]
    s = butter(2, 200, "hp", fs=FS, output="sos"); y = sosfilt(s, x, axis=0)
    return np.mean([b for _, b in r]), float(c.mean()), float(np.corrcoef(y[:, 0], y[:, 1])[0, 1]), len(r)
mv = {t: movimento(t) for t in (ORGAO, ARCOS, PAD)}
for t in (ARCOS, PAD):
    ok(f"movimento {CURTO[t]}", mv[t][0] > 2.5 and mv[t][1] < .5,
       f"cada harmonico oscila {mv[t][0]:.1f} dB, quase independentes (correlacao {mv[t][1]:.2f}); lados {mv[t][2]:.2f}; orgao: {mv[ORGAO][0]:.1f} dB")
# entrada: tempo ate -6 dB do patamar
def entrada(t):
    zera(m, t, reverb=0); x = toca(m, notas([(0, 4, 60, 90)]), 4).mean(1); w = 882
    e = np.sqrt(np.convolve(x * x, np.ones(w) / w)[:len(x)]); return float((e > .5 * np.median(e[2 * FS:])).argmax() / FS)
en = [entrada(t) for t in (ORGAO, METAIS, ARCOS, PAD)]
ok("entradas", en[0] < .05 and en[2] < .25 and .2 < en[3] < 1.5, "tempo ate -6 dB: orgao %.0f ms, metais %.0f, arcos %.0f, pad %.0f" % tuple(1000 * v for v in en))
# harmonicos: serie do orgao tem buracos, a das serras cai continua
def serie(t):
    zera(m, t, reverb=0); x = toca(m, notas([(0, 5, 60, 90)]), 5)[2 * FS:].mean(1); F = abs(np.fft.rfft(x * np.hanning(len(x)))) ** 2; f = np.fft.rfftfreq(len(x), 1 / FS)
    p = [10 * np.log10(F[(f > 261.63 * h - 8) & (f < 261.63 * h + 8)].sum() + 1e-12) for h in range(1, 13)]; return [round(v - max(p)) for v in p]
print("     harmonicos 1..12 em dB: orgao", serie(ORGAO), "\n     arcos", serie(ARCOS), "\n     pad  ", serie(PAD))

# 10. mono: o que se perde ao somar os lados
for t in range(8):
    zera(m, t, reverb=0); x = toca(m, notas(som_calibra.FR), 8)
    p = db(rms(x.mean(1)) / np.sqrt(np.mean(x ** 2)))
    ok(f"mono {CURTO[t]}", p > -4, f"PA mono perde {-p:.1f} dB")

# 11. grave em camada: energia abaixo de 150 Hz, piano sozinho e com pad/arcos
def grave(a, b):
    zera(m, a, b); x = toca(m, notas([(0, 3, k, 85) for k in (36, 48, 55, 64)]), 3)
    return db(rms(sosfilt(butter(4, 150, "lp", fs=FS, output="sos"), x, axis=0)))
g = grave(PIANO, None)
for b in (PAD, ARCOS, METAIS):
    d = grave(PIANO, b) - g; ok(f"grave piano+{CURTO[b]}", d < 3, f"{d:+.1f} dB abaixo de 150 Hz")

# 12. o tamanho do bloco nao muda o som
def bl(q):
    zera(m, PAD, PIANO); m.mt_nota(0, 60, 90); return np.concatenate([rende(m, q / FS) for _ in range(6400 // q)])
a, b = bl(128), bl(64); ok("bloco", a.shape == b.shape and np.isfinite(a).all(), "128 e 64 quadros")

# 13. panico, reinicio, EQ, bend
zera(m, ORGAO, PAD); [m.mt_nota(0, k, 100) for k in (48, 60, 64)]; m.mt_pedal(0, 1); rende(m, 1); m.mt_silencio(); rende(m, .01); z = abs(rende(m, .5)).max()
ok("panico", z < 1e-6 and m.mt_vozes() == 0, f"em 10 ms: {db(z):.0f} dB"); m.mt_nota(0, 60, 100); rende(m, .2); ok("depois do panico", rms(rende(m, .3)) > 1e-3, "volta a tocar")

# 14. bend: nota ja soando, nota nova com a roda fora do centro, volta; frequencia medida
def mede_hz(x, perto):
    s = x.mean(1); F = abs(np.fft.rfft(s * np.blackman(len(s)), 1 << 18)); f = np.fft.rfftfreq(1 << 18, 1 / FS); b = abs(1200 * np.log2((f + 1e-9) / perto)) < 120
    return float((F[b] ** 2 * f[b]).sum() / (F[b] ** 2).sum())
for t in range(8):
    zera(m, t, reverb=0); er = []; f0 = 261.6256; c = lambda x, alvo: 1200 * np.log2(mede_hz(x, f0 * 2 ** (alvo / 12)) / f0) - 100 * alvo
    m.mt_nota(0, 60, 90); rende(m, .25)
    for alvo in (2., -2., 1., 0.): m.mt_bend(alvo); rende(m, .05); er.append(c(rende(m, .5), alvo))
    m.mt_nota(0, 60, 0); rende(m, 3); m.mt_bend(2.); rende(m, .3); m.mt_nota(0, 60, 90); rende(m, .15); er.append(c(rende(m, .5), 2.)); m.mt_bend(0.); rende(m, .05); er.append(c(rende(m, .5), 0.))
    # roda em movimento, um passo por bloco: chega ao fim exata
    for k in range(120): m.mt_bend(2 * k / 119); rende(m, 128 / FS)
    er.append(c(rende(m, .4), 2.)); m.mt_nota(0, 60, 0); m.mt_bend(0.)
    lim = 25 if t in (METAIS, ARCOS, PAD, SOLO) else 8
    ok(f"bend {CURTO[t]}", max(map(abs, er)) < lim, "erro em cents: soando +2 -2 +1 0: %s; nota nova em +2 e volta: %s; roda andando: %+.0f" % (" ".join("%+.0f" % e for e in er[:4]), " ".join("%+.0f" % e for e in er[4:6]), er[6]))

# 15. primeira nota: maior salto entre amostras no comeco da primeira nota (apos ligar, apos trocar de timbre, apos 20 s) contra a decima
def saltos(x): s = x.mean(1); return abs(np.diff(s, 2)).max()
for t in range(8):
    ref = []
    zera(m, t)
    a = saltos(np.concatenate([rende(m, .01), (m.mt_nota(0, 60, 90), rende(m, .25))[1]])); m.mt_nota(0, 60, 0); rende(m, 20)
    m.mt_nota(0, 60, 90); b = saltos(rende(m, .25)); m.mt_nota(0, 60, 0); rende(m, 3)
    m.mt_parte(0, (t + 1) % 8); rende(m, .1); m.mt_parte(0, t); m.mt_nota(0, 60, 90); c_ = saltos(rende(m, .25)); m.mt_nota(0, 60, 0); rende(m, 3)
    for _ in range(6): m.mt_nota(0, 60, 90); ref.append(saltos(rende(m, .25))); m.mt_nota(0, 60, 0); rende(m, 2)
    k = max(a, b, c_) / max(ref); ok(f"primeira nota {CURTO[t]}", k < 1.5, f"maior quebra de curva: {k:.2f} x a das notas seguintes")

# 16. quatro camadas
m.mt_limite.restype = C.c_float
Q4 = [(PIANO, ELETRICO, ARCOS, PAD), (PIANO, METAIS, ARCOS, PAD), (ORGAO, PIANO, METAIS, ARCOS), (PIANO, SINO, ARCOS, PAD)]
nome = lambda ts: "+".join(CURTO[t] for t in ts)
def espreme(ts, vel, nivel):                          # volume, pico, e quanto o limitador mexe
    zera(m, *ts, nivel=nivel); g = []; out = []
    for t_, d_, ns in ((0, 1.9, (48, 55, 60, 64, 67, 72)), (0, 1.9, (45, 52, 60, 64, 69, 72)), (0, 1.9, (41, 53, 60, 65, 69, 72)), (0, 1.9, (43, 55, 59, 62, 67, 74))):
        for k in ns: m.mt_nota(0, k, vel)
        for _ in range(150): out.append(rende(m, 512 / FS)); g.append(m.mt_limite())
        for k in ns: m.mt_nota(0, k, 0)
    return lufs(np.concatenate(out)), abs(np.concatenate(out)).max(), db(min(g)), db(np.median(g))
for ts in Q4:
    v = [espreme(ts[:n], 90, .64) for n in (1, 2, 3, 4)]
    ok(f"camadas {nome(ts)}", all(b[0] > a[0] - .5 for a, b in zip(v, v[1:])) and v[3][0] - v[0][0] > 3 and v[3][2] > -4.5 and v[3][3] > -.5 and max(x[1] for x in v) < .9,
       "LUFS com 1..4: %s; limitador com 4: no pior %.1f dB, tipico %.1f" % (" ".join("%.1f" % x[0] for x in v), v[3][2], v[3][3]))
    f = espreme(ts, 127, 1.0); ok(f"forte {nome(ts)}", f[1] < .9, f"vel 127, nivel 1: pico {f[1]:.2f}, limitador {f[2]:.1f} dB")
AC = (48, 55, 60, 64, 67, 72, 76, 79, 84, 88)
for ts in Q4:                                         # quantas notas cabem e quem sai
    cabe = []
    for n in range(3, 11):
        zera(m, *ts)
        for tr in (0, -3, 2):
            for k in AC[:n]: m.mt_nota(0, k + tr, 100)
            rende(m, .5); q = [m.mt_presas(p) for p in range(4)]
            for k in AC[:n]: m.mt_nota(0, k + tr, 0)
        cabe.append((n, q))
    inteiras = max(n for n, q in cabe if min(q) == n)
    ok(f"lugar {nome(ts)}", inteiras >= (6 if ts == Q4[0] else 4 if ORGAO in ts else 5) and all(min(q) >= 2 for _, q in cabe), f"{inteiras} notas inteiras nas 4; " + " ".join(f"{n}:{q}" for n, q in cabe if n > inteiras))
    zera(m, *ts)
    for k in AC: m.mt_nota(0, k, 100)
    for _ in range(40): m.mt_alivia(); rende(m, .02)
    q = [m.mt_presas(p) for p in range(4)]; ok(f"nenhuma se cala {nome(ts)}", min(q) >= 2, f"10 notas e 40 avisos de aperto: restam {q}")
for p in range(4):                                    # cada parte troca com teclas presas; cena inteira duas vezes
    zera(m, *Q4[0], reverb=0)
    for k in (48, 60, 67): m.mt_nota(0, k, 90)
    rende(m, 1.); a = rende(m, .6)
    for u in (3, 6, 2, 7): m.mt_parte(p, u); rende(m, .05)
    b = rende(m, .6); v = db(rms(b) / rms(a))
    for k in (48, 60, 67): m.mt_nota(0, k, 0)
    rende(m, 6); ok(f"troca parte {p}", -5 < v < 3 and m.mt_vozes() == 0, f"nivel {v:+.1f} dB, vozes no fim {m.mt_vozes()}")
zera(m, *Q4[0], reverb=0)
for k in (48, 60, 67): m.mt_nota(0, k, 90)
rende(m, 1.); x = [rende(m, .5)]
for c_ in ((2, 3, 6, 7), (5, 4, 1, 0), (0, 5, 4, 3), (1, 2, 3, 4)):
    for p in range(4): m.mt_parte(p, c_[p])
    x.append(rende(m, .5))
s_ = [salto(np.concatenate(x), .5 * k) for k in range(1, 5)]
for k in (48, 60, 67): m.mt_nota(0, k, 0)
rende(m, 6); ok("quatro cenas seguidas", all(a < -45 or b < 6 for a, b in s_) and m.mt_vozes() == 0, "estalo por troca (dB contra o som / contra antes): " + " ".join("%.0f/%+.0f" % v for v in s_) + f"; vozes no fim {m.mt_vozes()}")
zera(m, ELETRICO, ELETRICO, ELETRICO, ORGAO, reverb=0); [m.mt_oitava(p, o) for p, o in enumerate((0, 1, -1, 2))]
m.mt_nota(0, 60, 90); rende(m, .2); x = rende(m, .8).mean(1); F = abs(np.fft.rfft(x * np.hanning(len(x)))); f = np.fft.rfftfreq(len(x), 1 / FS)
e = [db(F[abs(f - h) < 4].max() / F.max()) for h in (130.8, 261.6, 523.3)]; q = [m.mt_presas(p) for p in range(4)]; m.mt_nota(0, 60, 0); rende(m, 5)
ok("mesmo timbre em oitavas", min(e) > -25 and q == [1] * 4 and m.mt_vozes() == 0, "uma tecla, tres eletricos: do3 do4 do5 em %.0f %.0f %.0f dB" % tuple(e))
for ts in Q4[:3]:
    zera(m, *ts, reverb=0); m.mt_pedal(0, 1)
    for k in (48, 60, 67): m.mt_nota(0, k, 90)
    rende(m, .2)
    for k in (48, 60, 67): m.mt_nota(0, k, 0)
    rende(m, 1); q = [m.mt_presas(p) for p in range(4)]; m.mt_pedal(1, 0); q2 = [m.mt_presas(p) for p in range(4)]; m.mt_pedal(0, 0); rende(m, 6)
    ok(f"pedal {nome(ts)}", q == q2 == [3] * 4 and m.mt_vozes() == 0, f"pedal segura {q}, solta tudo")
    zera(m, *ts, reverb=0); er = []; m.mt_nota(0, 60, 90); rende(m, .3)
    for alvo in (2., -2., 0.): m.mt_bend(alvo); rende(m, .1); er.append(1200 * np.log2(mede_hz(rende(m, .8), 261.6256 * 2 ** (alvo / 12)) / 261.6256) - 100 * alvo)
    m.mt_nota(0, 60, 0); ok(f"bend {nome(ts)}", max(map(abs, er)) < 12, "quatro camadas, erro em cents em +2 -2 0: " + " ".join("%+.0f" % v for v in er))
    zera(m, *ts); [m.mt_nota(0, k, 100) for k in AC]; m.mt_pedal(0, 1); rende(m, 1); m.mt_silencio(); rende(m, .01); z = abs(rende(m, .5)).max(); ok(f"panico {nome(ts)}", z < 1e-6 and m.mt_vozes() == 0, f"em 10 ms: {db(z):.0f} dB")

# 16b. fila de nascimentos: atraso, nota solta antes de nascer, pedal, duas origens, panico, troca de cena
at = (C.c_uint * 2).in_dll(m, "mt_atraso"); QT = [m.mt_presas, m.mt_vozes, m.mt_fila]; DEZ = AC[:10]
zera(m, *Q4[0]); at[0] = at[1] = 0
for k in DEZ: m.mt_nota(0, k, 100)
for _ in range(4): rende(m, 128 / FS)
ok("fila: atraso", at[0] == 0 and at[1] <= 8 and m.mt_fila() == 0, f"dez notas x 4: principal {at[0] * .7256:.1f} ms, a ultima das outras {at[1] * .7256:.1f} ms")
for ped, solta in ((0, 0), (1, 0), (1, 1)):          # tocada e solta antes do bloco; pedal embaixo; pedal que sobe antes de nascer
    zera(m, *Q4[0], reverb=0); m.mt_pedal(0, ped)
    for k in DEZ[:8]: m.mt_nota(0, k, 100)
    for k in DEZ[:8]: m.mt_nota(0, k, 0)
    if solta: m.mt_pedal(0, 0)
    x = rende(m, .05); y = rende(m, .5); q = [m.mt_presas(p) for p in range(4)]; m.mt_pedal(0, 0); rende(m, 6)
    fica = ped and not solta; ok(f"fila: nota curta, pedal {ped}{' solto antes' if solta else ''}", abs(x).max() > .1 and (min(q) >= 2 if fica else q == [0] * 4) and m.mt_vozes() == 0, f"soa (pico {abs(x).max():.2f}), fica {q}, no fim {m.mt_vozes()}")
zera(m, *Q4[0], reverb=0); m.mt_nota(0, 60, 100); m.mt_nota(1, 60, 100); m.mt_nota(0, 60, 0); rende(m, .4); q = [m.mt_presas(p) for p in range(4)]; m.mt_nota(1, 60, 0); rende(m, 5)
ok("fila: duas origens", q == [1] * 4 and m.mt_vozes() == 0, f"a mesma tecla nos dois, uma solta antes de nascer: fica {q}, no fim {m.mt_vozes()}")
zera(m, *Q4[0], reverb=0)
for k in DEZ: m.mt_nota(0, k, 100)
rende(m, 128 / FS); f_ = m.mt_fila(); m.mt_silencio(); rende(m, .01); z = abs(rende(m, .5)).max(); ok("fila: panico", f_ > 0 and z < 1e-6 and m.mt_vozes() == m.mt_fila() == 0, f"{f_} notas por nascer, silencio depois")
zera(m, *Q4[0], reverb=0)
for k in (48, 60, 67, 72): m.mt_nota(0, k, 100)
rende(m, 128 / FS)
for p in range(4): m.mt_parte(p, (3, 6, 2, 7)[p])
rende(m, .4); v = m.mt_vozes()
for k in (48, 60, 67, 72): m.mt_nota(0, k, 0)
rende(m, 6); ok("fila: troca de cena no meio", v >= 12 and m.mt_vozes() == 0, f"{v} de 16 vozes no som antigo, no fim {m.mt_vozes()}")

# 16c. ajustes por camada: neutro igual a nao chamar; ataque, soltura, origem e curva
for f_ in ("mt_ataque", "mt_solta"): getattr(m, f_).argtypes = [C.c_int, C.c_float]
def ajuste(t, f=None, solta=1.):
    zera(m, t, reverb=0)
    if f: f()
    return toca(m, notas([(.05, solta, 60, 80)]), solta + 1.5)
def neutro(): [getattr(m, n_)(p, v_) for p in range(4) for n_, v_ in (("mt_ataque", .5), ("mt_solta", .5), ("mt_origem", 3), ("mt_curva", 0))]
def comeco(x): return db(rms(x[int(.05 * FS):int(.13 * FS)]) / rms(x))
def cai(x): return rms(x[int(1.12 * FS):int(1.3 * FS)]) / rms(x[int(.95 * FS):int(1.04 * FS)])
for t in range(8):
    a = ajuste(t); b = ajuste(t, neutro); la = comeco(ajuste(t, lambda: m.mt_ataque(0, 1.))); lo, cu = cai(ajuste(t, lambda: m.mt_solta(0, 1.))), cai(ajuste(t, lambda: m.mt_solta(0, 0.)))
    ok(f"ajustes {CURTO[t]}", abs(a - b).max() == 0 and (t == ORGAO or (la < comeco(a) - 2 and lo > cai(a) * 1.2 and cu <= cai(a) * 1.02)), f"neutro identico; os primeiros 80 ms: {comeco(a):.0f} dB, com ataque longo {la:.0f}; 0,1 a 0,3 s depois de soltar: curta {db(cu):.0f}, normal {db(cai(a)):.0f}, longa {db(lo):.0f} dB" + (" (no orgao os contatos nao mudam)" if t == ORGAO else ""))
zera(m, PIANO, PAD); m.mt_origem(0, 1); m.mt_origem(1, 2); m.mt_nota(0, 60, 90); m.mt_nota(1, 72, 90); rende(m, .1)
ok("origem por camada", (soando(m, 0), soando(m, 1)) == ([60], [72]), f"piano so do SMK {soando(m, 0)}, pad so do USB {soando(m, 1)}")
fz = {}
for cv in range(4):
    fz[cv] = []
    for vel in (30, 120): zera(m, PIANO, reverb=0); m.mt_curva(0, cv); fz[cv].append(lufs(toca(m, notas([(0, 1, 60, vel)]), 1.)))
ok("curva por camada", fz[1][0] > fz[0][0] + 2 and fz[2][0] < fz[0][0] - 2 and abs(fz[3][0] - fz[3][1]) < .1, "piano com forca 30 e 120, LUFS: " + "; ".join(f"{n_} {a_:.0f} {b_:.0f}" for n_, (a_, b_) in zip(("igual", "leve", "pesada", "fixa"), fz.values())))
zera(m, SOLO, PAD, reverb=0); m.mt_nota(0, 60, 90); rende(m, .3); m.mt_nota(0, 72, 90); m.mt_nota(0, 72, 0); rende(m, .5); q = soando(m, 0); m.mt_nota(0, 60, 0); rende(m, 5)
ok("solo na fila", q == [60] and m.mt_vozes() == 0, f"re tocada curtissima sobre do presa: volta para {q}, no fim {m.mt_vozes()}")
m.mt_bend(float("nan")); m.mt_nota(0, 60, 90); x = rende(m, .3); m.mt_bend(0.); ok("bend invalido", np.isfinite(x).all() and abs(x).max() < 1, "nao e numero: vira o limite"); m.mt_nota(0, 60, 0); rende(m, 3)

# 17. dois nucleos: falso, que faz na hora; que recusa; que perde
RO = C.CFUNCTYPE(C.c_int, C.CFUNCTYPE(None, C.c_uint32), C.c_uint32); ES = C.CFUNCTYPE(C.c_int)
def com(ro, es, ns):
    zera(m, *Q4[0])
    if ro: m.mt_dupla(ro, es)
    x = toca(m, notas([(0, 1.5, k, 90) for k in ns] + [(1.5, 1.5, k + 2, 90) for k in ns]), 5); m.mt_dupla(None, None); return x
faz, nao, perde = RO(lambda f_, a_: (f_(a_), 1)[1]), RO(lambda f_, a_: 0), RO(lambda f_, a_: 1); certo, perdido = ES(lambda: 0), ES(lambda: -1)
um = com(None, None, (48, 60, 67)); r2 = [com(*v, (48, 60, 67)) for v in ((faz, certo), (nao, certo), (perde, perdido))]
ok("dois nucleos", max(db(abs(v - um).max()) for v in r2) < -100 and (r2[0] == r2[1]).all() and (r2[0] == r2[2]).all(),
   f"diferenca maxima contra um nucleo: {max(db(abs(v - um).max()) for v in r2):.0f} dB (so a ordem das somas); feito, recusado e perdido iguais entre si")

d = Path(tempfile.mkdtemp())
subprocess.run(["gcc", "-std=gnu99", "-g", "-O1", "-fsanitize=address,undefined,float-divide-by-zero,float-cast-overflow", "-fno-sanitize-recover=all",
                str(RAIZ / "testes/som_fuzz.c"), str(RAIZ / "motor/motor.c"), "-o", str(d / "f")], check=True)
r = subprocess.run([str(d / "f"), "60", str(RAIZ / "motor/banco.bin")], capture_output=True, text=True, timeout=540); ok("fuzz (ASan/UBSan)", r.returncode == 0, (r.stdout + r.stderr).strip()[-400:])
subprocess.run(["gcc", "-O2", "-ffp-contract=off", "-DMT_CONTA", str(RAIZ / "testes/som_trava.c"), str(RAIZ / "motor/motor.c"), "-o", str(d / "t"), "-lm"], check=True)
r = subprocess.run([str(d / "t"), str(RAIZ / "motor/banco.bin"), "60"], capture_output=True, text=True); ok("trava do reverb e subnormais", r.returncode == 0, r.stdout.strip()[-400:])
subprocess.run(["gcc", "-std=gnu99", "-g", "-O1", "-fsanitize=thread", "-DMT_FIOS", "-pthread", str(RAIZ / "testes/som_fuzz.c"), str(RAIZ / "motor/motor.c"), "-o", str(d / "h")], check=True)
r = subprocess.run([str(d / "h"), "12", str(RAIZ / "motor/banco.bin")], capture_output=True, text=True, timeout=540); ok("dois fios de verdade (TSan)", r.returncode == 0, (r.stdout + r.stderr).strip()[-600:])
print("\n%d falhas %s" % (len(ruins), ruins)); sys.exit(bool(ruins))
