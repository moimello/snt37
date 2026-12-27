// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 autores do SNT37
// O que fazer com o aparelho que respondeu. Separado da pagina para ser testado sozinho.

export const MODELO = "SMK-37 Pro";
export const VERSAO_MINIMA = 16;          // o V016 e o firmware original em que os pacotes desta familia foram conferidos

// id: { text, model, version } do aparelho; produto: a identidade do pacote ("SMK-37 Pro_370100")
//   { acao: "instalar" | "retomar" | "recusar", titulo, texto, atencao, copia }     copia: o aparelho sabe mandar a copia
export function decide(id, produto) {
  if (produto.split("_")[0] !== MODELO) return recusa("Pacote errado", "O arquivo desta página não é do SMK-37 Pro.");
  const gravador = /^ota-/i.test(id.model);
  const modelo = id.model.replace(/^ota-/i, "");
  if (modelo !== MODELO) {
    return recusa("Outro modelo", `Este aparelho é um ${modelo}. O SNT37 é só para o SMK-37 Pro.`);
  }
  if (gravador) {
    return { acao: "retomar", titulo: "Atualização pela metade", texto: "O aparelho está em modo de atualização. Aperte Retomar." };
  }
  const digitos = id.text.split("_").pop();
  if (id.text === produto) {
    return { acao: "instalar", titulo: "Já instalado", copia: true,
             texto: "Esta versão do SNT37 já está no aparelho. Se ainda não tem, salve agora uma cópia do aparelho." };
  }
  if (digitos === "000") {
    return { acao: "instalar", titulo: "Modo seguro", texto: "O firmware atual não conseguiu ligar. Instale para recuperar." };
  }
  if (digitos.length === 3 && digitos[0] === "0") {              // numeracao da M-VAVE: 011, 016...
    if (id.version < VERSAO_MINIMA) {
      return recusa("Firmware antigo", `O aparelho está no V${digitos}. Atualize antes para o V016 com o programa da M-VAVE.`);
    }
    if (id.version > VERSAO_MINIMA) {
      return { acao: "instalar", titulo: `Original V${digitos}`, atencao: true,
               texto: "Versão mais nova que o V016, a que foi testada. Se ela recusar o pacote, nada é gravado." };
    }
    return { acao: "instalar", titulo: "Original V016", 
             texto: "Pronto para instalar o SNT37. Daqui não dá para copiar o que está no aparelho antes disso; a cópia é possível depois." };
  }
  if (digitos.startsWith("3701")) {
    const nome = `SNT37 ${versao(digitos)}`, nova = versao(produto.split("_").pop());
    if (Number(digitos) > Number(produto.split("_").pop())) {
      return { acao: "instalar", titulo: nome, atencao: true, copia: true,
               texto: `Salve antes uma cópia do aparelho. Esta versão é mais nova que a ${nova} desta página. Cenas gravadas nela podem não aparecer na antiga.` };
    }
    if (Number(digitos) >= COM_COPIA) {
      return { acao: "instalar", titulo: nome, copia: true,
               texto: `Salve antes uma cópia do aparelho. Depois, está pronto para a ${nova}: suas cenas e seus ajustes continuam.` };
    }
    return { acao: "instalar", titulo: nome,
             texto: `Pronto para a ${nova}. Suas cenas e seus ajustes continuam. Depois de instalar, volte aqui e salve uma cópia do aparelho.` };
  }
  return { acao: "instalar", titulo: "Outro firmware", texto: `O aparelho tem um firmware aberto (${id.text}). Pronto para trocar pelo SNT37.` };
}

const COM_COPIA = 370105;                 // a 0.4: a primeira que responde a copia (app/copia.c)

// a versao pelo numero da identidade (app/fm1.toml id_suffix); um numero de fora da tabela e de uma versao futura
const VERSOES = { 370100: "0.1", 370102: "0.2", 370103: "0.3", 370104: "0.3.1", 370105: "0.4" };
function versao(digitos) { return VERSOES[digitos] || "mais novo"; }

function recusa(titulo, texto) { return { acao: "recusar", titulo, texto }; }

// quantos pedidos de 512 bytes o gravador faz: cabecalho, chave, conferencia de tudo e gravacao da area do app
export function pedidosDoGravador(tamanhoFlash) {
  return 2 + 1 + Math.ceil(tamanhoFlash / 512) + Math.ceil((tamanhoFlash - 0x4000) / 512);
}
export const TAMANHO_FLASH = 0x9D000;
