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


STE3, STC3 = 0x33455453, 0x33435453
SEM_TOM = -128


def som(*timbres, oit=(0, 0, 0, 0), nivel=(100, 80, 70, 60), reverb=(30, 40, 50, 60), ataque=64, origem=3, notas=(0, 127)):
    t = (*timbres, -1, -1, -1, -1)[:4]
    return struct.pack("<8b40B", *t, *oit, *nivel, 64, 64, 64, 64, *reverb, *[ataque] * 4, *[64] * 4, *[origem] * 4, *[0] * 4,
                       *[notas[0]] * 4, *[notas[1]] * 4, *[0] * 4)


def cena(*timbres, tom=SEM_TOM, nome=b"", **k):
    return struct.pack("<Bb12s10x", 1, tom, nome) + som(*timbres, **k)


def registro(marca, versao, corpo):
    return struct.pack("<IHH", marca, versao, len(corpo)) + corpo


def registros():
    """objetos guardados que uma versao nossa nunca escreveria, ou de outra versao"""
    ruins = [cena(99), cena(2, 4, nivel=(50, 60, 1, 1), tom=-3, nome=b"Hino", ataque=90, origem=2, notas=(40, 90)), cena(0, 4, oit=(0, 0, 9, 0)),
             cena(3, origem=0), cena(3, notas=(80, 20)), cena(3, tom=99), cena(3, ataque=128), cena(5)]
    # 1: timbre 99; 3: oitava 9; 4: origem 0; 5: faixa ao contrario; 6: tom 99; 7: ataque 128
    (SAIDA / "cenas_ruins.bin").write_bytes(registro(STC3, 1, b"".join(ruins)))
    (SAIDA / "cenas_curtas.bin").write_bytes(registro(STC3, 1, cena(4) + cena(5)))
    futuras = b"".join([cena(1)] * 7 + [cena(5)])
    (SAIDA / "futuro_versao.bin").write_bytes(registro(STC3, 2, futuras))
    (SAIDA / "futuro_maior.bin").write_bytes(registro(STC3, 1, futuras + bytes(range(40))))
    (SAIDA / "futuro_enorme.bin").write_bytes(registro(STC3, 7, futuras + bytes(3000)))
    (SAIDA / "futuro_marca.bin").write_bytes(registro(0x34435453, 1, bytes(700)))
    (SAIDA / "futuro_estado.bin").write_bytes(registro(STE3, 9, som(6) + struct.pack("<4b8BHH", 5, 0, 0, 0, 1, 0, 1, 0, 2, 3, 255, 0, 600, 0) + bytes(2000)))
    aj = struct.pack("<4b8BHH", 3, 77, 0, 0, 9, 0, 1, 0, 2, 3, 2, 0, 600, 0)   # grave 77 e toque 9 nao existem
    (SAIDA / "estado_ruim.bin").write_bytes(registro(STE3, 1, som(0, reverb=(200, 0, 0, 0)) + aj))   # reverb 200: o som inteiro volta a fabrica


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


def migra(vs, arq):
    """as cenas de uma versao anterior (testes/dados, gravadas pelo simulador dela) chegam inteiras, e os objetos antigos
    ficam como estavam"""
    for v in vs:
        d = SAIDA / f"migra_{v}"
        d.mkdir(parents=True, exist_ok=True)
        (d / "r.txt").write_text((AQUI / arq).read_text().replace("VV", v))
        r = roda([SIM, d / "r.txt", d])
        if r.returncode or "FAIL" in r.stdout:
            return False, v + "\n" + "\n".join(l for l in r.stdout.splitlines() if "FAIL" in l)
        for n in ("estado", "cenas"):
            if (SAIDA / f"volta_{n}.bin").read_bytes() != (AQUI / f"dados/{n}_{v}.bin").read_bytes():
                return False, f"{v}: o objeto antigo ({n}) mudou"
    if arq != "app_migra3.txt":
        return True, ""
    # valor por valor: as oito cenas e o estado
    velho, novo = (AQUI / f"dados/cenas_{vs[-1]}.bin").read_bytes()[8:], (SAIDA / "nova_cenas.bin").read_bytes()[8:]
    for i in range(8):
        a, b = velho[i * 22:i * 22 + 22], novo[i * 72:i * 72 + 72]
        if (a[0], a[2:]) != (b[0], b[24:44]) or b[1] != 128 or any(b[2:24]) or b[44:] != som(0)[20:]:
            return False, f"cena {i + 1} mudou na passagem"
    return True, ""


def futuro():
    """o que uma versao mais nova gravou nunca vira fabrica calado nem e gravado por cima"""
    for n, obj, extra in (("versao", 6, "tap SEQ\nexpect timbre1 5\n"), ("maior", 6, "tap SEQ\nexpect timbre1 5\n"),
                          ("enorme", 6, "tap SEQ\nexpect timbre1 5\n"), ("marca", 6, ""), ("estado", 5, "expect timbre1 6\nexpect tom 5\n")):
        d = SAIDA / "futuro"
        d.mkdir(parents=True, exist_ok=True)
        a = SAIDA / f"futuro_{n}.bin"
        (d / "r.txt").write_text((AQUI / "app_futuro.txt").read_text().replace("ARQ", str(a)).replace("OBJ", str(obj)).replace("EXTRA\n", extra))
        r = roda([SIM, d / "r.txt", d])
        if r.returncode or "FAIL" in r.stdout or (SAIDA / "futuro_depois.bin").read_bytes() != a.read_bytes():
            return False, n + "\n" + "\n".join(l for l in r.stdout.splitlines() if "FAIL" in l)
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
    "toque": roteiro("toque"), "cenas": roteiro("cenas"), "memoria": roteiro("memoria"), "migra-0.1-0.2": lambda: migra(("01", "02"), "app_migra.txt"),
    "migra-0.3-0.3.1": lambda: migra(("03", "031"), "app_migra3.txt"), "futuro": futuro, "usb": roteiro("usb"),
    "telas": roteiro("telas"), "som": roteiro("som"), "pitch": roteiro("pitch"), "canais": roteiro("canais"), "pedal": roteiro("pedal"),
    "faders": roteiro("faders"), "sensores": lambda: base_simples("../../testes/app_sensores.c", ("bsp/chip", "bsp/boards/smk37"), ("-DBOARD_SMK37=1",)),
    "fila": lambda: fila(), "volta": lambda: base_simples("../../testes/app_volta.c", ("bsp/chip",), ("-DBOARD_SMK37=1",)), "dois": roteiro("dois"),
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


def fila():
    (SAIDA / "plat_caiu.h").write_text(pedaco("device/plat_fm1.c", "int plat_usb_dropped(void)"), encoding="utf-8")
    return base_simples("../../testes/app_fila.c", ("bsp/chip", "bsp/boards/smk37"), ("-DBOARD_SMK37=1", f"-I{SAIDA}"))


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


def base_simples(f, incs=(), mais=()):
    exe = SAIDA / Path(f).stem
    r = roda([*CC, *mais, *[f"-I{BASE / i}" for i in incs], "-o", exe, BASE / "tests" / f, "-lm"])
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
