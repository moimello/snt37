// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 autores do SNT37
// A copia do aparelho: le, por SysEx, a parte nao cifrada da flash de um SNT37 0.4 ou mais novo (o protocolo esta em
// app/copia.c). So le: aqui nao ha pedido de apagar nem de gravar. O arquivo e montado neste computador e nao sai dele.

const QUEM = 1, LE = 2, CONFERE = 3;
const CERTO = 0, SOM = 2;
const SETOR = 4096, FIM_FLASH = 0x100000, INICIO = 0x9D000, CALIBRACAO = 0xC1000;
const espera = (ms) => new Promise((r) => setTimeout(r, ms));
const erro = (code, texto) => Object.assign(new Error(texto), { code });

export function crc32(d) {
  let c = 0xFFFFFFFF;
  for (const b of d) { c ^= b; for (let k = 0; k < 8; k++) c = (c >>> 1) ^ (c & 1 ? 0xEDB88320 : 0); }
  return ~c >>> 0;
}
const u32 = (d, i) => (d[i] | d[i + 1] << 8 | d[i + 2] << 16 | d[i + 3] << 24) >>> 0;

function pedido(op, etiqueta, end, n) {
  const c = [op, etiqueta, end & 127, end >> 7 & 127, end >> 14 & 127, n & 127, n >> 7 & 127];
  return [0xF0, 0x7D, 0x53, 0x4E, ...c, c.reduce((a, b) => a + b, 0) & 127, 0xF7];
}

// -> { situacao, dados } se for a resposta inteira deste pedido; senao null
function resposta(m, p) {
  if (m.length < 13 || m[0] !== 0xF0 || m[m.length - 1] !== 0xF7 || m[1] !== 0x7D || m[2] !== 0x53 || m[3] !== 0x4E) return null;
  if (m[4] !== (p[4] | 0x40) || m[5] !== p[5]) return null;
  for (let i = 0; i < 5; i++) if (m[7 + i] !== p[6 + i]) return null;
  const d = [];
  let a = 0, n = 0;
  for (const b of m.slice(12, -1)) { a |= b << n; n += 7; if (n >= 8) { d.push(a & 255); a >>>= 8; n -= 8; } }
  if (!d.length) return { situacao: m[6], dados: d };
  const dados = d.slice(0, -4);
  return d.length > 4 && crc32(dados) === u32(d, d.length - 4) ? { situacao: m[6], dados } : null;
}

// o registro de fabrica: a marca "trimdat" e as 53 curvas (16 pads, 37 teclas), cada uma com cinco pontos crescentes
export function calibracaoVale(faixa) {
  const r = faixa.subarray(CALIBRACAO - INICIO, CALIBRACAO - INICIO + 0x22C);
  if (String.fromCharCode(...r.subarray(0x224, 0x22C)) !== "trimdat\0") return false;
  for (let i = 0; i < 53; i++) {
    for (let j = 1; j < 5; j++) {
      const p = 8 + i * 10 + 2 * j;
      if ((r[p] | r[p + 1] << 8) <= (r[p - 2] | r[p - 1] << 8)) return false;
    }
  }
  return true;
}

// link: o de fm1ota.js. aoAndar(fracao, "le" | "som" | "confere"); parar(): true cancela
export async function leAparelho(link, aoAndar, parar, prazo = 10 * 60000) {
  const fim = Date.now() + prazo;
  let etiqueta = 0;
  async function pergunta(op, end, n, ms = 1000) {
    let mudas = 0, somDesde = 0;
    for (;;) {
      if (parar()) throw erro("cancelada", "cópia cancelada");
      if (Date.now() > fim) throw erro("prazo", "a cópia passou do prazo");
      etiqueta = etiqueta + 1 & 127;
      const p = pedido(op, etiqueta, end, n);
      link.drain();
      if (!link.send(p)) throw erro("lost", "a ligação caiu");
      const ate = Date.now() + ms;
      let r = null;
      while (!r && Date.now() < ate) {
        const m = await link.read(ate - Date.now());
        if (!m) break;
        r = resposta(m, p);
      }
      if (link.lost) throw erro("lost", "a ligação caiu");
      if (!r) { if (++mudas >= 5) throw erro(op === QUEM ? "semcopia" : "stopped", "sem resposta"); continue; }
      if (r.situacao === CERTO) return r.dados;
      if (r.situacao !== SOM) throw erro("leitura", `o aparelho não leu ${end.toString(16)} (${r.situacao})`);
      somDesde = somDesde || Date.now();
      if (Date.now() - somDesde > 120000) throw erro("som", "o som não parou");
      aoAndar(null, "som");
      await espera(400);
    }
  }
  const q = await pergunta(QUEM, 0, 0);
  if (q[0] !== 1 || u32(q, 1) !== INICIO || u32(q, 5) !== FIM_FLASH || !q[9]) throw erro("semcopia", "protocolo desconhecido");
  const bloco = q[9], faixa = new Uint8Array(FIM_FLASH - INICIO), total = faixa.length;
  for (let s = 0; s < total; s += SETOR) {
    for (let vez = 0; ; vez++) {
      for (let i = s; i < s + SETOR; i += bloco) {
        const n = Math.min(bloco, s + SETOR - i), d = await pergunta(LE, INICIO + i, n);
        if (d.length !== n) throw erro("leitura", "resposta de outro tamanho");
        faixa.set(d, i);
        aoAndar((i + n) / total * 0.95, "le");
      }
      // segunda passagem: o aparelho le o setor de novo e manda so a conta
      if (u32(await pergunta(CONFERE, INICIO + s, SETOR), 0) === crc32(faixa.subarray(s, s + SETOR))) break;
      if (vez >= 3) throw erro("leitura", `o setor ${(INICIO + s).toString(16)} leu diferente a cada vez`);
    }
  }
  // e tudo outra vez no fim: nada mudou enquanto se copiava
  for (let s = 0; s < total; s += SETOR) {
    if (u32(await pergunta(CONFERE, INICIO + s, SETOR), 0) !== crc32(faixa.subarray(s, s + SETOR))) throw erro("mudou", "a memória mudou durante a cópia");
    aoAndar(0.95 + 0.05 * (s + SETOR) / total, "confere");
  }
  return { faixa, versao: String.fromCharCode(...q.slice(11)), calibracaoEmUso: q[10] === 1 };
}

const hexa = (b) => [...new Uint8Array(b)].map((x) => x.toString(16).padStart(2, "0")).join("");

// -> { nome, texto, sha256, calibracao }: um arquivo de texto que se explica sozinho
export async function arquivoDaCopia(lida, identidade, quando = new Date()) {
  const sha256 = hexa(await crypto.subtle.digest("SHA-256", lida.faixa));
  const calibracao = calibracaoVale(lida.faixa);
  const z = (n) => String(n).padStart(2, "0");
  const data = `${quando.getFullYear()}-${z(quando.getMonth() + 1)}-${z(quando.getDate())}`, hora = `${z(quando.getHours())}h${z(quando.getMinutes())}`;
  let bin = "";
  for (let i = 0; i < lida.faixa.length; i += 8192) bin += String.fromCharCode(...lida.faixa.subarray(i, i + 8192));
  const texto = JSON.stringify({
    formato: "copia-snt37", formato_versao: 1,
    aviso: "Copia de seguranca de UM aparelho. Guarde em dois lugares. Nao publique: contem dados unicos dele. Nao serve para outro.",
    aparelho: identidade, snt37: lida.versao, data, hora,
    faixa: { inicio: "0x9D000", fim: "0xFFFFF", bytes: lida.faixa.length },
    fora_da_copia: "0x00000 a 0x9CFFF: o firmware, que fica cifrado",
    calibracao_de_fabrica: calibracao ? "reconhecida" : "nao reconhecida",
    calibracao_em_uso: lida.calibracaoEmUso ? "de fabrica" : "padrao",
    sha256, dados_base64: btoa(bin),
  }, null, 1) + "\n";
  // confere o arquivo pronto, como quem o abrisse depois
  const volta = Uint8Array.from(atob(JSON.parse(texto).dados_base64), (c) => c.charCodeAt(0));
  if (hexa(await crypto.subtle.digest("SHA-256", volta)) !== sha256) throw erro("arquivo", "o arquivo montado não confere");
  return { nome: `copia-smk37pro-${data}-${hora}-${sha256.slice(0, 8)}.json`, texto, sha256, calibracao };
}
