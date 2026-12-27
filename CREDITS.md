# Créditos e licenças

O app, o motor, as telas, a página e os testes do SNT37 foram escritos para este projeto: **GPL-3.0-only**,
Copyright (C) 2026 autores do SNT37 (`LICENSE`).

Toda essa programação foi feita pelo **Claude**, a inteligência artificial da Anthropic, a partir dos pedidos e dos testes no
aparelho feitos pelo dono do projeto. A Anthropic não participa do projeto nem o endossa.

## Plataforma (MPL-2.0, `base/`)

| Parte | De quem | Onde |
|---|---|---|
| fm1-base | Charles Vestal | <https://github.com/charlesvestal/fm1-base> |
| felucca-bsp e o código que veio do Felucca | Leo Kuroshita (@kurogedelic), Hügelton Instruments | <https://github.com/hugelton/felucca-bsp> |
| Suporte ao SMK-37 (placa, mapa da flash, pacote) e a árvore usada aqui | M. Geisler (genkigenki/makkuro) | <https://github.com/genkigenki/erik37> (pasta `base`), <https://github.com/genkigenki/fm1-to-smk37> |
| Teclado USB-MIDI (`base/bsp/chip/usb_host.c`, `usb_host_desc.h` e seus testes) | Adrien Tibi (Recursive Field Instruments) e Kerem Kilic (Ellic Studio), do Melodee, em MPL-2.0 | <https://github.com/hugelton/felucca-bsp>, revisão 5e54988 |
| Segundo núcleo (`base/bsp/chip/fm1_cpu1.*`, `base/device/cpu2.c`) | Kerem Kilic (Ellic Studio), do Melodee, com Charles Vestal e Leo Kuroshita, em MPL-2.0 | felucca-bsp 5e54988, fm1-base d79031f |
| Relógio MIDI em `usb.c` | keremimo | <https://github.com/hugelton/felucca-bsp/pull/3> |
| Protocolo de atualização no navegador (`base/web/fm1ota.js`, `fm1pkg.js`) | Leo Kuroshita, Charles Vestal | fm1-base |
| `base/device/announce.c` (leitor de tela) | Charles Vestal, licença MIT | <https://github.com/charlesvestal/fm1-reader> |

Os avisos de cada arquivo foram mantidos; `base/LICENSING.md`, `base/bsp/NOTICE` e `base/LICENSES/` trazem os textos. Os
arquivos da base mudados aqui dizem isso no cabeçalho ("Changed for SNT37") e continuam MPL-2.0.

## Outros materiais

| O quê | Licença |
|---|---|
| Letras: Barlow Semi Condensed, The Barlow Project Authors (<https://github.com/jpt/barlow>) | SIL OFL 1.1 (`base/assets/fonts/Barlow-OFL.txt`) |
| Arquivos do SDK AC79 no pacote (`uboot.boot`, `cfg_tool.bin`, `eq_cfg_hw.bin`), Zhuhai Jieli Technology | Apache-2.0; não estão neste repositório |

## Som

O motor foi escrito para o SNT37. Seis timbres são sintetizados; o piano e os metais usam gravações livres, modificadas (cortadas,
com laço e codificadas em 4 bits). Mudanças e referências em `docs/TIMBRES.md`; arquivos de origem em `ferramentas/fontes_som.txt`.

| O quê | Uso | Licença |
|---|---|---|
| Salamander Grand Piano V3, de Alexander Holm (<https://archive.org/details/SalamanderGrandPianoV3>), obtido de <https://github.com/sfzinstruments/SalamanderGrandPiano> | gravações do timbre de piano, modificadas | [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/) |
| VSCO 2 Community Edition, Versilian Studios (<https://github.com/sgossner/VSCO-2-CE>) | gravações do timbre de metais, modificadas | CC0 1.0 |
| pi32v2-isa, de J. Vitkauskas | tabela de ciclos usada nos testes de custo | ver o projeto |

## Sem ligação com a M-VAVE

M-VAVE, SMK-37 e M-UPGRADE são marcas dos seus donos. Não há aqui código, sons ou arquivos da M-VAVE.
