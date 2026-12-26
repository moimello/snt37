# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 autores do SNT37
"""Calcula t_ganho (motor/timbres.h) para todos os timbres soarem com o mesmo LUFS na mesma frase, em nivel 0,64.
O solo e mono: usa uma melodia. Com --grava, escreve no arquivo."""
import re, sys
from som_comum import *
ALVO = -22.5
FR = [(2 * i, 1.95, n, v) for i, ac in enumerate([(48, 55, 64, 72), (45, 57, 64, 72), (41, 53, 60, 69), (43, 55, 62, 71)])
      for n, v in zip(ac, (82, 74, 78, 90))]
ME = [(i * .5, .52, n, 90) for i, n in enumerate([72, 74, 76, 79, 77, 76, 74, 72, 69, 72, 76, 74, 71, 67, 71, 74])]
def mede(m, t):
    zera(m, t); return lufs(toca(m, notas(ME if t == SOLO else FR), 8.0))
if __name__ == "__main__":
    m = abre(); p = RAIZ / "motor/timbres.h"; s = p.read_text()
    g = [float(x.rstrip("f")) for x in re.search(r"t_ganho\[MT_TIMBRES\] = \{(.*?)\}", s)[1].split(", ")]
    n = [mede(m, t) for t in range(8)]
    print("LUFS:", dict(zip(CURTO, np.round(n, 1))), "diferenca maxima %.1f LU" % (max(n) - min(n)))
    if "--grava" in sys.argv:
        g = [a * 10 ** ((ALVO - b) / 20) for a, b in zip(g, n)]
        p.write_text(re.sub(r"(t_ganho\[MT_TIMBRES\] = \{).*?\}", r"\g<1>" + ", ".join("%.3ff" % x for x in g) + "}", s))
        print("gravado", g)
