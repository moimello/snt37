# Voltar ao firmware original

**Ninguém confirmou ainda este caminho com o SNT37 num aparelho.** O que está abaixo vem do código, de uma simulação e dos
documentos do kit fm1-to-smk37 (`docs/02-update-and-recovery.md`, seções 2.1 e 6). A página do SNT37 não grava o firmware original.

## Antes

1. Salve a cópia do aparelho pela página do SNT37 (0.4 ou mais nova) e guarde em dois lugares. Ela não é um meio de voltar: não
   há como gravá-la de volta por aqui. Serve para, num desastre, existir a calibração de fábrica do seu aparelho.
2. Baixe da M-VAVE, só dela, o M-UPGRADE e o firmware do **SMK-37 Pro**. O do Elite, do MKE-P37 e do FM-1 são outros.
3. Computador na tomada, cabo USB de dados direto no aparelho, sem hub. Feche a página do SNT37 e outros programas de MIDI.

## Passo a passo

1. Ligue o SMK-37. Aperte GLOBE até a tela dizer **Computador** e "Conectado."
2. Abra o M-UPGRADE. Ele deve achar um **SMK-37 Pro**; o número depois do nome será 3701 e mais dois algarismos.
3. Escolha o firmware do SMK-37 Pro e mande atualizar. O SNT37 mostra ATUALIZAÇÃO e as etapas Pacote, Conferindo, Gravador,
   Confirmando e Reiniciando.
4. Não tire o cabo até o aparelho voltar sozinho com a tela original.

| Se acontecer | O que fazer |
|---|---|
| O M-UPGRADE não acha o aparelho | GLOBE até Computador; outro cabo; outra porta |
| O M-UPGRADE diz que a versão instalada é mais nova e não segue | pare e anote a mensagem. É a dúvida principal: não sabemos se ele compara o número |
| O aparelho mostra "Falhou" | nada do firmware foi trocado: ele volta ao SNT37. Anote o que aparece |
| O cabo soltou depois de "Reiniciando" | desligue e ligue. O gravador volta e espera; abra o M-UPGRADE e mande de novo |

## Depois: o que conferir

- A versão que o aparelho mostra, e se as teclas e os pads respondem à força como antes (a calibração).
- Se os ajustes voltaram ao padrão. Os salvos no original antes do SNT37 foram apagados na primeira vez que ele ligou.
- Se os sons de fábrica e os salvos aparecem, se grava um ajuste, e se ele fica depois de desligar.
- Se o Bluetooth ainda conhece o celular.

## O que já se sabe

| Ponto | Situação |
|---|---|
| O SNT37 se apresenta como `SMK-37 Pro_...`, o modelo que o programa da M-VAVE compara | conferido no pacote (`testes/app_testes.py pacote`) |
| O SNT37 aceita um pacote com o gravador oficial, se o começo da flash for igual ao do aparelho, e recusa se for diferente | simulado com um pacote de mentira (`volta`); **não** com o oficial |
| O gravador oficial sobe com o nome `ota-SMK-37 Pro_016`, o que as ferramentas esperam | simulado |
| O começo da flash, o Bluetooth, a calibração (0xC0000-0xC1FFF), os recursos originais e a chave nunca são gravados pelo SNT37 | conferido na lista de faixas e em simulação |
| Os sons do original em 0xC2000-0xEAFFF, com a marca do fim, ficam como estavam | conferido em simulação (`dono-da-memoria`) |
| O original encontra os objetos do SNT37 em 0x9D000-0xAFFFF, onde ficavam os ajustes dele | **não se sabe** se ele os reconhece como estranhos e refaz a área. O kit também não sabe |
| O gravador do pacote oficial do SMK-37 Pro é o mesmo que a base conhece | dito pelo kit; não conferimos com o arquivo |

Se o aparelho não voltar a ligar, pare e siga a seção 5 do documento do kit. Não tente gravar nada fora da área do app.
