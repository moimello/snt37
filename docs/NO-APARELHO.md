# O que só se confirma no aparelho

## Já confirmado num SMK-37 Pro

- 0.1: a instalação pela página, no navegador; liga, as telas aparecem e o teclado toca.
- 0.1: um teclado Yamaha conecta na porta USB-C com GLOBE. Não se sabe ainda o que ele manda em Dual, Split e com ritmo.
- 0.2: liga e toca. Foto do Diagnóstico (não se sabe o que foi tocado antes dela):

| Áudio agora | Pico | Falhas | Alívios | Causa | Gravações | Roda, repouso | Bend, USB | Flash, RAM |
|---|---|---|---|---|---|---|---|---|
| 5 % | 61 % | 0 | 0 | G 407 s | 2, a maior de 18 ms | 526, 526 | 0, 0 | 333, 318 |

O que isso diz: nenhum buraco no som até a foto; gravar na memória leva 18 ms, não os 400 ms que o fabricante da flash admite;
a roda descansa em 526 e foi aprendida certo; código na RAM roda tão rápido quanto na flash com a cache cheia, então o motor
fica na RAM. O pico de 61 % não tem carga conhecida: por isso a 0.3 mostra quantas camadas e vozes havia nele.

- 0.3: instala, liga e toca com quatro camadas. Foto depois de um teste extremo (todas as teclas e o pedal, mais o Yamaha pelo
  USB), com um núcleo:

| Áudio agora | Pico | No pico | Falhas | Alívios | Causa | Gravações | Roda, repouso |
|---|---|---|---|---|---|---|---|
| 5 % | 104 % | C4 V19 N5, máx 31 | 2 | 3 | F12 N3 V19 1599 s | 5, a maior de 18 ms | 526, 526 |

O estouro veio com cinco notas novas num bloco de quatro camadas e 19 vozes; o aparelho chegou a 31 vozes. O peso
está em começar notas, não só em sustentá-las.

"F12" juntava dois blocos diferentes. O 12 é a carga do último bloco atrasado; N3 e V19 eram do último bloco acima de 90 %.
Uma conta de 12 % só atrasa se começar tarde, com as interrupções presas. A explicação **provável** é a gravação na memória:
prende tudo por 18 ms, só no silêncio, e por acaso termina perto da troca de bloco. Isso não se ouve. A outra falha combina
com o bloco de 104 %. A foto não prova nenhuma das duas; a 0.3.1 separa os casos:

- a linha Causa mostra a carga, as notas e as vozes do mesmo bloco, e um atraso não apaga mais um estouro;
- atraso por gravação não conta como falha; outro atraso aparece como `E`;
- um estouro deixava de calcular também o bloco seguinte, que repetia som velho; agora ele é calculado logo em seguida.

- 0.3, outra vez, com muitas teclas ao mesmo tempo e muito rápido: pico de 125 % (C4 V19 N8), 20 falhas, 43 alívios.
- 0.3.1: instala, liga e toca. O mesmo teste de teclas rápidas, com quatro camadas e um núcleo:

| Áudio agora | Pico | No pico | Falhas | Alívios | Gravações | Roda, repouso |
|---|---|---|---|---|---|---|
| 6 % | 79 % | C4 V17 N4, máx 24 | 0 | 0 | 1, de 18 ms | 520, 520 |

O computador tinha previsto 79 % no pior caso.

- 0.3.1: aprovada no som e no toque. Com quatro camadas e muitas teclas muito rápidas: pico de 79 %, nenhuma falha.

O teste da 0.1 trouxe cinco defeitos. Na 0.2 o músico não viu mais nenhum deles:

| Relato | Causa | Situação |
|---|---|---|
| Trava ao tocar com reverb em zero, até mexer no reverb | **Comprovada no computador:** com a cauda do reverb no fim, o motor zerava ~40 KB de memória quatro vezes por bloco, sem parar | conserto no motor; limpeza da base quatro vezes mais rápida |
| Estalos na primeira nota | **Provável:** a mesma limpeza, que segue por alguns blocos depois do silêncio, mais o código do motor vindo da flash | motor inteiro na RAM; gravação só no silêncio de verdade |
| Pitch falha às vezes | **Comprovada:** o órgão ignorava a roda. **Prováveis:** o repouso aprendido errado quando a mola não volta ao mesmo lugar, e leituras soltas que encolhiam o curso (reproduzidas no computador, não vistas no aparelho) | roda refeita; órgão no motor |
| Piano parece elétrico; metais parecem sintetizador | timbre | motor |

## Diagnóstico: a foto que ajuda

Aperte **BT três vezes**. Toque um minuto, incluindo o que falhou, volte à tela e fotografe. Segurar BT por 2 s zera.

| Linha | O que é |
|---|---|
| Áudio, pico | tempo do bloco usado agora e no pior caso; acima de 90 % fica vermelho |
| No pico | nesse pior bloco: `C` camadas ligadas, `V` vozes, `N` notas começadas; "máx" é o maior número de vozes até agora |
| Falhas, alívios | blocos que não saíram a tempo (buraco no som), e entre parênteses quantos deles por espera (`E`); blocos acima de 90 %, em que o motor pode soltar vozes |
| Causa | `A` alívio, `F` falha por conta demais, `E` espera, `G` gravação na memória; a carga (em `E12+95`, 12 % de conta que começou 95 % de um bloco atrasada); `N` notas começadas no bloco; `V` vozes; `T` troca de timbre; quando, em segundos desde que ligou |
| Gravações | quantas, e a mais longa (o som para nesse tempo) |
| rodapé | `1 núcl.` ou `2 núcl.`; `E` e um número: por que o segundo saiu (1 leu errado, 2 atrasou, 3 barrado, 4 falha, 5 não respondeu) |
| **Sensores** (BT mais uma vez) | |
| Calibração | `ok`: a força das teclas e dos pads usa o registro de fábrica; `padrão`: o registro não foi aceito |
| Pedal, repouso | a leitura do pedal agora (0 a 1023) e de que lado ele descansa |
| Pisadas | movimentos rápidos do pedal desde que zerou |
| Desvio: fader, roda / pad | o mais longe que uma leitura parada foi do lugar logo depois de uma pisada (de 0 a 1023) |
| Roda, repouso | leitura da roda de pitch agora e o repouso aprendido (perto de 535 no aparelho documentado) |
| Bend, USB | o que a roda manda (−127 a 127) e o que vem do teclado USB |

## Falta conferir na 0.4

- **Cópia do aparelho**, antes de tudo: pela página, até "Cópia salva" e "Calibração de fábrica reconhecida". Repita sem mexer em
  nada: os dois arquivos têm de trazer o mesmo SHA-256. Anote quanto tempo leva.
- **O pedal mexe nos sensores?** Em Sensores, segure BT até zerar. Sem tocar em fader, roda ou pad, pise e solte vinte vezes,
  rápido, e fotografe. Acima de 24 no pad ou de 8 no fader, o problema existe neste aparelho.
- Pads tocados de verdade junto com o pedal, leves e firmes: todos entram.
- As cenas gravadas na 0.3.1 continuam lá.
- Encaixar o pedal com o aparelho ligado e esperar meio minuto em silêncio.
- Pitch do teclado USB e do SMK-37 juntos.

## Falta conferir na 0.3.1

- As cenas gravadas na 0.2 continuam lá depois de instalar.
- As quatro cores separadas nos pads e na tela, a um metro e com luz de palco.
- Quatro camadas (cena 2) com acorde de oito notas e pedal: foto do Diagnóstico. Falhas têm de ficar em zero; se `A` aparecer,
  o motor está soltando notas, e o número de vozes diz quantas cabem.
- Segurar o pad de baixo e apertar OCTAVE; os faders nos dois bancos.
- Dois núcleos: só em casa. Ligue no ajuste, desligue e ligue o aparelho, repita o mesmo acorde e compare os picos.

## Da 0.2

1. Com reverb em zero nos dois timbres: ligar, tocar, parar 10 s, tocar de novo, em cada timbre.
2. Primeira nota depois de ligar e depois de um minuto parado, sem estalo.
3. Roda de pitch: nos oito timbres, antes e depois da nota, solta de repente e devagar; afinação exata em repouso.
4. Acorde grande com camada, pedal e reverb: falhas em zero.
5. Cada botão, pad, fader e knob faz o que `BOTOES.md` diz.
6. Pedal: polaridade automática; com o conector vazio.
7. Gravar uma cena, esperar o ponto vermelho sumir, desligar, ligar: a cena está lá.

## USB com o computador

8. A página reinstala por cima do SNT37; o áudio é gravado pelo cabo sem falha.
9. A volta ao original com o M-UPGRADE: [VOLTAR.md](VOLTAR.md) tem o passo a passo e o que anotar.

## USB com teclado: só a conexão foi conferida

O driver veio da felucca-bsp, onde os autores pedem testes físicos desta versão.

10. A porta USB-C não fornece 5 V. Alguns hubs só acordam com 5 V vindo do lado do computador: um cabo ou adaptador que
    injete energia resolve.
11. O teclado é achado direto, pelo hub, com o leitor de cartão vazio e com cartão; ligado antes e depois do SMK-37.
12. Cabo tirado com acorde e pedal presos; teclado desligado na chave.
13. Um hub de sete portas costuma ser dois hubs em um: o teclado tem de estar na primeira metade.
14. Um teclado que não siga a classe USB-MIDI (alguns Yamaha antigos, com driver próprio) não aparece.
15. O que o teclado manda em Dual, Split, Duo e com ritmo: a tela USB mostra os canais ouvidos.
16. Durante a procura, os pads e as cenas continuam respondendo.

## Antes da 1.0

17. A identidade USB ainda é a de teste da base (1209:0001, pid.codes). A definitiva se pede de graça à pid.codes, que exige
    o projeto já público; até lá, as versões são experimentais.
18. A cópia pela página só existe depois de instalar. Antes disso, só a do kit fm1-to-smk37 (`docs/02`, seção 3), que exige outras
    ferramentas.
