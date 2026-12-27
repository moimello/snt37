# SNT37

Um firmware livre de palco para o **M-VAVE SMK-37 Pro**: oito timbres nos pads, até quatro camadas ao mesmo tempo, oito
cenas a um toque e um teclado USB-MIDI tocando os mesmos sons. Telas em português.

| | | |
|---|---|---|
| ![tela de tocar](docs/img/tocar.png) | ![cenas](docs/img/cenas.png) | ![fader](docs/img/fader.png) |

**Estado: 0.4, experimental.** A 0.3.1 tocou num SMK-37 Pro de verdade com quatro camadas, num teste com muitas teclas batidas
muito rápido: pico de 79 % do processador e nenhuma falha no som. A 0.4 ainda não foi ao aparelho. Tudo foi testado em **um**
aparelho. O que falta conferir está em [docs/NO-APARELHO.md](docs/NO-APARELHO.md).

## O que faz

- **Oito timbres e quatro camadas**: os pads de cima escolhem o principal, os de baixo ligam até três extras. Cada camada tem
  a sua cor, o seu fader, oitava, brilho e reverb.
- **Oito cenas**: um toque troca as quatro camadas inteiras; segurar 3 s grava. Ficam na memória.
- Trocar de timbre ou de cena com teclas presas não corta a nota.
- **Teclado USB-MIDI** na porta USB-C, também por um hub com fonte própria. Acompanhamento e bateria não tocam; se o cabo
  sair, nada fica preso.
- Tom, equalizador, pedal, rodas e botão de pânico.

Todos os controles: [docs/BOTOES.md](docs/BOTOES.md).

## Instalar

Pela página do projeto, no Chrome ou Edge de um computador (a pasta `site/`). Ela só aceita o SMK-37 Pro, confere a
versão e retoma uma gravação interrompida. `site/monta.py` faz também `instalar-snt37.html`, um arquivo só, que abre direto do
computador, sem internet.

**Depois de instalar, salve uma cópia do aparelho** pela mesma página: ela lê, sem gravar nada, a calibração de fábrica e os
dados únicos do seu SMK-37 e faz um arquivo no seu computador. Guarde em dois lugares e não publique. Antes da primeira
instalação essa cópia não é possível por aqui.

Para voltar ao original: [docs/VOLTAR.md](docs/VOLTAR.md). Esse caminho ainda não foi confirmado num aparelho.

## O que não faz

- Não dá energia na porta USB-C: o teclado precisa de um hub com fonte.
- Não manda notas para o computador: ele recebe o áudio e pode tocar os sons, mas o SNT37 ainda não é um controlador.
- Sem Bluetooth, sequenciador ou arpejador.
- Só o SMK-37 Pro. O SMK-37 Elite, o MKE-P37 e o FM-1 são recusados.

## Compilar

[docs/BUILD.md](docs/BUILD.md).

## Aviso

Este é um código público: pode ser usado, estudado e modificado, dentro da licença GPL-3.0. **Instale por sua conta e risco.** Não
nos responsabilizamos por nenhum dano ao aparelho.

Toda a programação do SNT37 foi feita pelo Claude, a inteligência artificial da Anthropic, sobre a plataforma aberta creditada
abaixo.

## Licença e origem

O app, o motor, as telas e a página são GPL-3.0-only, escritos do zero. A plataforma é a fm1-base, de Charles Vestal, sobre
a felucca-bsp, de Leo Kuroshita, com o suporte ao SMK-37 de M. Geisler e o teclado USB de Adrien Tibi e Kerem Kilic, em
MPL-2.0. Créditos completos: [CREDITS.md](CREDITS.md).

Projeto independente, sem ligação com a M-VAVE. Sem garantia.
