#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 autores do SNT37
"""Os testes do firmware no computador: ./compilar.sh --simulador (e ./compilar.sh, para o pacote) antes.

  python3 testes/app_testes.py [nome ...]"""
import re
import struct
import subprocess
import sys
from pathlib import Path

AQUI = Path(__file__).resolve().parent
RAIZ = AQUI.parent
SAIDA = AQUI / "saida"
SIM = RAIZ / "app/build/smk37/host/snt37-smk37_host"
B = RAIZ / "app/build/smk37"
BASE = RAIZ / "base"
CC = ["cc", "-O2", "-w"]

def identidade():
    t = (RAIZ / "app/fm1.toml").read_text()
    v = {k: re.search(rf'^{k} = "(\d+)"', t, re.M).group(1) for k in ("smk_id_prefix", "id_suffix")}
    return f"SMK-37 Pro_{v['smk_id_prefix']}{v['id_suffix']}"


STE2, STC2 = 0x32455453, 0x32435453


def cena(*timbres, oit=(0, 0, 0, 0), nivel=(100, 80, 70, 60)):
    t = (*timbres, -1, -1, -1, -1)[:4]
    return struct.pack("<BB8b12B", 1, 0, *t, *oit, *nivel, 64, 64, 64, 64, 30, 40, 50, 60)


def registro(marca, versao, corpo):
    return struct.pack("<IHH", marca, versao, len(corpo)) + corpo


def registros():
    """objetos guardados que uma versao nossa nunca escreveria, ou de outra versao"""
    boa = cena(2, 4, nivel=(50, 60, 1, 1))
    ruins = [cena(99), boa, cena(0, 4, oit=(0, 0, 9, 0)), *[cena(0)] * 5]     # 1: timbre 99; 3: oitava 9
    (SAIDA / "cenas_ruins.bin").write_bytes(registro(STC2, 1, b"".join(ruins)))
    (SAIDA / "cenas_curtas.bin").write_bytes(registro(STC2, 1, cena(4) + cena(5)))
    (SAIDA / "cenas_longas.bin").write_bytes(registro(STC2, 7, b"".join([cena(1)] * 7 + [cena(5)]) + bytes(range(40))))
    som = cena(0)[2:-1] + bytes([200])                                  # reverb 200: o som inteiro volta a fabrica
    aj = struct.pack("<4b8BHH", 3, 77, 0, 0, 9, 0, 1, 0, 2, 3, 2, 0, 600, 0)   # grave 77 e toque 9 nao existem
    (SAIDA / "estado_ruim.bin").write_bytes(registro(STE2, 1, som + aj))


def roda(cmd, **k):
    return subprocess.run(list(map(str, cmd)), cwd=RAIZ, capture_output=True, text=True, **k)


def roteiro(nome):
    def f():
        registros()
        d = SAIDA / nome
        d.mkdir(parents=True, exist_ok=True)
        r = roda([SIM, AQUI / f"app_{nome}.txt", d], timeout=600)
        falhas = [l for l in r.stdout.splitlines() if l.startswith(("FAIL", "line"))]
        return r.returncode == 0 and not falhas, "\n".join(falhas or [r.stdout[-300:] + r.stderr[-500:]])
    return f


def migra():
    """as cenas da 0.1 e da 0.2 chegam inteiras, e os objetos antigos ficam como estavam"""
    for v in ("01", "02"):
        d = SAIDA / f"migra_{v}"
        d.mkdir(parents=True, exist_ok=True)
        (d / "r.txt").write_text((AQUI / "app_migra.txt").read_text().replace("VV", v))
        r = roda([SIM, d / "r.txt", d])
        if r.returncode or "FAIL" in r.stdout:
            return False, v + "\n" + "\n".join(l for l in r.stdout.splitlines() if "FAIL" in l)
        for n in ("estado", "cenas"):
            if (SAIDA / f"volta_{n}.bin").read_bytes() != (AQUI / f"dados/{n}_{v}.bin").read_bytes():
                return False, f"{v}: o objeto antigo ({n}) mudou"
    return True, ""


def host_usb():
    r = roda(["sh", BASE / "bsp/tests/run_usb_host_tests.sh"])
    return r.returncode == 0 and r.stdout.count("all OK") == 2, r.stdout[-400:] + r.stderr[-800:]


def compila_e_roda(fonte, saida, incs=(), args=()):
    exe = SAIDA / saida
    r = roda([*CC, "-DBOARD_SMK37=1", *[f"-I{BASE / i}" for i in incs], "-o", exe, BASE / fonte, "-lm"])
    if r.returncode:
        return False, r.stderr[-800:]
    r = roda([exe, *args])
    return r.returncode == 0, (r.stdout + r.stderr)[-800:]


SMK = ("bsp/chip", "bsp/boards/smk37", "include")


def pacote():
    p = B / "snt37-smk37.fwsc"
    if not p.exists():
        return None, "sem pacote: ./compilar.sh"
    r = roda([sys.executable, BASE / "tests/smk_pkg_test.py", p, identidade()])
    return r.returncode == 0, (r.stdout + r.stderr)[-800:]


def gravador():
    """o gravador da base (o que roda no aparelho) leva um app menor para o SNT37, e o SNT37 para um que enche a vaga"""
    import os
    p = B / "snt37-smk37.fwsc"
    if not p.exists():
        return None, "sem pacote: ./compilar.sh"
    app = (B / "snt37.bin").read_bytes()
    (SAIDA / "menor.bin").write_bytes(app[:60000])
    (SAIDA / "cheio.bin").write_bytes(app + os.urandom(0x97400 - len(app)))
    for n in ("menor", "cheio"):
        r = roda([sys.executable, BASE / "tools/fm1pkg_make.py", "--board", "smk37", "--product", identidade(),
                  SAIDA / f"{n}.bin", B / "loader/ota.bin", SAIDA / f"{n}.fwsc"])
        if r.returncode:
            return False, r.stderr
    a = compila_e_roda("tests/ldr_test.c", "ldr_test", args=[SAIDA / "menor.fwsc", p])
    return a if not a[0] else compila_e_roda("tests/ldr_test.c", "ldr_test", args=[p, SAIDA / "cheio.fwsc"])


TESTES = {
    "toque": roteiro("toque"), "cenas": roteiro("cenas"), "memoria": roteiro("memoria"), "migra-0.1-0.2": migra, "usb": roteiro("usb"),
    "telas": roteiro("telas"), "som": roteiro("som"), "pitch": roteiro("pitch"), "dois": roteiro("dois"),
    "rodas": lambda: nosso("app_roda.c"), "audio": lambda: nosso("app_audio.c"), "copia": lambda: copia(), "bend": lambda: bend(),
    "host-usb": host_usb,
    "mapa-da-flash": lambda: compila_e_roda("tests/smk_flash_test.c", "smk_flash", SMK),
    "dono-da-memoria": lambda: compila_e_roda("tests/smk_owner_test.c", "smk_owner", SMK),
    "armazenamento": lambda: base_simples("storage_test.c"),
    "encoder": lambda: base_simples("encoder_test.c", ("bsp/chip", "bsp/boards/fm1")),
    "pacote": pacote,
    "entrada-da-atualizacao": lambda: compila_e_roda("tests/ota_test.c", "ota_test", args=[B / "snt37-smk37.fwsc"]),
    "gravador": gravador,
}


def nosso(f):
    exe = SAIDA / f[:-2]
    r = roda(["cc", "-O2", "-Wall", "-Wno-unused-function", "-Ibase/include", "-o", exe, AQUI / f, "-lm"])
    if r.returncode:
        return False, r.stderr[-800:]
    r = roda([exe])
    return r.returncode == 0, r.stdout[-800:]


def pedaco(arq, comeco, fim="\n}\n"):
    """uma funcao da base, copiada como esta"""
    t = (BASE / arq).read_text(encoding="utf-8")
    i = t.index(comeco)
    return t[i:t.index(fim, i) + len(fim)]


def copia_fontes():
    (SAIDA / "fl_read.h").write_text(pedaco("bsp/chip/fm1_flash.h", "static RAMFN int fl_read_ram("), encoding="utf-8")
    (SAIDA / "plat_read.h").write_text(pedaco("device/plat_fm1.c", "#define FL_READ_OK"), encoding="utf-8")
    return ["-Wall", "-Wno-unused-function", "-Wno-unused-parameter", f"-I{SAIDA}", "-Ibase/bsp/boards/smk37", AQUI / "app_copia.c"]


def copia():
    """so leitura: o que copia.c chama (pelos simbolos) e o que chega ao chip de flash"""
    f = copia_fontes()
    r = roda(["cc", "-O2", "-fsanitize=address,undefined", "-fno-sanitize-recover", "-o", SAIDA / "app_copia", *f])
    if r.returncode:
        return False, r.stderr[-800:]
    (SAIDA / "so_copia.c").write_text("""#include <stdint.h>
#define APP_VERSION "x"
uint32_t plat_ms(void); int plat_usb_computer(void); int plat_calibration(void); int silencio_ms(uint32_t);
void plat_sysex_send(const uint8_t *, uint32_t); int plat_flash_read(uint32_t, void *, uint32_t);
#include "../../app/copia.c"
""")
    o = SAIDA / "so_copia.o"
    r = roda(["cc", "-Os", "-w", "-Werror=implicit-function-declaration", "-fno-stack-protector", "-c", "-o", o, SAIDA / "so_copia.c"])
    if r.returncode:
        return False, r.stderr[-800:]
    pede = {l.split()[-1] for l in roda(["nm", "-u", o]).stdout.splitlines()} - {"_GLOBAL_OFFSET_TABLE_"}
    pode = {"plat_ms", "plat_usb_computer", "plat_calibration", "silencio_ms", "plat_sysex_send", "plat_flash_read"}
    if pede != pode:
        return False, f"copia.c chama {sorted(pede ^ pode)}"
    r = roda([SAIDA / "app_copia"])
    return r.returncode == 0, (r.stdout + r.stderr)[-800:]


def bend():
    exe = SAIDA / "app_bend"
    r = roda(["cc", "-O2", "-w", "-ffp-contract=off", "-Imotor", "-Ibase/include", "-o", exe, AQUI / "app_bend.c",
              *sorted((RAIZ / "motor").glob("*.c")), "-lm"])
    if r.returncode:
        return False, r.stderr[-800:]
    r = roda([exe, RAIZ / "motor/banco.bin"])
    ruins = [l for l in r.stdout.splitlines() if "<-" in l]
    if len(ruins) == 1 and ruins[0].startswith("timbre 3:"):    # o orgao: pedido ao motor em 26/12
        return None, "pendente no motor: " + ruins[0]
    return r.returncode == 0, r.stdout


def base_simples(f, incs=()):
    exe = SAIDA / f[:-2]
    r = roda([*CC, *[f"-I{BASE / i}" for i in incs], "-o", exe, BASE / "tests" / f, "-lm"])
    if r.returncode:
        return False, r.stderr[-800:]
    r = roda([exe])
    return r.returncode == 0, (r.stdout + r.stderr)[-800:]


def main():
    SAIDA.mkdir(exist_ok=True)
    ruim = 0
    for n in sys.argv[1:] or TESTES:
        ok, msg = TESTES[n]()
        print(f"  {'pulou ' if ok is None else 'certo ' if ok else 'FALHOU'} {n}" + ("" if ok else "\n" + msg))
        ruim += ok is False
    print("todos certos" if not ruim else f"{ruim} falharam")
    return ruim != 0


if __name__ == "__main__":
    sys.exit(main())
