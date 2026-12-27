# Compilar o SNT37 (Linux x86-64)

## Precisa de

- Python 3.11+ com Pillow (com raqm), e um compilador C (`cc`) para o simulador e os testes.
- O **compilador da JieLi** para Linux: `base/tools/get_toolchain.sh` baixa a versão usada pela base.
- Três arquivos do **SDK AC79** da JieLi (Apache-2.0), que entram no pacote: `base/bsp/tools/get_sdk.sh` baixa e confere
  por hash. Não estão neste repositório.

```sh
export JIELI_TOOLCHAIN=/caminho/do/compilador      # a pasta com pi32v2/ e common/
export AC79_SDK=/caminho/do/sdk                    # a pasta com cpu/wl82/tools/
./compilar.sh                                      # app/build/smk37/snt37-smk37.fwsc
./compilar.sh --simulador                          # app/build/smk37/host/snt37-smk37_host
python3 testes/app_testes.py                       # todos os testes do app, da memória, do USB e do pacote
python3 site/monta.py && python3 testes/site_testes.py   # a página (playwright e Chrome)
```

`--provisorio` troca o motor de som por um simples, só para trabalhar no app; `site/monta.py` recusa esse pacote.

## O simulador

```sh
app/build/smk37/host/snt37-smk37_host testes/app_telas.txt testes/saida
```

O roteiro usa os nomes da base. No SMK-37: SEL = SCALE, ENV = CHORD, LFO = NOTE REPEAT, EDIT = PARA, GLO = GLOBE,
HOME = PATCH, SAVE = BT, PLAY = SEQ PLAY, REC = SEQ REC; K1 a K4 são eles mesmos, SELECT = K6, ALGO = K7, PRESET = K8. Os
comandos estão no começo de `base/host/plat_host.c`; `usbkbd` e `pc` são acréscimos deste projeto.

## Como se encaixa

| Pasta | O que é | Licença |
|---|---|---|
| `app/` | o app: controles, cenas, telas, filtro do teclado USB | GPL-3.0-only |
| `motor/` | o motor de som e o banco | GPL-3.0-only |
| `base/` | plataforma: fm1-base com felucca-bsp e a placa do SMK-37 | MPL-2.0 (ver `base/LICENSING.md`) |
| `site/` | a página de instalação | GPL-3.0-only; `fm1ota.js` e `fm1pkg.js` são da base, MPL-2.0 |

O banco de amostras é `motor/banco.bin`: vira uma constante dentro do app (até 400.000 B), então a página e o gravador não
mudam. A compilação falha se tudo junto passar da vaga.

O app é uma unidade só (`app/app.c` inclui os outros), compilada junto com a plataforma; o motor são unidades à parte em
-O2. O que o app chama no motor está em `motor/motor.h`, e só o contexto do áudio (`app/som.c`) chama.

## Memória

| | Tamanho | Uso |
|---|---|---|
| Vaga do app na flash | 619.520 B | código, letras e banco de timbres |
| RAM de código | 49.152 B | driver da flash, laço do segundo núcleo e o que o motor usa tocando (`ram_units` em `app/fm1.toml`), copiados ao ligar |
| RAM | 81.920 B | .data e .bss |
| Pool | 344.064 B | buffers grandes |

A compilação imprime o uso e falha se passar, se um `double` entrar no código ou se algo fora da base tocar num
registrador.

## Flash: o que nunca é gravado

`base/bsp/boards/smk37/fm1_flash_map.h` é uma lista do que pode ser gravado, com conferência na compilação e de novo no
driver em RAM. O SNT37 não muda essa lista.

| Faixa | Conteúdo | Quem grava |
|---|---|---|
| 0x00000-0x03FFF | boot | ninguém |
| 0x04000-0x9CFFF | app | só o gravador, na atualização |
| 0x9D000-0xAFFFF | estado, cenas (as atuais e as da 0.1 a 0.3.1, que só são lidas), calibração dos botões, dono da área | o app, só no silêncio |
| 0xBB000-0xBFFFF | preparo da atualização | a atualização |
| 0xC0000-0xC1FFF | Bluetooth e calibração de fábrica | ninguém |
| 0xF4000-0xFDFFF, 0xFF000 em diante | recursos originais, chave | ninguém |

## Cópia do aparelho

`app/copia.c` responde a três pedidos SysEx, todos de leitura, na faixa 0x9D000-0xFFFFF. O protocolo está no começo do arquivo.
`testes/app_copia.c` roda o arquivo sobre a função de leitura do driver, com um chip simulado que conta cada comando, e
`site/copia.js` monta o arquivo no navegador. Não há pedido de gravar, nem restauração.

## Letras

`app/ferramentas/gera_fontes.py` põe nas letras de 45 e 33 pontos só os caracteres que o app escreve com elas, lidos do
próprio código e dos nomes dos timbres. Um caractere que nenhuma letra desenha faz a compilação falhar.

## Segundo núcleo

`cpu2 = true` em `app/fm1.toml` inclui o suporte da fm1-base (`base/bsp/docs/SECOND-CORE.md`). O app só o liga se o ajuste
mandar, uma vez, antes do áudio começar. O motor entrega um trabalho por bloco e espera por ele no mesmo bloco; um trabalho
errado, perdido ou com mais de 3 ms desliga o segundo núcleo até a próxima vez que o aparelho ligar.

## Versão nova

Mude `APP_VERSION` em `app/app.h`, `id_suffix` em `app/fm1.toml` (dois algarismos, sempre subindo; a 0.4 é `05`) e ponha
o par na tabela `VERSOES` de `site/decide.js`. A identidade vira
`SMK-37 Pro_3701NN`; a página e o gravador comparam o que vem antes do `_`.

## O que o aparelho exige do pacote, e onde está escrito

| Exigência | Fonte |
|---|---|
| Nome antes do `_` igual ao modelo: `SMK-37 Pro` | kit fm1-to-smk37, `docs/02-update-and-recovery.md` 2.1 e `AGENTS.md` regra 5 |
| Até 20 letras na identidade, uma marca por bloco de 0x30 bytes | mesmo documento, 2.2; `docs/08-pitfalls.md`; `base/tools/fm1pkg_make.py` (`ufw`) |
| Chave do chip 0x980F | `docs/01-hardware.md` seção 1; `base/tools/fm1pkg_make.py` (`KEY`); o gravador confere em `ldr_core.c` |
| `flash.bin` de 0x9D000 bytes e a tabela de regiões do SMK-37 | `docs/02` 2.3; `base/bsp/loader/ldr_core.c` |
| Partir do firmware original V016 | `docs/02` seção 1: "Verified on the tested unit: the stock SMK-37 Pro app (v016)" aceita o pacote. É a versão testada; os documentos não dizem que uma anterior seja recusada. A página exige V016 por prudência |
