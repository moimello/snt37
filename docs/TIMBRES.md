# Timbres do SNT37

Seis timbres são calculados na hora. Piano e metais são gravações, no banco `motor/banco.bin` (385.560 B, lido direto da flash por
`mt_inicia(banco, tamanho)`). Sem banco, os dois voltam a ser sintetizados. O som sai em trechos de 32 quadros (0,73 ms); notas e
botões valem no trecho seguinte. Código em `motor/`, números de cada timbre em `motor/timbres.h`.

| | Nome | Como é feito | Roda de modulação |
| --- | --- | --- | --- |
| 1 | Piano Nave | Piano de cauda gravado (Salamander, camada 13 de 16): dez notas, uma a cada seis semitons; 0,75 a 2,3 s de som real, depois um laço refeito com os parciais medidos e a queda medida na gravação. A força muda o volume e um filtro ajustado às outras camadas. Abertura estéreo que some em mono | nada |
| 2 | Elétrico FM | Dois blocos FM: corpo 1:1 com portadora vizinha só na diferença entre os lados (o chorus some em mono) e lâmina 1:14 que morre antes | tremolo estéreo |
| 3 | Órgão Rodas | 91 rodas tonais compartilhadas pelas teclas, barras 8 7 8 5 3 3 0 1 3, nove contatos que fecham em tempos diferentes (o clique), percussão de 3º harmônico só na primeira nota ou acorde, válvula suave, caixa rotativa com corneta (Doppler) e tambor | acima da metade: rápido; abaixo: lento, com inércia |
| 4 | Metais Sol | Naipe gravado (VSCO 2 CE): dois ou três trompetes, trombone, trompa e, no grave, tuba, empilhados com poucos cents de diferença; dez zonas, ataque real e laço de cerca de 1 s | vibrato |
| 5 | Arcos | Quatro serras por nota, cada uma com vibrato e deriva próprios, ruído de arco, peso do arco variável, três ressonâncias de caixa e conjunto de quatro leituras | vibrato e brilho |
| 6 | Pad Vigília | Quatro serras filtradas que abrem em segundos, filtro que passeia por voz, oitava acima que entra devagar, conjunto lento | vibrato e brilho |
| 7 | Sino Aurora | Nove parciais de razões próprias, pares com batimento lento, baqueta curta | nada |
| 8 | Solo Vento | Uma voz, quatro serras, filtro de 4 polos; ligadura, portamento de ~35 ms, volta à tecla que ficou presa | vibrato |

Depois das vozes: corte de graves por canal (sobe para quem sustenta quando há camada), reverb próprio (rede de oito
atrasos a meia taxa, 3,1 s), EQ de três bandas (130, 850 e 4.200 Hz) e limitador com 0,7 ms de antecipação e teto de 0,85.

## Quatro camadas

Uma tecla toca até quatro timbres, cada um com volume, oitava, brilho e reverb próprios. O mesmo timbre pode aparecer em mais de uma
camada. Com uma ou duas camadas o som é o da 0.2. Com três ou quatro, as notas novas saem mais baratas:

- arcos e pad: duas serras e um filtro por nota (eram quatro, ou seis, e dois filtros); o conjunto lê duas vezes, não quatro;
- elétrico: sem a portadora vizinha, e a lâmina para quando perde o brilho; sino: menos pares desafinados;
- cada camada recua 0,4 dB, e só uma fica com o grave.

Piano, órgão e metais não mudam. Trocar timbre ou cena com teclas presas mantém o som antigo: há 12 canais (67 KB de RAM), quatro para as
camadas, quatro para timbres trocados e quatro para os que estão saindo.

## Vozes e custo

O governador mantém o custo estimado em até 4.000 ciclos por amostra. Quando falta, saem nesta ordem: notas já soltas; restos quase
mudos do pedal; o meio dos acordes velhos no pedal e depois do acorde presente, nas camadas que sustentam; o pedal de piano, elétrico e
sino; o meio do acorde destes. A nota mais grave e a mais aguda de cada camada ficam sempre.

| Quatro camadas, um núcleo | Notas inteiras nas quatro |
| --- | --- |
| piano + elétrico + arcos + pad | 6 |
| piano + metais + arcos + pad; piano + sino + arcos + pad | 5 |
| órgão + piano + metais + arcos | 4 |

### O ataque

Começar uma voz custa muito mais que mantê-la. Na 0.3 inicial, todas as vozes de um acorde nasciam no mesmo bloco de 2,9 ms, e o governador
não contava isso. **Medido no aparelho**, quatro camadas: 5 notas juntas, pico de 104 %; 8 notas, 125 %, com falhas no som. O modelo de
`testes/som_ataque.py` dá 102 % e 126 % para esses dois casos.

Agora `mt_nota` só anota, e nascem até 14 vozes por bloco: primeiro as da camada principal (a primeira ligada), depois as outras, com a
nota mais grave e a mais aguda antes do meio. Num acorde de dez notas em quatro camadas, a principal não espera e a última das outras
espera 2,9 ms. Numa rajada sem fim são oito por bloco, e o que não couber em 5,8 ms não entra atrasado (na principal, 11,6 ms). Uma nota
solta antes de nascer ainda soa pelo tempo em que ficou presa. Se o app avisa que um bloco quase estourou e nele nasceram vozes, o motor
espalha mais os ataques em vez de cortar notas.

| Pior bloco, estimado | Antes | Agora |
| --- | --- | --- |
| acorde de 5, 8 ou 10 notas x 4, com o pedal cheio | 104 a 167 % | 61 a 75 % |
| rajada de 3 a 8 teclas por bloco e 37 de uma vez, com o outro teclado | 250 a 335 % | 73 a 79 % |

A versão nova ainda não foi medida no aparelho. A estimativa soma os ciclos do código que o clang da JieLi gera, com a tabela de tempos
de [pi32v2-isa](https://github.com/jvitkauskas/pi32v2-isa) (J. Vitkauskas, só consulta).

O trabalho se divide em duas metades independentes (`mt_dupla`), para o segundo núcleo do chip. O som é o mesmo com um ou dois (diferença
de -138 dB, a ordem das somas). A divisão foi testada com dois fios no computador; no aparelho, não.

## Testes

    python3 testes/som_testes.py                  alcance, afinação, volume, pico, origens, trocas, estalos, movimento, fuzz
    python3 testes/som_custo.py [TOOLCHAIN]       (ou JIELI_TOOLCHAIN) custo, tamanho e avisos com o compilador da JieLi
    python3 testes/som_ataque.py                  o pior bloco no ataque, teto de 85 % (pede o compilador da JieLi e o valgrind)
    python3 testes/som_calibra.py [--grava]       iguala o volume dos timbres
    python3 testes/som_demo.py demo.mp3           demonstração: de uma a quatro camadas

## Banco

    python3 ferramentas/gera_banco_som.py PASTA motor/banco.bin        baixa só os arquivos usados, confere o SHA-256 e gera o banco
    python3 ferramentas/gera_banco_som.py PASTA OUTRO.bin --cordas     cordas gravadas no lugar dos metais, para comparar no computador

Cada ponto ocupa 4 bits: previsão linear de ordem 4 por zona e passo que se adapta sozinho, com busca do melhor caminho no
codificador. Sinal/erro: 55 a 63 dB no piano, 34 a 57 dB nos metais. O amostrador (`motor/amostras.h`) lê em sequência e interpola
com quatro pontos.

## A trava do reverb

Com um resto minúsculo na entrada, o reverb apagava a memória inteira (43 KB) a cada trecho, sem parar. Acontecia com o reverb em
zero e também cerca de 13 s depois da última nota, então a primeira nota seguinte começava com o áudio atrasado. Hoje ele dorme uma
vez, apaga aos poucos e só acorda com entrada que se ouça. `testes/som_trava.c` conta os bytes zerados por bloco e as contas com
números subnormais em todos os timbres: as duas coisas precisam dar zero ou quase.

## Fontes

Código escrito para o SNT37. Ideias da literatura: N. Jayant (1973), passo adaptativo; H. Fletcher (1964) e Rauhala e Välimäki (2006), rigidez da corda; G. Weinreich
(1977), cordas acopladas; J. Chowning (1973), FM; Välimäki e Huovilainen (2007), polyBLEP; A. Simper (2013) e V. Zavalishin,
filtro trapezoidal; M. Schroeder (1962) e Jot e Chaigne (1991), reverb; R. Bristow-Johnson, fórmulas de EQ.

Gravações:
- Piano: Salamander Grand Piano V3, de Alexander Holm, [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/),
  [original](https://archive.org/details/SalamanderGrandPianoV3), obtido de
  [sfzinstruments/SalamanderGrandPiano](https://github.com/sfzinstruments/SalamanderGrandPiano). Mudanças: um microfone só, cortado,
  reamostrado, com laço refeito, volume igualado e codificado em 4 bits.
- Metais: VS Chamber Orchestra: Community Edition, de Versilian Studios (Sam Gossner) e Simon Dalzell,
  [CC0 1.0](https://github.com/sgossner/VSCO-2-CE). Mudanças: naipes misturados, com laço, e codificados em 4 bits.
