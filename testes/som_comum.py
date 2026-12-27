# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 autores do SNT37
"""Compila o motor para o computador e o oferece ao Python: usado por todos os testes de som e pela demonstracao."""
import ctypes as C, os, re, subprocess, tempfile, wave
from pathlib import Path
import numpy as np
from scipy.signal import lfilter

RAIZ = Path(__file__).resolve().parent.parent
FS = 44100
PIANO, ELETRICO, ORGAO, METAIS, ARCOS, PAD, SINO, SOLO = range(8)
CURTO = ["piano", "eletrico", "orgao", "metais", "arcos", "pad", "sino", "solo"]


def abre(extra=(), banco=None, motor=None, folga=False):
    """compila e carrega. motor: pasta de outra versao; folga: sem limite de processador nem de vozes (a referencia do que nao falta)"""
    d = Path(tempfile.mkdtemp()); m_ = d / "motor"
    subprocess.run(["cp", "-r", str(motor or RAIZ / "motor"), str(m_)], check=True)
    if folga:
        f = m_ / "motor.c"; t = f.read_text(); t = re.sub(r"#define VOZES \d+", "#define VOZES 240", t); t = re.sub(r"#define PARTOS \d+", "#define PARTOS 200", t); f.write_text(t)
        extra = [*extra, "-DMT_ORCAMENTO=9999999"]
    (d / "olho.c").write_text((RAIZ / "testes/som_olho.c").read_text())
    so = d / "motor.so"
    subprocess.run(["gcc", "-std=c99", "-O2", "-ffp-contract=off", "-Wall", "-Wextra", "-Wdouble-promotion", "-Werror", "-Wno-error=unused-function",
                    "-shared", "-fPIC", "-DMT_CONTA", *extra, "-I", str(m_), str(d / "olho.c"), "-o", str(so)], check=True)
    m = C.CDLL(str(so))
    m.mt_nome.restype = C.c_char_p
    for f in ("mt_nivel", "mt_brilho", "mt_reverb", "mt_ataque", "mt_solta"):
        if hasattr(m, f): getattr(m, f).argtypes = [C.c_int, C.c_float]
    m.mt_eq.argtypes = [C.c_float] * 3
    m.mt_bend.argtypes = m.mt_mod.argtypes = [C.c_float]
    m.banco = (RAIZ / "motor/banco.bin").read_bytes() if banco is None else banco
    m.b32 = (C.c_uint32 * (len(m.banco) // 4 + 1)).from_buffer_copy(m.banco + bytes(8 - len(m.banco) % 4))
    inicia(m)
    return m


def soando(m, p):
    """as notas que a camada p ainda toca, presas ou no pedal"""
    b = (C.c_uint8 * 256)(); return sorted(b[:m.olho_soando(p, b)])


def inicia(m):
    m.mt_inicia(m.b32 if m.banco else None, len(m.banco))


def rende(m, seg):
    n = int(round(seg * FS))
    b = np.zeros((n, 2), np.int32)
    m.mt_render(b.ctypes.data_as(C.POINTER(C.c_int32)), n)
    return b.astype(np.float64) / 8388607.0


def zera(m, *timbres, reverb=0.5, nivel=0.64):
    """liga ate quatro partes; None: parte desligada"""
    inicia(m)
    for p, t in enumerate(timbres):
        if t is not None:
            m.mt_parte(p, t)
            m.mt_reverb(p, reverb)
            m.mt_nivel(p, nivel)


def toca(m, eventos, fim):
    """eventos: (tempo, funcao, *args); devolve o audio"""
    eventos = sorted(eventos, key=lambda e: e[0])
    out, t = [], 0
    for e in eventos + [(fim,)]:
        n = int(round(e[0] * FS))
        if n > t:
            out.append(rende(m, (n - t) / FS))
            t = n
        if len(e) > 1:
            getattr(m, "mt_" + e[1])(*e[2:])
    return np.concatenate(out)


def notas(lista, origem=0):
    """(tempo, dur, nota, vel) -> eventos"""
    r = []
    for t, d, n, v in lista:
        r += [(t, "nota", origem, n, v), (t + d, "nota", origem, n, 0)]
    return r


def lufs(x, porta=True):
    """ITU-R BS.1770, coeficientes recalculados para 44,1 kHz"""
    def pk(f0, Q, G):
        K = np.tan(np.pi * f0 / FS); Vh = 10 ** (G / 20); Vb = Vh ** 0.4996667741545416
        a0 = 1 + K / Q + K * K
        return ([(Vh + Vb * K / Q + K * K) / a0, 2 * (K * K - Vh) / a0, (Vh - Vb * K / Q + K * K) / a0],
                [1, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0])
    def hp(f0, Q):
        K = np.tan(np.pi * f0 / FS); a0 = 1 + K / Q + K * K
        return [1, -2, 1], [1, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0]
    y = lfilter(*hp(38.13547087602444, 0.5003270373238773),
                lfilter(*pk(1681.974450955533, 0.7071752369554196, 3.999843853973347), x, axis=0), axis=0)
    B, H = int(.4 * FS), int(.1 * FS)
    p = np.array([np.mean(y[i:i + B] ** 2, axis=0).sum() for i in range(0, max(1, len(y) - B), H)])
    l = -0.691 + 10 * np.log10(p + 1e-12)
    if porta:
        l1 = p[l > -70]
        if not len(l1): return -99.
        r = -0.691 + 10 * np.log10(l1.mean()) - 10
        l1 = p[(l > -70) & (l > r)]
        return float(-0.691 + 10 * np.log10(l1.mean()))
    return float(-0.691 + 10 * np.log10(p.mean()))


def grava(x, nome):
    with wave.open(str(nome), "wb") as w:
        w.setnchannels(2); w.setsampwidth(2); w.setframerate(FS)
        r = np.random.default_rng(1).random(x.shape) - np.random.default_rng(2).random(x.shape)
        w.writeframes((np.clip(x * 32767 + r, -32768, 32767)).astype("<i2").tobytes())
