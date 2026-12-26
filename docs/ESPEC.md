# SNT37: especificação funcional

Firmware novo para o M-VAVE SMK-37 Pro (chip JieLi AC791N, 320 MHz, LCD 240x240, 37 teclas com velocity, 16 pads RGB
em 2 fileiras de 8, 8 encoders, 4 faders, rodas pitch/mod, pedal, USB-C, saída de linha/fone).

## Origem do código
- App, motor de som, telas, formato do banco e página: escritos do zero para este projeto, GPL-3.0-only.
- Plataforma: fm1-base, felucca-bsp e o suporte ao SMK-37 de M. Geisler, todos MPL-2.0, com avisos e créditos intactos.
- Nada de código GPL de terceiros. Toda fonte usada (código, amostra, letra) entra em CREDITS.md com licença e link.
- Cada arquivo nosso: "SPDX-License-Identifier: GPL-3.0-only" e "Copyright (C) 2026 autores do SNT37".

## O que o músico quer
- Tecladista de igreja evangélica (louvor antigo, worship atual, hinos) e de palco em geral.
- 8 timbres, um por pad de cima (o principal); até três camadas extras nos pads de baixo (tocar de novo desliga):
  1 piano de base com presença; 2 piano elétrico FM anos 80; 3 órgão com Leslie e ataque; 4 metais;
  5 cordas com caráter de arco; 6 pad de worship quente e largo, sem parecer órgão; 7 bells com ataque claro; 8 solo mono.
- Volume, oitava, brilho e reverb por camada; tom geral, volume geral, equalizador simples.
- CENAS: 8, um toque aplica as quatro camadas, com volumes e oitavas. Segurar 3 s grava. Persistem ao desligar.
- TECLADO USB: um teclado USB-MIDI ligado na porta USB-C (o SMK-37 é host, inclusive através de hub com leitor de cartão)
  toca os mesmos sons. Só as notas do músico: acompanhamento (canais 9-16) e bateria não tocam; Split/Duo do outro teclado
  (canais 1-3) não podem calar a mão principal; um teclado que só transmita noutro canal tem de funcionar. Nada preso se o
  cabo sair. Opção de procurar o teclado ao ligar; sem achar em 2 min, a porta volta ao computador.
- Pedal de sustain (local e CC64), rodas, botão de pânico.
- Trocar de timbre ou de cena com teclas presas não corta nem deixa nota presa.
- Notas 36 a 96 (teclado externo de 61 teclas).
- Tela própria, âmbar sobre azul-noite, legível a um metro no palco, em português com acentos.
- Tela "Sobre" com a versão e os créditos da plataforma.
- Instalação pelo navegador (Chrome no computador), por cima do firmware V016 da M-VAVE ou de outro firmware da família
  aberta, com avisos, retomada e volta ao original. O pacote precisa da identidade que o bootloader do SMK-37 Pro aceita
  (a derive da fm1-base e do kit do Geisler).
