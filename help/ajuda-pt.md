# Ajuda do Amplia

O Amplia é um player novo para o desktop Linux, com inspiração na alma do Winamp: uma janela
só, sem navegador, e a música tocando enquanto você mexe na lista.

## A janela principal

- **Display**: tempo decorrido (ou restante, com `Ctrl+T`), nome da faixa, artista, e à
  direita os indicadores de bitrate, frequência e canais. `kHz` e `STEREO` acendem quando
  o arquivo tem o que mostrar.
- **Botões**: anterior, tocar, pausa, parar, próximo, ejetar e o volume. `L R` é o medidor
  de nível; `EQ` e `123` acendem o equalizador e o contador de faixas.
- **Janela larga revela mais**: o painel aproveita a largura que sobra. Alargada, a janela
  encaixa a **capa do álbum** no vão entre os medidores de nível e o espectro — se não
  houver espaço para as vinte bandas continuarem legíveis, a capa simplesmente não
  aparece, e nada mais se mexe.
- **Título rolante**: a barra de título mostra a faixa e o artista, rolando quando não cabe.
- **Rodapé**: à esquerda o contador da fila de leitura de metadados e a versão; à direita
  as mensagens passageiras.

## A playlist

A lista tem uma linha por faixa, com duração; a faixa tocando aparece marcada e, se o
painel da fila estiver aberto, a fila vem logo abaixo.

- **Ordenar**: título, artista, álbum, caminho, duração ou data de modificação. `Embaralhar`
  embaralha a ordem; `Repetir` faz a lista girar.
- **Enfileirar** (ou `Alt+clique` numa linha; de novo, tira da fila) põe a faixa na frente
  da ordem, sem perder o resto. A fila tem origens: playlist, biblioteca ou rádio.
- **Remover**: `Delete` ou `Alt+clique` numa linha da fila tira a faixa; `Delete` remove a seleção, `Ctrl+Delete` mantém só ela, `Alt+Delete` tira as
  faixas que sumiram do disco.
- **Manipulação**: arraste linhas para reordenar; `Alt+↑`/`Alt+↓` movem a seleção uma
  posição; `Ctrl+Z`/`Ctrl+B` vão ao início/fim; `Ctrl+F` abre a pasta da faixa selecionada.
- **Fonte**: `Ctrl+=` e `Ctrl+-` aumentam e diminuem o texto; `Ctrl+Shift+0` volta ao padrão.

## Marcadores

Marcadores guardam um ponto de uma faixa para voltar direto a ele depois.

- `Ctrl+Alt+B` adiciona o ponto atual da faixa que está tocando.
- `Ctrl+Alt+I` abre a lista de marcadores; nela, `Ir para` (ou duplo clique, ou Enter)
  começa a tocar a faixa do marcador no tempo salvo, e `Remover` (ou `Delete`) tira o
  marcador.
- Com a playlist em foco, `Alt+I` (ou `Marcar seleção` no menu da playlist) adiciona as
  faixas selecionadas como marcadores no início delas. O menu de contexto da playlist
  também traz `Marcar seleção`.
- O marcador guarda caminho, título e tempo; ele não altera a playlist. Se o arquivo
  sumiu, o salto falha e o marcador continua na lista.

Os marcadores ficam em `amplia.ini`, junto das preferências.

## A fila (N)

O botão `Fila (N) ⌄` abre e fecha o painel. Cada linha diz de onde a faixa veio
(`PLAYLIST`, `BIBLIOTECA`, `RÁDIO`) e quanto dura. A fila **sobrevive ao fechamento**: o
app guarda a lista e as origens, e na abertura seguinte ela volta — em pausa, na mesma
faixa, para você decidir quando continuar.

Quando há uma faixa tocando (ou em pausa), ela aparece numa linha própria no topo do
bloco da fila, marcada com ▶, para você ver o que está tocando sem procurar na playlist.
Essa linha é só representação: não entra em *Na fila (N)*, não é tocada, removida nem
reordenada com a fila, e some quando a reprodução para ou a faixa termina. Nela,
`Alt+3` mostra as informações do arquivo; não há outras ações.

Recusar uma faixa da rádio (tirar da fila) é uma informação: ela alimenta o histórico que
a estação usa para não repetir o que você não quis ouvir.

Quando a estação está andando, o cabeçalho diz **"Na fila (N) — estação em andamento"**: a
lista é da estação, ela repõe as próximas quando esta termina, e **a sua playlist não é
tocada** — nenhuma faixa da estação entra nela.

## A Biblioteca

`Opções ▸ Biblioteca` abre uma janela com a coleção inteira, separada do que está tocando.

- **Visões**: todas as faixas, adicionadas nos últimos 3 dias, modificadas nos últimos 3
  dias, tocadas nas últimas 2 semanas, nunca tocadas, mais tocadas e melhor avaliadas.
- **Busca**: filtra por título, artista ou álbum enquanto você digita.
- **Colunas**: clique no cabeçalho para ordenar; `Nota` aceita clique para dar de 0 a 5
  estrelas, e clique na mesma nota limpa.
- **Rodapé**: Tocar, Enfileirar, Adicionar à playlist e (no modo rádio) Tocar estação dessa
  música. `Alt+clique` numa linha enfileira — e, se ela já está na fila, tira; duplo clique
  toca. Tocar
  estação enche a fila a partir da faixa escolhida (ou da que está tocando) sem tocar nada.

- **Avaliar BPM e tom**: `Opções ▸ Avaliar BPM e tom da biblioteca…` mede o que ainda não
  foi medido, sem tocar som nenhum: lê 20 segundos de cada arquivo, grava no banco e para.
  Vai **uma faixa por vez**, numa thread separada: dá para continuar usando o player
  enquanto roda. A janela mostra o andamento, a **previsão de término** e, no fim, quantas
  foram medidas e quantas **não** foram — com o motivo de cada uma (curta demais, sem
  música, sem batida, sem tom ou confiança baixa). **Uma faixa tem duas tentativas**: abaixo
  do piso de 40% de confiança ela é anotada com o motivo e não é tentada de novo — o link
  *Como a medição funciona*, ao lado da contagem na Rádio local e no Humor, e a janela de
  avaliação explicam o critério. No `Alt+3`, o botão **Não medir esta faixa** tira a faixa das
  passadas para sempre. Marque *Re-medir também as faixas com confiança baixa* para incluir as
  que já tinham alguma medição. O resultado alimenta a
  Rádio local e o Humor, e não altera as tags.
- **Faixas não medidas**: `Opções ▸ Faixas não medidas…` lista as que já tentaram e não
  passaram do piso, agrupadas pelo motivo, com o botão **Re-medir estas** — que devolve a
  elas uma nova chance.

### Humor

O nó **Humor** é um plano de dois eixos: **Agitação** (lento ↔ rápido, que consome o BPM) e
**Tom** (frio, menor ↔ quente, maior). A **Estabilidade** decide a largura do alvo — de
"esta faixa e as vizinhas" a "a estação inteira pode variar três degraus de BPM". O quarto
slider é a **Mistura**: 0% é só o humor, 100% é só o que você vem ouvindo.

- A lista de humores (de fábrica e os seus) fica no **combo** ao lado do título. Escolher
  um humor carrega os quatro sliders.
- Mexer nos sliders é **rascunho**: a prévia abaixo muda na hora, mas a fila só nasce no
  **Tocar**. O aviso laranja diz isso, e o **Reverter** devolve os sliders ao humor
  escolhido.
- **Salvar como…** guarda o ponto com um nome seu; **Remover** apaga os seus. Os de fábrica
  não mudam: salve uma variação.
- Enquanto a biblioteca não foi medida, quem decide a prévia é o **léxico de gênero** do
  humor. Conforme você ouve, BPM e tom medidos passam a pesar — e a estação melhora. O
  rodapé mostra quantas faixas já foram medidas.

### Rádio local

A **Rádio local** é a irradiação da faixa que toca: a estação parte dela e do que você
vem ouvindo (as últimas cinco), com um slider que decide quanto de cada um.

- O primeiro item da fila é a semente; o resto é a estação.
- Regras de escolha: artista, álbum, gênero, época, tempo e tom; a mesma faixa nunca é
  sugerida duas vezes, artistas repetidos são espaçados nas primeiras escolhas e, de vez
  em quando, entra uma descoberta de quem você ouve pouco.
- O painel mostra a prévia: 20 faixas que a estação usaria agora.

## Compartilhar análises

As medições de BPM e tom podem sair daqui e entrar em outra biblioteca. O arquivo é
**texto puro** (TSV), sem caminho de música dentro, e nada dele é executado.

- **Exportar**: `Opções ▸ Exportar análises…` grava só o que foi **medido aqui**
  (`analyzed = 1`), com artista, álbum, título, duração, BPM, tom e a confiança. Com a
  Biblioteca filtrada por artista, ele pergunta se exporta **só aquele artista** ou a
  biblioteca inteira. O que veio de fora não é re-exportado: o dataset não vira telefone
  sem fio.
- **Importar**: `Opções ▸ Importar análises…` abre a **pré-visualização** antes de gravar
  qualquer coisa. Ela mostra, por obra, o que aconteceria — *Herdar*, *Já medida aqui* ou
  *Não está nesta biblioteca* — e o resumo. A herança entra com **70% da confiança** do
  arquivo e fica marcada como herdada: é um ponto de partida, não uma medição feita aqui.
  A medição local **nunca** é sobrescrita, e a obra só casa quando a chave (artista, álbum
  e título normalizados) e a duração, com tolerância de 3 segundos, batem.
- **Desfazer**: `Opções ▸ Desfazer importação de análises…` volta as faixas ao estado
  anterior. É exato e não otimista: a faixa **só** volta se ainda estiver como a herança
  deixou; se você a tocou (ou mediu) depois, a medição daqui manda e ela fica como está.
- **Limites**: arquivo até 32 MB, 2 milhões de linhas e **200 mil obras**; acima disso a
  leitura recusa antes de ler o conteúdo. O app não busca nada na rede para importar nem
  para exportar — o arquivo vai e volta por você.

## Alt+3 — informações do arquivo

Mostra e edita as tags (título, artista, álbum, número, ano, gênero, comentário,
compositor, gravadora) e o BPM (`TBPM`). À direita, duas leituras:

- **Análise local**: `BPM da tag` e `Tom da tag` vêm do próprio arquivo (`TBPM` e `TKEY`);
  `BPM percebido` e `Tom percebido` são medidos ao tocar e **não** são gravados no arquivo.
- Gravar é seguro por construção: o app escreve numa cópia temporária e troca de uma vez, e
  avisa que interromper o processo no meio pode corromper as tags.

## Equalizador, aparência e preferências

- `Alt+G` abre o equalizador com curvas prontas e a curva salva por você.
- `Ctrl+,` abre a Aparência: temas prontos, o editor de cores e a fonte da playlist.
- `Ctrl+P` abre as Preferências: dispositivo de saída, ReplayGain, Last.fm, pastas da
  biblioteca, idioma.

## Atalhos

| Tecla | O que faz |
| --- | --- |
| `X` / `Espaço` / `C` | Tocar / pausar / pausar |
| `B` / `Z` | Próxima / anterior |
| `V` | Parar |
| `S` / `R` | Sorteio / repetir |
| `→` / `←` | Avança e volta 5 segundos |
| `↑` / `↓` | Volume |
| `M` | Silencia |
| `Num 1` / `Num 3`, `Ctrl+←` / `Ctrl+→` | Pula 10 faixas |
| `L` / `Shift+L` | Adicionar arquivos / adicionar pasta |
| `Ctrl+N` / `Ctrl+O` / `Ctrl+S` | Nova playlist / abrir / salvar |
| `Delete` / `Ctrl+Delete` / `Ctrl+Shift+Delete` | Remove / mantém só a seleção / limpa |
| `Alt+Delete` | Remove as faixas que sumiram |
| `,` (vírgula) / `J` / `Num .` | Ir para a faixa… |
| `Ctrl+J` | Ir para o tempo… |
| `1`…`9` / `0` | Salta para 10%…100% da faixa |
| `Ctrl+Z` / `Ctrl+B` | Início / fim da lista |
| `Alt+↑` / `Alt+↓` | Move a seleção na playlist |
| `Ctrl+F` | Abre a pasta da faixa selecionada (playlist) |
| `Alt+3` | Informações do arquivo |
| `Ctrl+Shift+Q` | Abre e fecha a fila |
| `Ctrl+Shift+R` | Embaralha a lista (playlist) |
| `Ctrl+Alt+A` / `Ctrl+Alt+D` / `Ctrl+I` | Selecionar tudo / nada / inverter |
| `Ctrl+Alt+B` / `Ctrl+Alt+I` | Adicionar a faixa atual como marcador / editar marcadores |
| `Alt+I` | Marcar a seleção da playlist como marcadores |
| `Shift+R` / `Ctrl+V` | Parar depois da faixa atual |
| `Ctrl+T` | Alterna entre decorrido e restante |
| `Ctrl+=` / `Ctrl+-` / `Ctrl+Shift+0` | Fonte da playlist: maior / menor / padrão |
| `Alt+W` / `Alt+E` / `Alt+G` | Janela principal / playlist / equalizador |
| `Ctrl+Tab` | Alterna entre as janelas abertas |
| `Ctrl+P` / `Ctrl+,` | Preferências / aparência |
| `F1` | Esta ajuda |

## Onde o Amplia guarda as coisas

Tudo vive dentro do Flatpak, em `~/.var/app/io.github.cassiofiorin.Amplia/`:

- `config/amplia/amplia.ini` — preferências, janela, playlist, fila e marcadores;
- `data/cassiofiorin/Amplia/library.db` — biblioteca, notas, histórico da rádio e humores
  salvos;
- `data/cassiofiorin/Amplia/` — caches (capas, análise).

## Enviar opinião

`Ajuda ▸ Enviar opinião` abre as issues do projeto:
<https://github.com/cassiofiorin/Amplia/issues>. Um relato bom diz o que você fez, o que
esperava e o que aconteceu — e, se for som, o formato do arquivo ajuda.

## Idiomas

Português e inglês são **idiomas nativos** da ferramenta: os dois foram escritos como texto
de origem, não traduzidos um do outro. A ajuda de cada idioma é um arquivo de texto nesta
pasta (`ajuda-pt.md`, `ajuda-en.md`), e a lista fica em `idiomas.txt` — ela aparece em
`Sobre o Amplia…`. Um idioma novo entra como tradução e mexe só no seu arquivo e numa linha
de texto: nada de código.
