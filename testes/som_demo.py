# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 autores do SNT37
"""Demonstracao dos timbres: progressoes originais, uma frase com 1 a 4 camadas, ministracao e hino. So o motor, sem tratamento.
Uso: python3 testes/som_demo.py SAIDA.mp3 [PASTA_DE_OUTRO_MOTOR]. Com a pasta, compara as duas versoes trecho a trecho."""
import subprocess, sys, random
from som_comum import *
R = random.Random(37)
def hum(ns, bpm, vel=0):                      # (batida, dur em batidas, nota, vel) -> segundos, com mao humana
    b = 60 / bpm
    return [(max(0, t * b + R.uniform(-.007, .007)), d * b, n, max(1, min(127, v + vel + R.randint(-5, 5)))) for t, d, n, v in ns]
def acorde(t, d, ns, v, rolo=0.0): return [(t + i * rolo, d - i * rolo, n, v + (6 if i == len(ns) - 1 else 0)) for i, n in enumerate(ns)]
def pedal(trocas, bpm, fim):
    b = 60 / bpm; e = [(0.02, "pedal", 0, 1)]
    for t in trocas: e += [(t * b - .01, "pedal", 0, 0), (t * b + .09, "pedal", 0, 1)]
    return e + [(fim * b, "pedal", 0, 0)]

def piano():
    bpm, n = 78, []
    for i, (bx, ac, mel) in enumerate([((36, 43, 52), (60, 62, 67), [(0, 76), (1.5, 74), (2, 72), (3, 67)]), ((35, 43, 50), (59, 62, 67), [(0, 74), (1, 72), (2, 71), (3.5, 72)])]):
        t = 4 * i
        n += [(t, 2, bx[0], 78), (t + .5, 1.5, bx[1], 58), (t + 1, 1, bx[2], 62), (t + 2, 2, bx[0] + 12, 62), (t + 2.5, 1.5, bx[1] + 12, 56)]
        n += acorde(t + .01, 1.4, ac, 60) + acorde(t + 2, 1.9, ac, 54) + [(t + a, .9, m, 92) for a, m in mel]
    n += acorde(8, 3, (33, 45, 52, 60, 67, 71, 76), 84, .03)
    return notas(hum(n, bpm)) + pedal([4, 8], bpm, 9.6), 7.8
def eletrico():
    bpm, n = 84, []
    for i, (b, ac) in enumerate([(39, (58, 62, 65, 67, 74)), (41, (57, 60, 63, 67, 72)), (38, (57, 60, 65, 69, 76))]):
        t = 3 * i; n += [(t, 2.8, b, 86), (t + 1.5, .5, b + 12, 60)] + acorde(t, 2.6, ac, 82, .02) + [(t + 1.5, .45, ac[-1] + 3, 92), (t + 2, .45, ac[-1], 88), (t + 2.5, .5, ac[-2], 74)]
    return notas(hum(n, bpm)) + pedal([3, 6], bpm, 8.9), 7.4
def orgao():
    bpm, n = 96, []
    for t, d, ac in [(0, .4, (55, 60, 64)), (.75, .2, (55, 60, 64)), (1, .9, (57, 60, 65)), (2, 1.9, (55, 60, 64, 67)), (4, .4, (58, 62, 65)), (4.75, .2, (58, 62, 65)), (5, .9, (57, 60, 65)), (6, 4, (55, 60, 64, 67, 72))]: n += acorde(t, d, ac, 95)
    n += [(3 + i * .125, .12, k, 90) for i, k in enumerate((67, 69, 70, 71))] + [(3.5, .45, 72, 95), (0, 1.8, 36, 90), (2, 1.8, 36, 90), (4, 1.8, 34, 90), (6, 4, 36, 90)]
    return notas(hum(n, bpm)) + [(3.7, "mod", 1.0), (6.1, "mod", 0.0)], 6.4
def metais():
    bpm, n = 118, []
    for t, d, ac in [(0, .4, (58, 62, 65, 70)), (.75, .3, (58, 62, 65, 70)), (1.5, 1.2, (60, 63, 67, 72)), (3, .4, (62, 65, 70, 74)), (3.5, .4, (63, 67, 70, 75)), (4, .4, (58, 63, 67, 70)), (4.75, .3, (60, 65, 69, 72)), (5.5, 3.2, (62, 65, 70, 74, 77))]: n += acorde(t, d, ac, 104)
    n += [(0, .4, 46, 100), (1.5, 1.2, 48, 100), (4, .4, 51, 100), (5.5, 3.2, 46, 104)]
    return notas(hum(n, bpm)), 5.6
def arcos():
    bpm = 66; v = [(0, 2, (45, 57, 64, 72)), (2, 2, (43, 59, 62, 74)), (4, 1, (41, 57, 65, 72)), (5, 1, (43, 55, 62, 71)), (6, 3, (36, 55, 64, 72))]; n = []
    for t, d, ac in v: n += acorde(t, d * 1.03, ac, 84)
    return notas(hum(n + [(3, .5, 76, 92), (3.5, .5, 77, 90)], bpm)), 8.8
def pad():
    return notas(hum(acorde(0, 4.1, (41, 53, 60, 67, 69), 78) + acorde(4, 4, (36, 55, 62, 64, 72), 80), 66)), 8.8
def sino():
    n = []
    for i, ac in enumerate([(64, 71, 76, 78), (61, 69, 76, 81), (62, 69, 74, 78)]):
        n += [(2 * i + j * .25, .5, ac[k], 96 - 4 * (j % 2) - (j > 3) * 6) for j, k in enumerate((0, 1, 2, 3, 2, 1, 2, 1))]
    return notas(hum(n + acorde(6, 2, (57, 64, 73, 81), 90, .06), 92)) + pedal([2, 4, 6], 92, 9), 6.8
def solo():
    n = [(0, 1, 69, 96), (.98, .5, 72, 90), (1.46, .5, 74, 92), (1.94, 1.55, 76, 104), (3.45, .3, 79, 98), (3.7, .3, 76, 92), (3.95, .55, 74, 92), (4.48, .5, 72, 90), (4.96, .5, 69, 88), (5.44, 2.6, 74, 100)]
    b = 60 / 88; return notas(hum(n, 88)) + [(6.1 * b, "mod", .35), (8 * b, "mod", 0.0), (5.44 * b, "bend", -1.5), (5.5 * b, "bend", -1.0), (5.56 * b, "bend", -.5), (5.62 * b, "bend", 0.0)], 6.4
def corinho():                                # animado, colcheias cheias
    bpm, n = 138, []
    for i, (b, ac) in enumerate([(43, (59, 62, 67)), (40, (59, 64, 67)), (36, (60, 64, 67)), (38, (57, 62, 66)), (36, (60, 64, 67)), (38, (62, 66, 69))]):
        t = 4 * i; a = ac
        n += [(t, .9, b, 100), (t + 1.5, .4, b + 7, 84), (t + 2, .9, b + 12, 92), (t + 3, .5, b + 7, 84)]
        for s, d in ((0, .45), (1, .4), (1.5, .4), (2.5, .9), (3.5, .4)): n += acorde(t + s, d, a, 96)
    return notas(hum(n + acorde(24, 2.4, (43, 55, 62, 67, 71, 79), 108), bpm)), 12.0
def hino():                                   # coral a quatro vozes, original
    bpm = 92; v = [(0, 1, (50, 57, 65, 74)), (1, 1, (49, 57, 64, 76)), (2, 1, (50, 57, 65, 77)), (3, 1, (46, 58, 65, 74)), (4, 1.5, (43, 58, 62, 79)), (5.5, .5, (45, 57, 64, 77)), (6, 2, (45, 57, 61, 76)),
        (8, 1, (46, 58, 65, 77)), (9, 1, (48, 57, 64, 76)), (10, 1, (41, 57, 65, 72)), (11, 1, (43, 58, 62, 74)), (12, 2, (45, 57, 62, 77)), (14, 1, (45, 55, 61, 76)), (15, 4, (38, 57, 62, 66, 74))]
    n = []
    for t, d, ac in v: n += acorde(t, d * .99, ac, 86)
    return notas(hum(n, bpm)) + pedal([a[0] for a in v[1:]], bpm, 18), 13.0
def ministracao():
    bpm, n = 73, []
    for i, (b, ac, mel) in enumerate([(41, (57, 60, 67), [(0, 72), (1, 69), (2, 67), (3, 69)]), (36, (55, 62, 64), [(0, 67), (2, 71), (3, 72)]), (43, (55, 59, 62), [(0, 74), (1.5, 72), (2, 71), (3, 67)]), (45, (55, 60, 64), [(0, 76), (2, 72), (3, 74)])]):
        t = 4 * i; n += [(t, 3.8, b, 72), (t + 1, 2.8, b + 7, 50), (t + 2, 1.8, b + 12, 54)] + acorde(t + .5, 3.3, ac, 50, .5) + [(t + a, .95, m, 82) for a, m in mel]
    return notas(hum(n + acorde(16, 3, (41, 53, 60, 67, 72, 76), 76, .05), bpm)) + pedal([4, 8, 12, 16], bpm, 18.5), 15.6

def louvor():                                 # a mesma frase para 1, 2, 3 e 4 camadas
    bpm, n = 74, []
    for i, (b, ac, mel) in enumerate([(43, (55, 59, 62, 67), [(0, 74), (1.5, 76), (2, 74), (3, 71)]), (40, (55, 59, 64), [(0, 71), (1, 74), (2, 76), (3, 78)]),
                                      (36, (55, 60, 64), [(0, 79), (1.5, 78), (2, 76), (3, 74)]), (38, (57, 62, 66), [(0, 74), (2, 78)])]):
        t = 4 * i; n += [(t, 3.9, b, 86), (t + 2, 1.9, b + 12, 64)] + acorde(t, 1.9, ac, 74, .012) + acorde(t + 2, 1.9, ac, 68, .012) + [(t + a, 1.4, k, 94) for a, k in mel]
    return notas(hum(n, bpm)) + pedal([2, 4, 6, 8, 10, 12, 14], bpm, 15.8), 13.6

def fecho(x, d=.45):
    k = int(d * FS); x[-k:] *= np.cos(np.linspace(0, np.pi / 2, k))[:, None] ** 2; return x
def mp3(x, saida, titulo):
    x = x * .89 / abs(x).max(); w = Path(tempfile.mkdtemp()) / "demo.wav"; grava(x, w)
    print("duracao %.1f s, LUFS %.1f, pico %.2f" % (len(x) / FS, lufs(x), abs(x).max()))
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", str(w), "-codec:a", "libmp3lame", "-b:a", "256k", "-metadata", "title=" + titulo, str(saida)], check=True)

# o que faltava no acorde: (nome, camadas, volumes, notas, pedal ate, fim, quando olhar)
def baixo_no_pedal():
    a = (55, 60, 64, 67, 72, 76, 79, 84, 88, 91, 96, 84, 72, 60)
    return notas([(0, .3, 36, 90), (0, .3, 43, 90)] + [(.3 + .3 * i, .28, a[i % 14], 80) for i in range(18)]) + [(.05, "pedal", 0, 1), (6.4, "pedal", 0, 0)], 7.4, 4.2
def acorde_cheio():
    v = [(38, 45, 50, 54, 57, 62, 66, 69, 74), (41, 48, 53, 57, 60, 65, 69, 72)]
    return notas([(2.9 * i, 2.8, k, 84) for i, ac in enumerate(v) for k in ac]), 6.8, 2.5
def orgao_dez():
    v = [(36, 43, 48, 52, 55, 60, 64, 67, 72, 76), (41, 48, 53, 57, 60, 65, 69, 72, 77, 81)]
    return notas([(2.6 * i, 2.5, k, 90) for i, ac in enumerate(v) for k in ac]), 6.2, 2.2
def compara(saida, antes):
    """cada trecho duas vezes: o motor da pasta `antes` e o atual, com o mesmo ganho"""
    M = [("0.3.1", abre(motor=Path(antes))), ("0.4", abre())]; partes = []; t = 0
    for nome, ts, niv, f in [("a. baixo no pedal", (PIANO, PAD, ARCOS, SINO), (.72, .32, .21, .06), baixo_no_pedal),
                             ("b. acorde cheio com terca", (PIANO, METAIS, ARCOS, PAD), (.35, .4, .6, .65), acorde_cheio),
                             ("c. orgao principal, dez teclas", (ORGAO, PIANO, METAIS, ARCOS), (.7, .35, .3, .4), orgao_dez)]:
        for v, m in M:
            zera(m, *ts, reverb=.4)
            for p, k in enumerate(niv): m.mt_nivel(p, k)
            ev, d, olha = f(); x = [toca(m, [e for e in ev if e[0] < olha], olha)]; s = [soando(m, p) for p in range(4)]
            x = fecho(np.concatenate(x + [toca(m, [(e[0] - olha, *e[1:]) for e in ev if e[0] >= olha], d - olha)]))
            print("%d:%04.1f  %-32s %-5s aos %.1f s soam: %s" % (t // 60, t % 60, nome, v, olha, " | ".join(CURTO[k] + " " + ",".join(map(str, n)) for k, n in zip(ts, s))))
            partes += [x, np.zeros((int(.5 * FS), 2))]; t += d + .5
    mp3(np.concatenate(partes), saida, "SNT37 0.4: antes e depois")

if __name__ == "__main__":
    if len(sys.argv) > 2: compara(Path(sys.argv[1]), sys.argv[2]); sys.exit()
    # som_demo.py SAIDA.mp3. Um ganho so para o arquivo todo: a diferenca de volume entre 1 e 4 camadas e a do aparelho
    saida = Path(sys.argv[1]); m = abre(); P, E, A, V = PIANO, ELETRICO, ARCOS, PAD
    NIV = {PIANO: .75, ELETRICO: .45, ARCOS: .50, PAD: .60, ORGAO: .50, METAIS: .40, SINO: .40}
    CENAS = [("1 camada: Piano", (P,), louvor), ("2 camadas: + Eletrico", (P, E), louvor), ("3 camadas: + Arcos", (P, E, A), louvor), ("4 camadas: + Pad", (P, E, A, V), louvor),
             ("ministracao, 4 camadas", (P, E, A, V), ministracao), ("hino, 4: Piano + Orgao + Arcos + Metais", (P, ORGAO, A, METAIS), hino)]
    partes = []; t = 0
    for nome, ts, f in CENAS:
        R.seed(37); zera(m, *ts, reverb=.6)
        for p, k in enumerate(ts): m.mt_nivel(p, NIV[k])
        ev, d = f(); x = toca(m, ev, d); k = int(.45 * FS); x[-k:] *= np.cos(np.linspace(0, np.pi / 2, k))[:, None] ** 2
        print("%d:%04.1f  %-42s LUFS %.1f  pico %.2f" % (t // 60, t % 60, nome, lufs(x), abs(x).max())); partes += [x, np.zeros((int(.25 * FS), 2))]; t += d + .25
    mp3(np.concatenate(partes), saida, "SNT37: quatro camadas")
