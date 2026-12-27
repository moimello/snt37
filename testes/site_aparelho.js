// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 autores do SNT37
// Um SMK-37 Pro falso no lugar do Web MIDI, para testar a pagina de instalacao. Faz o que o aparelho faz, na ordem em que
// faz (base/bsp/chip/ota.c e base/bsp/loader/ldr_core.c): responde a identidade, le o pacote por pedidos, guarda o gravador,
// reinicia nele, confere o pacote inteiro, grava a area do app setor por setor, limpa o registro e reinicia no app novo.
(() => {
  const cfg = window.__cfg;                                   // { identidade, cortaNo, cortaNaPrimeira }
  const st0 = window.setTimeout.bind(window);
  window.setTimeout = (f, ms = 0, ...a) => st0(f, ms / 25, ...a);  // o relogio da pagina 25 vezes mais rapido
  const flash = new Uint8Array(0x100000);
  for (let i = 0, x = 12345; i < flash.length; i++) { x = (x * 1103515245 + 12345) >>> 0; flash[i] = x >>> 16; }
  // o registro de calibracao: 53 curvas de cinco pontos crescentes e a marca (cfg.semTrim: estragado)
  for (let i = 0; i < 53; i++) for (let j = 0; j < 5; j++) { const v = 40 + i + 200 * j; flash[0xC1008 + i * 10 + 2 * j] = v & 255; flash[0xC1009 + i * 10 + 2 * j] = v >> 8; }
  [..."trimdat\0"].forEach((c, i) => { flash[0xC1224 + i] = c.charCodeAt(0); });
  if (cfg.semTrim) flash[0xC1224] ^= 1;
  for (let i = 0xBB000; i < 0xC0000; i++) flash[i] = 0xFF;    // a area de preparo, vazia
  const ap = window.__ap = { flash, antes: flash.slice(), id: cfg.identidade, pedidos: 0, atualizacoes: 0, fora: [], fases: [], gravados: [] };

  const pack = (d) => { const o = []; let a = 0, n = 0; for (const b of d) { a |= b << n; n += 8; while (n >= 7) { o.push(a & 127); a >>>= 7; n -= 7; } } if (n) o.push(a & 127); return o; };
  const unpack = (d) => { const o = []; let a = 0, n = 0; for (const b of d) { a |= (b & 127) << n; n += 7; while (n >= 8) { o.push(a & 255); a >>>= 8; n -= 8; } } return o; };
  const crc = (d, c = 0) => { for (const b of d) { c ^= b << 8; for (let k = 0; k < 8; k++) c = c & 0x8000 ? ((c << 1) ^ 0x1021) & 0xFFFF : (c << 1) & 0xFFFF; } return c; };
  const enc = (d) => { let k = 0xFFFF; return d.map((b) => { const r = b ^ (k & 255); k = ((k << 1) ^ (k & 0x8000 ? 0x1021 : 0)) & 0xFFFF; return r; }); };
  const u16 = (d, i) => d[i] | d[i + 1] << 8, u32 = (d, i) => (d[i] | d[i + 1] << 8 | d[i + 2] << 16 | d[i + 3] << 24) >>> 0;

  const ouvintes = {};
  const porta = (tipo) => ({ id: tipo, type: tipo, name: "", state: "connected", onmidimessage: null, open: async () => {}, close: async () => {} });
  const entrada = porta("input"), saida = porta("output");
  let presente = true, espera = null;
  const acesso = {
    get inputs() { return new Map(presente ? [["i", entrada]] : []); },
    get outputs() { return new Map(presente ? [["o", saida]] : []); }, sysexEnabled: true,
  };
  Object.defineProperty(navigator, "requestMIDIAccess", { value: async (o) => { if (!o || !o.sysex) throw new Error("sem sysex"); return acesso; } });

  const nome = () => { entrada.name = saida.name = ap.id.startsWith("ota-") ? "Felucca Update" : ap.id.startsWith("FM-1") ? "FM-1 Midi" : `${ap.id.split("_")[0]} Midi`; };
  const manda = (cmd, corpo) => {
    const s = corpo.reduce((a, b) => a + b, 0), f = [0xF0, ...pack([0, 0x59, cmd, corpo.length, 0, 0, ...corpo, ~s & 255]), 0xF7];
    st0(() => { if (presente && entrada.onmidimessage) entrada.onmidimessage({ data: new Uint8Array(f) }); }, 0);
  };
  saida.send = (b) => {
    if (!presente) throw new Error("InvalidStateError");
    b = [...b];
    if (b[0] !== 0xF0 || b[b.length - 1] !== 0xF7) throw new Error("mensagem quebrada");
    if (b.length === 6 && b[1] === 0x22 && b[2] === 0x24 && b[3] === 0x35 && b[4] === 0x7F) {
      ap.atualizacoes++;
      if (!ap.rodando) { ap.rodando = true; st0(sessao, 0); }
      return;
    }
    if (b[1] === 0x7D) {                                      // a copia: responde app/copia.c, compilado (site_testes.py)
      ap.copias = (ap.copias || 0) + 1;
      if (cfg.cortaCopia && ap.copias === cfg.cortaCopia) { some(); return; }
      if (cfg.perde && ap.copias % cfg.perde === 0) return;   // mensagens que se perdem ou chegam tortas
      window.__copia(b).then((r) => {
        if (!r) return;
        if (cfg.torce && ap.copias % cfg.torce === 0) r[20 % r.length] ^= 1;
        if (presente && entrada.onmidimessage) entrada.onmidimessage({ data: new Uint8Array(r) });
      });
      return;
    }
    const d = unpack(b.slice(1, -1));
    if (d[0] !== 0 || d[1] !== 0x59) return;
    let s = 0;
    for (let i = 6; i + 1 < d.length; i++) s += d[i];
    if ((~s & 255) !== d[d.length - 1]) return;
    if (d[2] === 0x11 && d.length === 7) { const t = [...ap.id].map((c) => c.charCodeAt(0)); while (t.length < 27) t.push(0); manda(0x11, t); }
    if (d[2] === 0x30 && espera && u32(d, 7) === espera.addr && (d[11] | d[12] << 8 | d[13] << 16) === espera.len && d.length === espera.len + 15) {
      const e = espera; espera = null; e.ok(d.slice(14, -1));
    }
  };
  const some = () => { presente = false; entrada.state = saida.state = "disconnected"; espera = null; };
  const volta = () => { presente = true; entrada.state = saida.state = "connected"; nome(); };
  window.__religa = volta;
  const le = (addr, len) => new Promise((ok, nao) => {
    ap.pedidos++;
    if (cfg.cortaNo && ap.pedidos === cfg.cortaNo) { some(); nao(new Error("cabo")); return; }
    espera = { addr, len, ok };
    const q = [0, addr & 255, addr >>> 8 & 255, addr >>> 16 & 255, addr >>> 24 & 255, len & 255, len >> 8, 0];
    manda(0x30, q);
  });
  const apaga = (o) => { if (o < 0x4000 || (o >= 0xC0000)) ap.fora.push(o); flash.fill(0xFF, o, o + 0x1000); };
  const grava = (o, d) => { if (o < 0x4000 || o + d.length > 0xC0000) ap.fora.push(o); d.forEach((b, i) => { flash[o + i] &= b; }); };

  async function ufw() {
    let h = [...await le(0, 512), ...await le(512, 512)];
    const cab = enc(h.slice(0, 64)), n = u16(cab, 8);
    if (crc(cab.slice(2)) !== u16(cab, 0) || crc(h.slice(64, 64 + n * 80)) !== u16(cab, 2)) throw new Error("UFW");
    const e = {};
    for (let i = 0; i < n; i++) { const x = enc(h.slice(64 + i * 80, 144 + i * 80)); e[u16(x, 0)] = { crc: u16(x, 4), off: u32(x, 8), len: u32(x, 12) }; }
    return e;
  }
  async function sessao() {
    try {
      if (!ap.id.startsWith("ota-")) {                        // o app: prepara o gravador e reinicia nele
        ap.fases.push("app");
        const e = await ufw(), fl = e[0], ota = e[100];
        if (fl.len !== 0x9D000) throw new Error("pacote de outra placa");
        for (let o = 0xBB000; o < 0xC0000; o += 0x1000) apaga(o);
        const corpo = [];
        const cab = await le(ota.off, 512);
        for (let i = 0; i < ota.len - 32; i += 512) corpo.push(...await le(ota.off + 32 + i, Math.min(512, ota.len - 32 - i)));
        if (crc(corpo) !== u16(cab, 2)) throw new Error("CRC do gravador");
        grava(0xBB020, corpo);
        if (String.fromCharCode(...(await le(0xE0000000, 8)).slice(0, 7)) !== "success") throw new Error("sem confirmacao");
        some();
        st0(() => { ap.id = "ota-SMK-37 Pro_900"; ap.rodando = false; volta(); }, 200);
        return;
      }
      ap.fases.push("gravador");
      const e = await ufw(), fl = e[0];
      await le(fl.off + 0x4000, 32);
      let c = 0;
      for (let i = 0; i < fl.len; i += 512) c = crc(await le(fl.off + i, 512), c);
      if (c !== fl.crc) throw new Error("CRC do flash.bin");
      for (let s = 0x4000; s < 0x9D000; s += 0x1000) {
        const sec = [];
        for (let k = 0; k < 0x1000; k += 512) sec.push(...await le(fl.off + s + k, 512));
        if (sec.some((b, i) => b !== flash[s + i])) { apaga(s); grava(s, sec); ap.gravados.push(s); }
      }
      await le(0xF0000000, 8);
      for (let o = 0xBB000; o < 0xC0000; o += 0x1000) apaga(o);
      some();
      st0(() => { ap.id = cfg.depois; ap.rodando = false; volta(); }, 200);
    } catch (err) { ap.erro = String(err); ap.rodando = false; }
  }
  nome();
})();
