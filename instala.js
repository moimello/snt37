// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 autores do SNT37
import { Updater } from "./fm1ota.js";                 // fm1-base, MPL-2.0
import { productOf, logicalImage } from "./fm1pkg.js"; // fm1-base, MPL-2.0
import { decide, pedidosDoGravador, TAMANHO_FLASH } from "./decide.js";

const $ = (id) => document.getElementById(id);
let pacote = null, decisao = null, emCurso = false;

function estado(tom, titulo, texto) {
  $("estado").dataset.tom = tom;
  $("v-titulo").textContent = titulo;
  $("v-texto").textContent = texto;
}
function registra(t) { $("registro").textContent += `${new Date().toLocaleTimeString("pt-BR")} ${t}\n`; }
function aviso(t) { $("aviso").textContent = t; }
function botoes() {
  $("conectar").disabled = emCurso || !pacote;
  $("instalar").hidden = !decisao || decisao.acao === "recusar";
  $("instalar").textContent = decisao && decisao.acao === "retomar" ? "Retomar" : "Li o aviso, instalar";
  $("instalar").disabled = emCurso || !decisao;
  $("conectar").hidden = emCurso || !$("instalar").hidden;    // um botao de cada vez
}

const FALHAS = {
  notfound: ["Não achei", "Nenhum SMK-37 Pro respondeu. Confira se o cabo é de dados e feche outros programas de MIDI. Se o SNT37 já estiver instalado, aperte GLOBE até a tela dizer Computador."],
  model: ["Outro modelo", "O aparelho em modo de atualização não é um SMK-37 Pro. Nada foi gravado."],
  stopped: ["Parou", "O aparelho parou de responder. Desligue, ligue e aperte Procurar: a página mostra se dá para instalar ou retomar."],
  lost: ["Cabo solto", "A ligação USB caiu. Ligue o cabo de novo e aperte Procurar."],
  noloader: ["Falta terminar", "O aparelho entrou em modo de atualização e ainda não apareceu. Tire e ponha o cabo, aperte Procurar e depois Retomar."],
  noreturn: ["Gravado", "A gravação terminou, mas o aparelho não voltou sozinho. Desligue e ligue."],
  mismatch: ["Confira", "A gravação terminou, mas o aparelho informa outra versão: "],
  badreq: ["Parou", "O aparelho pediu dados que não existem no pacote. Nada mais foi enviado."],
};
function falhou(e) {
  registra(String((e && e.stack) || e));
  const [t, x] = FALHAS[e && e.code] || ["Erro", (e && e.message) || "Falha desconhecida."];
  estado("alerta", t, x + (e && e.code === "mismatch" ? e.detail : ""));
}

async function carrega() {
  if (!navigator.requestMIDIAccess) {
    estado("alerta", "Outro navegador", "Este navegador não tem Web MIDI. Abra a página no Chrome ou no Edge, em um computador.");
    return;
  }
  try {
    let meta, bruto;
    const junto = document.getElementById("pacote-junto");      // a versao de um arquivo so (site/monta.py)
    if (junto) {
      meta = JSON.parse(junto.dataset.meta);
      bruto = Uint8Array.from(atob(junto.textContent.trim()), (c) => c.charCodeAt(0));
    } else {
      meta = await (await fetch("pacote.json", { cache: "no-store" })).json();
      const r = await fetch(meta.arquivo, { cache: "no-store" });
      if (!r.ok) throw new Error(`${meta.arquivo}: HTTP ${r.status}`);
      bruto = new Uint8Array(await r.arrayBuffer());
    }
    const soma = [...new Uint8Array(await crypto.subtle.digest("SHA-256", bruto))].map((b) => b.toString(16).padStart(2, "0")).join("");
    if (soma !== meta.sha256 || productOf(bruto) !== meta.produto) throw new Error("o pacote chegou diferente do publicado");
    pacote = { ...meta, imagem: logicalImage(bruto) };
    $("versao").textContent = meta.versao;
    $("soma").textContent = soma;
    registra(`pacote ${meta.arquivo}, ${bruto.length} bytes, ${meta.produto}`);
  } catch (e) {
    registra(String(e));
    estado("alerta", "Pacote ruim", "O arquivo do SNT37 não carregou direito. Recarregue a página.");
  }
  botoes();
}

async function midi() {
  try { return await navigator.requestMIDIAccess({ sysex: true }); }
  catch (_) {
    estado("alerta", "Sem licença", "O navegador não liberou o MIDI. Libere no ícone ao lado do endereço e tente de novo.");
    return null;
  }
}

$("conectar").addEventListener("click", async () => {
  aviso(""); decisao = null; $("barra").hidden = true;
  estado("gelo", "Procurando", "Perguntando quem está na porta USB.");
  $("conectar").disabled = true; $("instalar").hidden = true;
  const acesso = await midi();
  if (acesso) {
    const achado = await new Updater(acesso, registra).find();
    if (!achado) falhou({ code: "notfound" });
    else {
      achado.link.close();
      registra(`respondeu: ${achado.id.text} em "${achado.name}"`);
      decisao = decide(achado.id, pacote.produto);
      estado(decisao.acao === "recusar" ? "alerta" : decisao.atencao ? "gelo" : "ambar", decisao.titulo, decisao.texto);
    }
  }
  botoes();
});

window.addEventListener("beforeunload", (e) => { if (emCurso) { e.preventDefault(); e.returnValue = ""; } });

$("instalar").addEventListener("click", async () => {
  const retoma = decisao.acao === "retomar", acesso = await midi();
  if (!acesso) return;
  emCurso = true; botoes();
  aviso("Não tire o cabo nem desligue o aparelho.");
  const total = pedidosDoGravador(TAMANHO_FLASH), barra = $("barra");
  barra.hidden = false; barra.value = 0;
  let ultimo = "";
  const passo = (k, n) => {
    if (k !== ultimo) { registra(k); ultimo = k; }
    if (k === "start") estado("ambar", "Conferindo", "O aparelho está lendo o pacote.");
    if (k === "verify") barra.value = Math.min(4, n / 6);
    if (k === "loader") estado("ambar", "Trocando", "O aparelho reinicia em modo de atualização.");
    if (k === "write") {
      const pct = Math.min(99, 4 + (95 * n) / total);
      if (n === 1 || pct >= barra.value + 1) {
        barra.value = pct;
        estado("ambar", `${Math.floor(pct)}%`, n < total / 2 ? "Conferindo o pacote inteiro antes de gravar." : "Gravando.");
      }
    }
    if (k === "reboot") estado("ambar", "Reiniciando", "Falta só o aparelho voltar.");
  };
  try {
    const u = new Updater(acesso, registra);
    if (retoma) {
      const ok = await u.resume(pacote.imagem, passo, pacote.produto);
      if (!ok) throw Object.assign(new Error("parou"), { code: "stopped" });
      estado("ambar", "Reiniciando", "Falta só o aparelho voltar.");
      const volta = await u.waitFor((id) => !/^ota-/i.test(id.model), 40000);
      if (!volta) throw Object.assign(new Error("não voltou"), { code: "noreturn" });
      volta.link.close();
      if (volta.id.text !== pacote.produto) throw Object.assign(new Error("outra versão"), { code: "mismatch", detail: volta.id.text });
    } else {
      await u.install(pacote.imagem, pacote.produto, passo);
    }
    barra.value = 100;
    estado("ambar", "Instalado", "O SNT37 está no aparelho. Pode tirar o cabo.");
    registra("instalado e conferido pela identidade");
  } catch (e) { falhou(e); }
  aviso(""); emCurso = false; decisao = null; botoes();
});

botoes();
carrega();
