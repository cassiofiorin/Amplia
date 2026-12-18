# Roadmap

Cada fase tem um critério de pronto verificável. Uma fase só começa quando a anterior
toca de ponta a ponta — nada de três frentes abertas ao mesmo tempo.

Cada fase concluída publica uma versão com **todos os formatos de empacotamento** disponíveis
naquele momento (D-130). No Linux são cinco — Flatpak, AppImage, `.deb`, `.rpm` e portátil
`.tar.gz` (desde a 1.3.2); o Windows entrou na 1.3.2 com instalador e portátil, e as 1.3.3
(15/12) e 1.4.0 (17/12) saíram só no Linux — o Windows entra em janela, não a cada mudança (item 10 dos
`PRINCIPIOS.md`). O que resta do R2.1 é o AUR, o Flathub, a importação de dados do Flatpak e
a release única pelo CI (R2.1h).

## De F para R — a ordem publicada em 12/12

A construção fechou na 1.3.1 (F0–F5 concluídas). Daqui em diante a numeração separa as duas
coisas que costumavam andar juntas:

- **R — revisão.** Não acrescenta função: deixa o que existe instalável, estável e alcançável.
  A revisão atual é **R2**, e ela fecha quando o último formato publica — na prática, quando o
  Windows entra na mesma tag dos outros.
- **F — expansão.** Acrescenta função nova. As expansões retomam em **F10**, sem reutilizar
  número.

Os rótulos antigos continuam valendo no que já foi escrito (`DECISIONS.md`, `ANDAMENTO.md`,
mensagens de commit) e **não são renomeados**; quando uma menção nova precisar do rótulo antigo,
ele vem entre parênteses.

**Ordem publicada (vale a partir de 12/12):**

1. **R2.1 — empacotamento e alcance** (era F7): R2.1a AppImage, R2.1b `.deb`, R2.1c `.rpm`,
   R2.1d `.tar.gz`, R2.1e AUR, R2.1f Flathub, R2.1g importar dados do Flatpak, R2.1h release
   única, **R2.1i Windows**.
2. **F10 — conversão de formatos** (era F4B).
3. **F11 — plugins `.so`** (era F9).
4. **F12 — skins clássicas `.wsz`** (era F8).
5. **F13 — perfis compartilhados** (era F6), condicional à adesão.
6. Em pausa, fora da série: busca de tags (a antiga "F6B").

## F0 — Primeiro som nativo

Objetivo: provar o pipeline inteiro (decode → ring buffer → PipeWire) dentro do sandbox.

- [x] Manifest Flatpak compila (Qt 6 + FFmpeg + PipeWire disponíveis no SDK)
- [x] `PlayerEngine` toca um MP3, com play/pause
- [x] Seek funciona (flush do ring + `av_seek_frame`)
- [x] Janela Qt mínima com play/pause, slider e tempo
- [x] Position reportada corretamente após seek
- [x] Arquivo aberto pela linha de comando entra em reprodução automática

**Pronto quando:** um MP3 toca dentro do Flatpak instalado, com seek, sem clique audível
na troca de posição.

Verificado com `flatpak run --command=amplia-smoke io.github.cassiofiorin.Amplia <arquivo>`
(play, pausa com posição congelada, retomada, stop e seek).

**O que ficou de lição:** o SDK do KDE 6.10 tem tudo (`libavformat` 61.7.100,
`libpipewire-0.3` 1.4.9, Qt 6.10.3) — o plano B de empacotar FFmpeg não foi preciso. O
risco real foi outro: `org.flatpak.Builder` não enxerga SDK instalado só na instalação de
usuário do Flatpak (ver D-013).

---

## F1a — Player e playlist (concluída)

Objetivo: transformar o F0 num player utilizável no dia a dia, sem depender de nada
externo. Concluída em 2026-11-19, com build, `amplia-smoke` e uso real.

- [x] Playlist com `.m3u`/`.m3u8` (ler e gravar)
- [x] Arrastar arquivos para a janela (pastas ainda não)
- [x] Fila separada da playlist: enfileirar, consumir na próxima, contagem na barra
- [x] Próxima/anterior, teclas Z/X/C/V/B, fim de faixa avança a playlist
- [x] Fila de leitura de metadados em thread própria, tags na lista conforme chegam
- [x] Número da faixa na lista e posição na fila à direita (como o JTFE)
- [x] Preferências (Ctrl+P) e sorteio com nível, botão `⇄` na barra
- [x] Sorteio sem repetir a faixa atual nem as últimas tocadas (janela por nível)
- [x] Enfileirar com `Alt+clique esquerdo` e menu de contexto na lista
- [x] `Enter` toca a selecionada, `Delete` remove; rodapé com menu **Gerenciar ▾**
- [x] Clique no slider de posição pula para o ponto clicado (`SeekSlider`)
- [x] Playlist dentro da janela principal, crescendo para baixo (uma entrada na barra)
- [x] INI inicial: volume, sorteio, nível, geometria e estado da lista (`~/.config/amplia/amplia.ini`)

**Pronto quando:** dá para ouvir um álbum inteiro, montar fila e salvar/abrir `.m3u`
sem trocar de app. ✅

---

## F1b — Integração (concluída)

Concluída em 2026-11-19, validada no uso real: gapless audível sem gap, teclas de mídia,
applet do KDE, Last.fm e ListenBrainz recebendo escutas.

Objetivo: o Amplia passar a ser *o* player do sistema — teclado de mídia, applet, scrobble
e troca de faixa sem silêncio. Ordem pensada para não refazer trabalho de áudio.

1. **Gapless** (core) — ✅ feito em 2026-11-19: o decoder da próxima faixa abre ~2 s antes
   do fim e o ring buffer atravessa a troca sem parar o PipeWire; os metadados só trocam
   quando a faixa nova começa a soar. Veio primeiro porque mexe na alimentação do ring
   buffer — o mesmo trecho que o equalizador vai ocupar depois.
2. **MPRIS2** (integração) — **feito**: player, metadata, volume, sorteio, seek, next/previous: `org.mpris.MediaPlayer2.amplia` com `Play/Pause/Next/Previous`,
   `Metadata` (`xesam:title/artist/album`, `mpris:length`) e
   `Position`. Sem D-Bus de entrada (controle remoto) nesta rodada.
3. **Scrobbling** — **implementado em 2026-11-19**: módulo `src/scrobble/` com
   `wamp::Scrobbler` (Qt Network, sem libcurl), regra >30 s e 50%/4 min, fila em JSON com
   retry em backoff, `track.updateNowPlaying`/`track.scrobble` (Last.fm) e
   `/1/submit-listens` (ListenBrainz). Configuração em `Preferências ▸ Scrobbling`, com
   "Conectar com o Last.fm…" (auth.getToken → navegador → auth.getSession) e teste de token
   do ListenBrainz. A session key fica na INI com permissão 600. Validado no uso real: as
   duas plataformas recebendo escutas. O anúncio de "ouvindo agora" existe, mas nasce
   desligado (`scrobble/nowPlaying`) — ver D-027.
4. **Extras da rodada**: título da janela com a faixa tocando, caixa de "ouvindo agora"
   opcional, correção da altura compacta da janela.

**Pronto quando:** tocar um álbum inteiro sem gap, com scrobble correto no Last.fm e
controles funcionando pelo MPRIS (teclado de mídia / applet do desktop). ✅

---

## F1c — Formatos e última milha (concluída)

Objetivo: fechar o que falta para o player não pedir outro programa em nenhuma tarefa do
dia a dia. Não entra áudio novo aqui — o equalizador é a F2.

- [x] `.pls` (ler e gravar) — o formato de rádio, com `File1=`/`Title1=`/`Length1=`
- [x] `.b4s` (ler e gravar) — playlist XML do Winamp 5
- [x] `.wpl` (ler e gravar) — Windows Media Player Playlist, o que o Windows usa hoje
- [x] Cache de tags em SQLite: reabrir a playlist não relê os arquivos
- [x] Arrastar **pastas** para a janela (varre recursivamente os arquivos de áudio)
- [x] Última playlist ao abrir: restaurar a lista e a faixa atual da sessão anterior
- [x] Menus **Arquivo / Playlist / Ordenar** no rodapé, com os atalhos do Playlist Editor
- [x] **Jump to File** (tecla `,`): busca sem acento, multi-palavra, Enter toca, Ctrl+Enter enfileira
- [x] **File Info** (Alt+3) com TagLib: leitura e edição dos campos, aba Artwork, gravação segura
- [x] Colunas da lista: duração em coluna própria e opção de caminho completo
- [x] `mpris:artUrl` com a **capa embutida** (ID3v2 APIC, FLAC picture, MP4 covr)
- [x] `mpris:artUrl` com `cover.jpg`/`folder.jpg` da pasta quando não houver capa embutida

**Pronto quando:** abrir um `.pls` de rádio, salvar `.b4s`/`.wpl`, arrastar uma pasta de
álbum e reabrir o app com a playlist de ontem — sem sair do Amplia. ✅ (concluída em
2026-11-19, com build e `amplia-smoke` verdes)

---

## F2 — Equalizador (concluída)

- [x] Filtros de 10 bandas (70 Hz … 16 kHz), F32, no caminho de decode — feito em 2026-11-19
- [x] 17 curvas pré-definidas no diálogo (o Flat saiu, quem zera é o botão)
- [x] Presets `.eqf` (import) e CSV (import/export) — 2026-11-19
- [x] Curvas salvas pelo usuário, listadas no combo — 2026-11-19
- [x] ReplayGain (faixa/álbum), lido das tags, com teto de pico — 2026-11-19
- [x] UI do EQ: dez sliders com valor em dB, pré-amp e predefinições
- [x] Curva desenhada na UI, com arrasto dos pontos — 2026-11-19
- [x] Timbre do EQ no formato do EQ10: `g = 10^(dB/20) − 1`, Q 1.41 com reforço dobrado e corte pela metade — 2026-11-19

**Pronto quando:** importar um `.eqf` do Winamp reproduz a mesma curva audivelmente e os
presets sobrevivem ao restart.

---

## F2B — Display do player (concluída)

A moldura onde o visualizador vai morar. O painel substituiu o título e a barra de seek, e a
duração passou a ficar no nome da faixa (`Artista - Título (4:54)`), como no original.

- [x] **Display de sete segmentos** com relógio (casa dos minutos reservada, sem deslocar ao
      cruzar `9:59`), glifo de estado e barra de posição clicável que alterna
      decorrido/restante no clique do relógio — 2026-11-20
- [x] `KBPS`/`KHZ`/`ESTÉREO`/`MONO` a partir das tags — 2026-11-20
- [x] LEDs `EQ`/`REP`/`RAND` clicáveis, com os glifos de laço e 1‑2‑3 acesos/apagados — 2026-11-20
- [x] Transporte circular com mute, ações empilhadas à direita do display, volume alinhado à
      barra de posição — 2026-11-20
- [x] Artista e título em duas linhas com rolagem independente, duração fixa à direita da
      barra — 2026-11-20

**Pronto quando:** o painel mostra estado, tempo e formato sem tirar espaço da lista.
Validado em 2026-11-20 (D-052, D-053, D-054, D-055).

---

## F2C — Visualização (medidor, espectro e beat) — concluída

Depois do equalizador de propósito: o visualizador mede o sinal **depois** do EQ, então fazer
antes obrigaria a mexer duas vezes no mesmo ponto do caminho de áudio.

- [x] Medidor de intensidade **por canal** (L/R): pico + RMS, com ataque rápido e queda
      suavizada (as barras do painel do Winamp moderno).
- [x] **Espectro de bandas** (16–24 bandas logarítmicas, 20 Hz … 16 kHz): FFT de 1024 pontos
      com janela Hann, suavização e "peak hold".
- [x] Indicador de **beat**: energia dos graves contra a média recente, com histerese e
      tempo de espera para não piscar em todo transiente.
- [x] **Calibração de ~10 s**, em Preferências ▸ Visualização ou na primeira abertura do
      visualizador: pinta no tamanho real da área, descarta o primeiro segundo (aquecimento),
      mede o custo por quadro em janelas de 1 s e **nivela por baixo** — o fps escolhido é o
      que sobrevive à janela mais cara (p95 do custo) com 40% de folga, não a média do momento
      bom. Grava o fps, o custo p95 e o consumo de CPU medido.
- [x] Calibração mostra progresso, pode ser **cancelada**, e a pintura continua normal durante
      a medição (as barras não congelam). Roda uma vez; o número fica na INI.
- [x] **Padrão sem calibração: 15 fps.** Baixo o bastante para não pesar em máquina nenhuma e
      ainda suficiente para o medidor parecer vivo; depois da calibração vale o valor medido.
- [x] **Slider manual** de 10 a 60 fps, com prioridade sobre o valor calibrado; "Automático"
      usa o número medido, e a calibração pode ser refeita quando o valor faltar ou envelhecer.
- [x] Análise **pausada por completo** quando a janela está oculta na bandeja.
- [x] Desligável, com a escolha guardada na INI.

**Fora de escopo:** capturar a saída do sistema (PipeWire capture) para visualizar outros
apps — exigiria permissão de captura e mostraria áudio alheio. O visualizador da F2C mede só
o sinal do Amplia.

As animações usam constantes de tempo (ms, dB/s), nunca "por quadro": assim 15 fps e 60 fps
mostram a mesma velocidade de queda, só com passos diferentes.

**Pronto quando:** com uma música tocando, as barras L/R acompanham a intensidade, o espectro
responde às bandas, o beat pisca no ritmo, e a taxa de atualização se ajusta sem comer CPU
com a janela fechada.

## F2D — Aparência (esquema de cores)

Camada "nostálgica" sem renderização de skin: o Amplia não abre `.wsz`, não desenha bitmap e
não muda a forma da janela — ele troca **paleta**. É a F2D, e não a F5, porque o motor de
skin de verdade continua sendo outro projeto.

Menu **Aparência ▸ Esquema de cores**, com itens de rádio e aplicação imediata. Os nomes
descrevem a cor, não a skin de origem (nada de "Bento" ou "Modern" como nome de produto):

- **Verde LCD** — o clássico preto/verde do 2.x
- **Âmbar** — o do "BEAT", quente sobre preto
- **Grafite** — o cinza-azulado escuro das skins modernas (parecido com o atual)
- **Azul aço** — frio, com acento claro
- **Papel** — claro, para quem usa o desktop claro

- [x] Centralizar os tokens de cor num só lugar (`src/ui/theme.h`): moldura, lista e display.
- [x] Gerar o stylesheet a partir dos tokens; `PlaylistDelegate`, `RoundButton`, `EqCurveView`
      e `DisplayPanel` leem a paleta ativa.
- [x] Presets como dados (nome + paleta), aplicáveis sem reiniciar.
- [x] `appearance/theme` na INI e menu **Aparência** com itens de rádio.
- [x] EQ (F2), display (F2B) e visualizador (F2C) leem as cores do tema.
- [x] **Janela Aparência** (Opções ▸ Aparência…, `Ctrl+,`): lista de esquemas + editor de
      quatro bases + contraste, aplicação imediata, Reverter e Excluir.
- [x] Tema **Clássico** (por contraste, sem relevo).
- [ ] **F2D.1 — Acoplamento de janelas (só X11)**, parado por decisão: trilha por delta com
      âncora e seguidoras, encaixe 8 px / desencaixe 40 px. Wayland não permite.
- [x] **Janelas auxiliares**: playlist e equalizador fora da janela principal (F2D).
- [x] **F2D.2 — Dois modos de playlist** (`playlist/mode`): **integrada** (padrão; a lista é
      painel da janela principal e o `PL` cresce/encolhe a janela) e **janela própria**
      (molde do porte de Windows). Troca na hora, geometria por modo, teclas da lista seguem
      o painel (D-083).
- [x] Importar/exportar temas por CSV (teto de 30 por arquivo e na aplicação), "modelo
      CSV" e "Salvar tema atual como…".
- [ ] Aviso de contraste baixo no editor.
- [ ] "Seguir o sistema" (paleta do KDE) como opção — ainda não.
- [ ] Contraste mínimo de 4,5:1 conferido por cálculo em cada preset.

**Fora de escopo:** imagem de fundo, gradiente, janela não-retangular, fonte bitmap e
qualquer leitura de arquivo de skin — isso é a F5.

**Pronto quando:** trocar o esquema repinta janela, lista, EQ e visualizador na hora, e a
escolha sobrevive ao restart. *(Atingido em 20/11, com "seguir o sistema" pendente.)*

---

## F3 — Biblioteca

- [x] Esquema SQLite + migrações (reusa `library.db`; tabela `roots`)
- [x] Janela com lista, duração e o mesmo contador de metadados do app
- [x] Adicionar pasta… + Atualizar + tocar direto da lista
- [x] Varredura incremental de pastas (mtime): só o arquivo novo ou alterado é reaberto
- [x] Árvore de visões do ML (todas, áudio, recentes, nunca tocadas, mais tocadas, melhor avaliadas)
- [x] Busca por texto com `LIKE` (FTS5 fica para quando a coleção passar de ~10 mil)
- [x] Filtros combinados por artista/álbum/gênero (três caixas que se somam à busca)
- [x] Fila de indexação persistida (`scan_queue`) + retomada na abertura
- [x] Playcount e "última reprodução" (regra de 350 ms, como o ML original)
- [x] Nota 0–5 no banco (estrelas desenhadas na tela)
- [ ] Capa de álbum extraída das tags + cache → **mudou de fase: F3.1**, depois do README

**Pronto quando:** 10 mil faixas indexadas em menos de um minuto e busca respondendo em
menos de 100 ms. **Adiado:** a medição fica para quando houver uma máquina e um disco de
referência; a coleção de desenvolvimento tem 7.650 faixas e o critério não bloqueia a fase.

A Biblioteca está **fechada**: a varredura é incremental (compara tamanho e mtime antes de
reabrir) e os filtros de artista/álbum/gênero combinam com a busca e entre si (D-129).

---

## Reordenação de 26/11 — o caminho depois do 1.0

Reordenado a pedido do autor, depois da 1.0.0: o app deixou de ser "um Winamp para Linux" e
passou a ser música local com sensação de comunidade. O que ordena as fases agora é o que
**aumenta o valor do que já existe** — identidade da faixa, dados compartilhados e alcance —
e o que sobra para o fim é o que custa muito e serve a pouca gente.

| Nova | Era | Entrega |
|---|---|---|
| **F4** | F4 (plugins) + F3.1 (capa) | Tags, capa e identidade: autotag por texto no MusicBrainz, gravação de tags, capa embutida e `folder.jpg` |
| **F4B** | — | Conversão de formatos: MP3 (LAME), FLAC, Opus e Vorbis, com fila, tags levadas junto e "adicionar à biblioteca" — **depois da rodada de QoL (item 23 do backlog)** e antes das fases colaborativas |
| **F5** | — | Análises compartilhadas (BPM, tom e confiança por obra) — [`COMPARTILHAMENTO.md`](COMPARTILHAMENTO.md) |
| **F6** | — | Perfis compartilhados (humor, mistura e léxico com nome e autor) — **porta da 2.0**; compartilhamento por PR no repo `amplia-dados` (D-171), serviço de hospedagem previsto para quando a base crescer |
| **F7** | F8 | Empacotamento e alcance: AppImage, `.deb`, `.rpm`, portátil, Flathub **e Windows** |
| **F8** | F7 | Skins clássicas `.wsz` — vai ao fim da fila; projeto aberto pode ser assumido por outra pessoa |
| **F9** | F4 | Plugins `.so` — adiado |
| depois | F6 | Busca de tags — reavaliar depois do autotag, que deve encolher o caso de uso |

Por que esta ordem, em uma linha cada:

- **F4 primeiro** porque a identidade (tag normalizada, `norm/v1`) é a **dependência** das
  duas fases seguintes: sem ela não existe chave de obra para compartilhar. O fingerprint saiu
  do planejamento (ver "Funções desejadas" no fim do arquivo).
- **F4B depois do QoL e antes das colaborativas** porque conversão é valor direto para quem já usa
  o app — não depende de comunidade nem de servidor — e porque o caminho de áudio já existe:
  é a fase de melhor relação entre esforço e entrega depois de F4. Ela não vem antes do QoL
  porque os incômodos acumulados no uso valem mais que um recurso novo.
- **F5 antes de F6** porque dado de análise é alicerce; perfil é empréstimo de gosto e só faz
  sentido quando houver com o que comparar.
- **F7 com Windows dentro** porque a comunidade é o produto agora, e comunidade se mede em
  gente que consegue instalar. É a fase cara; ela vem depois de o dado existir, para que
  quando os pacotes saírem todos já encontrem o dataset pronto.
- **Skins no F8** por custo alto e uso estreito, e porque aceitamos que alguém da comunidade
  pode assumir.
- **A F3.1 foi absorvida pela F4**: capa é leitura de tag e arquivo ao lado; autotag é escrita
  de tag. Mexer no mesmo código duas vezes não se paga.

---

## F4 — Tags, capa e identidade

A base das duas fases seguintes e o que fecha a Biblioteca de verdade: metadado confiável e
uma identidade de faixa que sobrevive a mudar de máquina.

- [x] **Identidade** `norm/v1` como função pura, com testes: mesma obra vira a mesma chave em
      rip, remaster e caminho diferente (regras em [`COMPARTILHAMENTO.md`](COMPARTILHAMENTO.md) §2)
      — em `src/library/.../work_key.h`, testada em `tests/work_key_test.cpp` e rodando no CI
- ~~**Fingerprint** (`libchromaprint` empacotado) e consulta ao AcoustID~~ — **fora do planejamento**
      desde 27/11, a pedido do autor: era desempate, e a tela de revisão resolve a decisão com a
      pessoa na frente. Registrado em "Funções desejadas, mas ainda fora de planejamento"
- [x] **Busca por texto** no MusicBrainz como primeiro passo do autotag: `autotagScore` /
      `rankCandidates` / `classifyTagMatch` em `src/library/.../autotag.cpp` (testados em
      `tests/autotag_test.cpp`) e cliente com fila de 1,1 s e user agent próprio em
      `src/ui/musicbrainz.cpp` (analisador de resposta testado com JSON gravado). A primeira
      consulta real devolveu 15 candidatos para Foo Fighters — "All My Life", com margem 0,00,
      ou seja: caso de revisão, não de gravação automática.
- [x] **Diálogo "Buscar tags…" (refino)**: a comparação **campo a campo** está no próprio
      diálogo — sete linhas (título, artista, álbum, artista do álbum, faixa, disco, ano), valor
      atual × encontrado, `(vazio)` em cinza, o encontrado em negrito quando difere, e **caixa por
      campo** (campo vazio entra marcado; o que já existe só muda se for marcado). A tabela mostra
      as sete linhas de uma vez, ocupa a largura da janela (680×520) e a dica explica a regra da
      marca. O que sai dali é a lista de campos marcados, não o bloco inteiro.
- [x] **Capa de álbum**: embutida (`APIC`) e `folder.jpg`/`cover.jpg` da pasta, cache por álbum
      com limite de tamanho, mostrada no painel do player, no Alt+3 e na lista — `CoverCache`
      por álbum (chave `norm/v1`, extração fora da thread da interface, nunca amplia arte
      pequena), miniatura de 18 px na lista com tooltip de 160 px, e capa no painel por
      revelação progressiva (entra quando sobra a largura do quadrado; a altura acompanha a
      faixa de barras). O Alt+3 já tinha a aba *Artwork* desde antes. Revisado com a biblioteca
      real (Bowie, Foo Fighters).
- [x] **Diário do lote e desfazer**: `<CacheLocation>/autotag/<carimbo>/journal.json` guarda os
      valores anteriores de cada campo, e a capa é copiada ao lado quando o lote mexeu nela.
      Cinco lotes ficam disponíveis; `readLatestJournal` acha o mais recente pelo carimbo e
      `pruneJournals` apaga o resto. Testado em `tests/tag_journal_test.cpp`.
- [x] **Tela do lote**: `BatchTagDialog` com o aviso combinado ("Serão buscadas 250 de 678…"),
      barra de progresso, lista com o veredito por faixa, Começar/Parar e "Desfazer último lote"
      amarrado ao diário. O excedente vai para `autotag_queue` antes da primeira consulta e volta
      na rodada seguinte; o que foi processado sai da fila. Testado com 4 cópias e limite
      reduzido (`AMPLIA_BATCH_LIMIT=2`): 2 processadas, 2 na fila, nenhuma gravada sem régua.
- [x] **Revisão faixa a faixa dentro do lote** — feito em 27/11 (`src/ui/batch_review_dialog.cpp`,
      aberta pelo menu **Tags ▸ Continuar revisão (N)**; o "Revisar (N)" do rodapé do lote é o
      atalho): página de 20, marcação por campo e por linha, nada salvo sem marca, consenso no
      lote e `source: user` no diário para o desfazer alcançar. O desenho que fechou o formato:

      *Lista, não diálogo.* Uma janela "Revisar lote" com uma linha por faixa em revisão, cada
      linha aberta em duas colunas — **No arquivo** (esquerda) e **Encontrado no MusicBrainz**
      (direita). Cada par de células mostra o valor de um campo; quando os dois diferem, nasce um
      checkbox ao lado do valor encontrado, e o checkbox da linha marca "aplicar esta faixa".
      Campos iguais aparecem em texto normal, sem caixa: não há o que decidir.

      *Padrão das caixas (decisão do autor).* **Campo com valor nunca muda sem marca explícita** —
      nada é salvo por omissão. O que fica de fora da marca é só o campo **vazio**, e mesmo assim
      com uma condição: quando os candidatos plausíveis concordam naquele campo (ver "consenso"
      abaixo). A tela avisa, em texto fixo: "Faixas sem tags terão os dados preenchidos mesmo que
      não estejam marcadas — apenas quando a compatibilidade da tag for alta." Marcar a **linha**
      marca todos os campos daquela faixa; os checkboxes por campo existem para o caso de querer
      só um deles.

      *Consenso (o que "compatibilidade alta" quer dizer na revisão).* Olhando os até **3**
      candidatos com nota ≥ 0,55: se **todos** têm o mesmo valor não vazio para um campo, aquele
      campo está fora de dúvida e pode preencher o vazio do arquivo — mesmo que a faixa tenha ido
      para revisão por empate de nota (caso comum: várias edições do mesmo disco, todas com o
      mesmo álbum e o mesmo título). Com menos de 3 candidatos, vale o candidato único com nota
      ≥ 0,90. O que foi preenchido por consenso entra no diário com `source: consensus`, para o
      desfazer alcançar do mesmo jeito.

      *O ano é a exceção combinada com o autor.* Edições diferentes nunca concordam no ano (1973
      original × 2013 deluxe), então exigir consenso deixaria o ano sempre vazio. Regra: entre os
      candidatos plausíveis, vale o **ano mais antigo** — que é também o bibliograficamente certo,
      o ano do lançamento original, e é o que a maioria dos taggers espera. Três guardas: (1) só
      quando a faixa não tem marca do usuário; (2) o candidato que doa o ano precisa ter o **mesmo
      álbum** do consenso, para não pegar ano de outra obra; (3) se a diferença entre o mais antigo
      e o mais novo passar de **20 anos**, não preenche nada — essa não é uma edição levemente
      defasada, é outra coisa, e vai para revisão. Número de faixa e de disco **não** entram nessa
      exceção: só por consenso exato.

      *Paginação de 20.* Cada página é uma fatia da lista; "Próxima"/"Anterior" mudam a fatia e
      **salvam o estado antes de virar a página** — marcados e pulados ficam no banco, junto do
      número da página. Quem fecha no meio e volta depois cai na mesma página, com as mesmas
      marcas; é o "terminar depois" sem depender de a janela seguir aberta.

      *Estados por faixa.* `pendente` (ainda não olhada), `marcada` (vai gravar), `pulada`
      (decidido não mexer) e `gravada` (já foi). A lista mostra "revisar 12 · marcadas 5 ·
      puladas 3 · gravadas 4" e o botão "Aplicar marcadas (5)" age só nas marcadas — gravar é
      ato explícito, nunca efeito de virar página.

      *Persistência.* Tabela `autotag_review (path, lote, candidato_json, estado, pagina,
      atualizado_em)`; o candidato fica congelado com a resposta da busca, senão retomar depois
      exigiria consultar o MusicBrainz de novo para mostrar a mesma comparação. Cada gravação
      entra no diário normal (D-140) com `source: user`, então o "Desfazer último lote" alcança a
      revisão também.

      *Avançar.* Dois botões no rodapé: **"Avançar"** (sai da página sem gravar nada — serve para
      adiar) e **"Salvar e avançar"** (grava as marcadas e as de consenso, e marca as demais como
      vistas). O que foi visto em "Salvar e avançar" **não volta** na próxima atuação; o que foi
      adiado continua pendente. Interromper no meio não perde nada: a página e as marcas estão no
      banco a cada virada.

      *Onde mora.* O botão "Revisar (N)" fica no **rodapé do diálogo do lote**, junto de "Desfazer
      último lote". O retomar **não** fica no rodapé (seria um "clique em mim" para iniciante):
      ganha um menu de topo **"Tags"**, ao lado de "Opções", com as operações do ramo — "Buscar
      tags nesta faixa…", "Buscar tags em lote…", "Continuar revisão (N)" e "Desfazer último
      lote".
- [x] **Buscar o disco inteiro**: funciona com **pasta completa** — uma consulta de lançamentos
      por pasta, ordem pela distância entre o `track-count` e o número de arquivos (a pasta de 13
      arquivos é o lançamento de 13 faixas, não o single de 2), abertura do lançamento escolhido,
      casamento por título e o mesmo caminho de consenso/revisão. Medido em 27/11 com
      `2005 - Analogue` (13 arquivos sem álbum): `13 de 13 título(s) casaram`, álbum e ano de 2005
      gravados. Segue **opt-in**: em pasta parcial (2 de 13) o palpite por tamanho aponta para o
      single e nada casa, e aí vale mais a busca faixa a faixa.

**Regras do autotag (o arquivo do autor é o caso de teste).** O acervo oficial não cobre
gravação não oficial: um rip de transmissão de TV (o Lollapalooza do Foo Fighters do autor, que
circulou por P2P e nunca entrou em catálogo) **não** existe no MusicBrainz, e isso é normal, não
é erro. Por isso:

- **Nada é apagado.** Não achar resultado é resposta válida: o diálogo diz "nada encontrado para
  esta gravação" e o arquivo fica exatamente como estava.
- **Nenhum campo é esvaziado**, nem por candidato com campo vazio: campo vazio na fonte nunca
  escreve nada no arquivo.
- **Só o que foi escolhido é gravado**: comparação campo a campo, com caixa de seleção por
  campo, e o padrão é **não** sobrescrever o que já existe.
- **Nunca se grava o bloco inteiro**: o `TagEditor` atualiza só os campos confirmados, mantendo
  comentário, replay gain e o resto.
- **A cópia temporária continua obrigatória** (a "gravação segura" que já existe), e a falha no
  meio volta o original.
- **Gravação não invalida análise**: mudar a tag muda o `mtime`, então a varredura incremental
  relê a faixa — BPM e tom ficam, a capa em cache é regerada.
- **Bootleg sem registro oficial continua sendo obra**: a chave de `norm/v1` vem da tag, não do
  MusicBrainz — então o dataset compartilhado funciona justamente para o que nunca entrou em
  catálogo.

**Desenho do autotag (decidido em 26/11).**

- **Porta de entrada é o texto**; o desempate é humano, na tela de revisão (o fingerprint
  ficou fora do planejamento)
  gravação (e é o que a F5 consome).
- **Gravação silenciosa** só quando: score do melhor candidato ≥ 0,90 **e** margem ≥ 0,15 sobre
  o segundo; duração dentro de ±3 s; e **apenas campos em branco** no arquivo (título, artista,
  artista do álbum, álbum, faixa, disco, ano). Nada preenchido é tocado.
- **Capa** entra sozinha quando o arquivo não tem nenhuma embutida e a pasta não tem
  `folder.jpg`/`cover.jpg`, e o candidato tem arte no Cover Art Archive.
- **Unidade de revisão é o álbum**, agrupado pelo `norm/v1` de artista+álbum; faixa solta (álbum
  em branco) cai no grupo do **diretório** e, se nem isso, vira busca por faixa — que é a mais
  cara e por isso fica atrás de uma opção explícita.
- **Janela por execução: 250 faixas** (padrão, ajustável), com progresso e "continuar de onde
  parou" — o MusicBrainz aceita 1 requisição por segundo, então a fila é persistida em vez de
  ser um laço bloqueante. O número não é só sobre a API: um lote pequeno cabe na memória de
  uma máquina modesta (leitura de tag, hash e decodificação de capa por faixa), e cada execução
  termina com um resultado visível — o resumo do que mudou —, o que faz o trabalho acumulado
  aparecer em vez de virar um processo longo e opaco.
- **Desfazer o último lote é obrigatório**: diário em JSON por lote com os valores anteriores
  dos campos tocados (e o marcador de capa adicionada), guardado em
  `<CacheLocation>/autotag/<lote>/journal.json`. Desfazer reescreve os valores anteriores e
  remove a capa que o lote pôs. Guarda os últimos 5 lotes. Não é cópia do arquivo: restaura
  valores, não bytes — o `mtime` muda e a varredura incremental relê a faixa, como qualquer
  gravação de tag.
- **Resumo ao fim de cada lote**: quantas preenchidas, quantas para revisar, quantas sem
  correspondência (não achar é resposta válida).
- [x] **Tag recém-escrita sai da busca.** Toda gravação feita pelo app (Alt+3, autotag, desfazer)
  carimba `tracks.tag_fixed_at` com o `mtime` do arquivo naquele instante. A fila do autotag
  **ignora** a faixa enquanto o `mtime` do disco for igual ao carimbo — ou seja, enquanto o
  arquivo estiver exatamente no estado em que o app o deixou. Se algo mudar a tag por fora, o
  `mtime` muda, a varredura incremental relê e a faixa volta a ser elegível.
- **O aviso é parte do retorno**: ao gravar, a barra de status diz "Tag atualizada — fora da
  busca até o arquivo mudar"; no relatório do lote entra a linha "12 ignoradas (tag corrigida
  pelo app)". O diálogo de busca mostra a pilha *ignoradas* com o motivo e um "incluir mesmo
  assim" para quem quiser forçar.
- **"Buscar por outra referência" dentro do Alt+3.** O diálogo não é um botão que devolve um
  veredito: é uma consulta com campos **editáveis** (artista, título, álbum, pré-preenchidos com
  a tag atual). Quando o casamento automático é baixo — ou não existe —, o usuário escreve ali
  o nome que ele *sabe* que a gravação tem, busca de novo e escolhe da lista. A escolha humana
  **vence a pontuação**: aplica mesmo com score baixo, porque quem confirmou foi ele.
- **A pontuação fica visível, não decisória**: cada candidato mostra quais campos casaram
  (mesmo artista, mesmo álbum, duração próxima, ano próximo) — é o mesmo vocabulário das razões
  da estação, para o usuário julgar com o mesmo olho.
- **O diário registra a origem**: `source: auto` (regra silenciosa) ou `source: user` (escolha
  manual). Desfazer funciona igual nos dois; o relatório distingue os dois números.
- **A referência manual pode ser lembrada**: por padrão o diálogo prefere a tag atual; se o
  usuário buscou por outro texto, o próximo Alt+3 daquela faixa abre com a referência usada da
  última vez (nunca sobrescrevendo a tag com ela).


**Pronto quando:** um arquivo com tag errada é corrigido pelo diálogo e a capa aparece no
Alt+3 sem abrir o arquivo duas vezes.

---

## F4C — Avaliação rápida da biblioteca (feita na 1.2.0)

- [x] Motor fora do player: decodifica 20 s em janelas de 15%, 40% e 65% da faixa e empurra
      no mesmo `TrackAnalyzer` da reprodução — sem PipeWire, sem som, sem scrobble e sem
      mexer na playlist. O deslocamento fica gravado (`analysis_offset_ms`), então a Alt+3
      diz "medidos em 0:34–0:54".
- [x] Dois modos: **segundo plano** (1 thread, para usar o computador enquanto roda) e
      **focado** (`n-2` threads, para quando a máquina estiver livre).
- [x] Janela: progresso, "Parar", resumo com medidas/sem música/erros, e freio de segurança
      — 20 falhas sem nenhuma medição param a passada em vez de varrer a biblioteca.
- [x] Origem da medição no banco (`analysis_source` = `playback` | `batch`, esquema v4), para
      os números não misturarem as duas origens.
- [x] Teste de unidade das janelas (`tests/analysis_plan_test.cpp`) e i18n do catálogo.
- Fora de escopo por enquanto: gatilho automático por ociosidade do sistema (o modo segundo
  plano já convive com o uso, e o focado é explícito).

## F5 — Análises compartilhadas

O BPM e o tom medidos aqui servem a quem ainda não tocou a faixa. A chave é a **obra**, nunca o
caminho; o formato e as regras de confiança estão em
[`COMPARTILHAMENTO.md`](COMPARTILHAMENTO.md) §3 e §4.

- [x] **Exportar** por biblioteca ou por artista, em TSV `norm/v1` (só `analyzed = 1`) — Opções ▸ Exportar análises…
- [x] **Importar** com prior herdado (`analyzed = 2`, confiança × 0,7), transação única e resumo — Opções ▸ Importar análises… (D-161)
- [ ] **Leitura do banco** separando medida e herdada (o rodapé já conta medidas; ganha as herdadas)
- [ ] **Mesmo validador** no app e no CI do repositório de dados

**Pronto quando:** exportar no desktop e importar no notebook deixa as faixas com BPM e tom sem
tocar nenhuma delas — e a primeira que tocar substitui o herdado pela medição local.

---

## F6 — Publicação: tradução e documentos (concluída)

### F6a — Infraestrutura invisível (concluída)

- `tr()` em toda string de interface; `QStringLiteral` só nos termos universais do display
  (D-073) e em identificadores.
- `i18n/amplia_pt_BR.ts` como fonte; `lupdate`/`lrelease` no CMake; `QTranslator` carregando
  por `QLocale::system()` com fallback no português.
- **Preferências ▸ Geral ▸ Idioma**: `Sistema`, `Português (Brasil)`, `English` (+ qualquer
  `.qm` avulso em `~/.local/share/amplia/i18n/`).
- Testes fixam o locale (senão as asserções em português quebram).
- Critério de pronto: o app abre em português e em inglês **sem nenhuma string traduzida
  ainda** além do que está no `.ts` de exemplo.

### F6a.1 — Reinício da interface (concluída)

- `MainWindow::setRestartHandler()` + `restartForLanguage()`; `main()` guarda a janela num
  `shared_ptr` e recria no mesmo processo; `QMessageBox` com "Reiniciar agora" / "Na próxima".
- Escape `AMPLIA_RESTART_TEST` para testar sem clique.

### F6b — Tradução de verdade (concluída)

- `amplia_en.ts` preenchido; espanhol opcional (é o próximo idioma com mais retorno).
- Revisão visual idioma a idioma: rótulos de largura fixa, menus, diálogos, barra de status.
- `CONTRIBUTING-TRANSLATIONS.md`: como traduzir, como testar com `.qm` avulso, o que não
  traduzir (display), como abrir PR.
- Critério de pronto: app inteiro em inglês sem sobra em português.

### F6c — Documentação pública (concluída)

Decidido em D-079: **um arquivo só**, português no topo, separador e inglês abaixo — com
`[English](#english)` no cabeçalho e `[↑ Português](#amplia)` na metade inglesa.

- [x] `COPYING` (GPL-3.0 verbatim) e `NOTICE` (dependências, licença comercial sob consulta,
      não afiliação, código de terceiros).
- [x] `ESTADO.md` movido para `docs/NOTAS-DE-SESSAO.md` e ignorado no git; README cita as notas
      como registro de desenvolvimento.
- [x] README em português: motivação e histórico, captura, tabela de fases corrigida, decisões
      com link para os ADRs, limites conhecidos, traduções, licença e créditos.
- [x] Metade em inglês (não é tradução literal: mesmas seções, frases mais curtas).
- [x] `NOTICE` revisado na hora de publicar binário (versões de dependência do runtime).
- [x] `## Instalar o pacote pronto` nas duas línguas, com o bundle da release e a remoção.
- [x] Galeria de capturas (biblioteca, humor, ajuda) e a imagem da fila junto do parágrafo dela.
- [x] Crédito a quem traduz: `help/idiomas.txt` alimenta o Sobre, e o crédito é do autor do PR.

## Reordenação de 11/12 — alcance antes de gosto

Decisão do autor depois da 1.3.0 (análises compartilhadas prontas): **o que traz gente nova vem
antes do que dá conforto a quem já está aqui**. A F7 (empacotamento e alcance) sobe para a frente
da fila; a F4B (conversão) desce para depois do Windows; a F6 (perfis) fica condicional à adesão.

| Ordem | Fase | Por quê |
|---|---|---|
| 1 | **QoL curto** (itens 40, 41, 37.1) + **F5 resto** (rodapé com herdadas) | barato, fecha o que o uso apontou e o que a 1.3.0 deixou pela metade |
| 2 | **F7a–d** (AppImage, `.deb`, `.rpm`, portátil) **+ F7g** (importar dados do Flatpak) | é o que permite instalar fora do Flatpak sem perder a biblioteca |
| 3 | **F7h** (uma release só) + **F7f** (Flathub) | transforma os formatos em canal de distribuição |
| 4 | **F7i** (Windows) | o custo grande, e o maior mercado: 4–6 semanas |
| 5 | **F4B** (conversão) | depois do Windows, como pedido: ferramentas externas já resolvem, e centralizar é conveniência, não porta de entrada |
| 6 | **F6** (perfis) | só com adesão que justifique — custo sem retorno até lá |
| — | **F8/F9** (skins, plugins) | seguem no fim, como estavam |

O que **não** muda: o Flatpak continua sendo o pacote oficial de referência (D-130) e cada fase
concluída sai nele; a dívida dos controladores do `MainWindow` continua valendo como preparação
antes de uma fase grande (ver "Dívida técnica" no fim deste arquivo).

---

## R2.1 — Empacotamento e alcance (era F7; inclui Windows desde 26/11)

Publicar deixa de ser só Flatpak: **cada fase concluída sai em todos os formatos disponíveis**
(D-130), e a revisão R2.1 cria os formatos que faltam. A ordem abaixo é por retorno, não por
facilidade.

Base de compatibilidade: **glibc 2.36** (Debian 12), que cobre a maior parte das máquinas em
uso. O binário do Flatpak **não serve de referência** para o AppImage — ele nasce contra o SDK
6.10. AppImage, `.deb` e `.rpm` são compilados dentro de um contêiner com essa base, não no SDK.

O Ubuntu 22.04 foi descartado como base: o FFmpeg 4.4 dele nem compila o `decoder_ffmpeg.cpp`
(o código usa a API de canais do FFmpeg 5). O Qt 6.8.3 vem do `aqtinstall`, porque o Qt do
Debian é antigo demais. O GCC 12 do Debian não tem `std::chrono::clock_cast`, então
`src/core/src/file_info.cpp` tem o caminho alternativo.

- [x] **R2.1a — AppImage** (feito em 12/12, D-169): `packaging/docker/Dockerfile.package`
      (Debian 12 + Qt 6.8.3 do aqt + nfpm); `scripts/build-packages.sh appimage`;
      `cmake --install` num `AppDir/usr`; `linuxdeploy` + `linuxdeploy-plugin-qt` fechando o
      arquivo. Empacotados: Qt 6 (xcb **e** wayland — plugins de plataforma copiados à mão,
      porque o plugin-qt só levou os `iconengines`), a família `libxcb-*` (sem ela o xcb do
      Qt 6.5+ não abre), `libwayland-*`, FFmpeg, TagLib, SQLite, `libsystemd` e
      **`libpipewire`/`libspa`**. Todo `libQt6*.so.6` vem do Qt empacotado: misturar com o
      Qt do host dá erro de versão de símbolo (`Qt_6.11 not found`). `.desktop`, `.svg` e o
      AppStream metainfo saem de `packaging/`.
- [x] **R2.1b — `.deb`** (feito em 12/12, D-169): mesmo `AppDir` em `/opt/amplia` + wrapper
      em `/usr/bin/amplia`, montado com **nfpm**. Ao contrário do plano original, o `.deb`
      **embarca** Qt/FFmpeg: o pacote é autossuficiente e funciona em qualquer glibc 2.36+,
      sem depender da versão de Qt da distro.
- [x] **R2.1c — `.rpm`** (feito em 12/12, D-169): mesma receita, `nfpm` gerando o RPM.
- [x] **R2.1d — portátil `.tar.gz`** (feito em 12/12, D-169): o `AppDir` com um wrapper
      `AppRun` próprio, para quem não tem FUSE ou prefere rodar de uma pasta.
- [ ] **R2.1e — AUR (`PKGBUILD`)**: arquivo no repositório, compilando do fonte; a comunidade
      mantém. Sem binário nosso.
- [ ] **R2.1f — Flathub**: publicar a entrada da loja (metainfo, capturas, revisão do `NOTICE`),
      não só o Flatpak instalado localmente.
- [ ] **R2.1g — importar dados do Flatpak**: Preferências ▸ "Importar dados do Flatpak" copia
      INI, `library.db` e presets de `~/.var/app/io.github.cassiofiorin.Amplia/` para
      `~/.config/cassiofiorin/` e `~/.local/share/cassiofiorin/Amplia/`. Sem isso a biblioteca
      indexada "some" na primeira abertura fora do Flatpak.
- [~] **R2.1j — atualizações dentro do app**: Ajuda ▸ "Verificar atualizações…" consulta a
      última release, baixa o arquivo do formato em uso, confere **tamanho + SHA-256** contra o
      `SHA256SUMS` do release e oferece "Instalar agora" / "Depois". Confirmando, o Amplia encerra
      pelo caminho normal e um ajudante troca o arquivo depois que o processo some (`.bak` e
      reabertura; `.deb`/`.rpm` vão para o instalador gráfico; Flatpak usa `flatpak update`).
      Especificação completa no item 43 do `BACKLOG.md` e em **D-170**. Implementado no Windows
      em 14/12 (commit `1705ef6`): consulta/atualizado, aviso pendente e confirmação testados;
      desde 14/12 o release v1.3.2 publica o `SHA256SUMS`; falta validar o download/instalação
      contra uma release real e os ajudantes Linux.
- [ ] **R2.1h — uma release só**: a tag `vX.Y.Z` gera Flatpak + AppImage + `.deb` + `.rpm` +
      `.tar.gz` no mesmo workflow, com checksums e notas de versão.

- [x] **R2.1i — Windows**: **compilou e rodou no Windows em 13/12, e foi publicado na release
      v1.3.2 em 14/12** (instalador `setup.exe` e portátil `portable.zip`, com hashes no
      `SHA256SUMS`). O spike fechou a parte
      de código: `IMediaServer`/`MediaHooks`, `makeDefaultAudioOutput()`, WASAPI compartilhado
      com buffer de 30 ms e MMCSS, SMTC por C++/WinRT, CMake com ramo `WIN32` e aliases do
      vcpkg, icon/manifesto/recurso de versão, Inno Setup por usuário (sem UAC), `vcpkg.json`,
      preset `windows`, workflow `windows.yml`, `scripts/setup-windows.ps1` (instala o
      ambiente) e `scripts/build-windows.ps1` (gera instalador, portátil e `SHA256SUMS`).
      Provado na máquina do autor: o MSVC compila, o `.exe` toca a mesma biblioteca, o
      instalador instala e desinstala em silêncio e o portátil cria `data\` ao lado. O diário
      — ambiente, erros e correções — está em **`docs/WINDOWS.md`**.
      Em 14/12 entraram o chrome próprio em todas as janelas auxiliares, o auto-update, a
      persistência nativa de posição/tamanho e o encaixe magnético da Biblioteca e da playlist
      externa (sem mover o grupo) e os artefatos finais do commit `b3d790c` (hashes em
      `docs/WINDOWS.md`). No commit `268fc54` vieram a correção da moldura do Equalizador ao
      reabrir, o ícone do app na taskbar, o título rolante e os botões de mídia na miniatura
      da taskbar; o commit `48fdaea` refaz a adição dos botões no `TaskbarButtonCreated` e
      retira a capa da miniatura (o `SetThumbnailClip` retorna S_OK sem efeito nesta taskbar
      Windows 11; decisão do autor, m03349).
      Nos commits `6e50a8b` e `486058e` entraram as correções de robustez da revisão do
      Windows (moldura maximizada e hit-test, taskbar, remux, playlists, auto-update,
      instância única/argumentos, geometria e WASAPI/SMTC); o complemento `486058e` restringe
      o desconto da borda maximizada a quando o Windows estende a janela além da área de
      trabalho (na principal, cliente final 2560x1032 em 2560x1032); o upgrade de `97b23bf`
      para `486058e` foi ensaiado em `%TEMP%` preservando INI e biblioteca.
      Nos commits `33a92ab` e `6f8f611` entraram a geometria lógica versionada (DPI), o vão
      vertical de 8 px e o compacto natural de 283 px, o limite do painel integrado à área
      útil, a taskbar de largura fixa (40 U+00A0 no título nativo), o ajudante com BOM,
      pendência preservada, rollback restrito à falha, limpeza de backups e log mantido, o
      gate de `ctest` e o zip portátil no CI, a assinatura de exe/setup via `signtool` e a
      recriação do `ITaskbarList3`; `ctest` 11/11, `verify-windows-build.ps1` sem falhas e
      ajudante de sucesso/falha ensaiado em portátil. Hashes em `docs/WINDOWS.md`.
      O commit `b5b9b8a` fechou a corrida da instância única no Windows com mutex nomeado,
      `listen` antes da janela e `QLocalServer::UserAccessOption`; testado com 5 rodadas
      simultâneas (1 processo) e `--preferences`, `ctest` 11/11 e verify sem falhas.
      O commit `537131e` (14/12) passou a conferir a entrega dos dados da segunda instância
      (write completo, `waitForBytesWritten` só com bytes pendentes e `bytesToWrite()`
      zerado antes de desconectar; em falha a sonda devolve false, e no Windows o processo
      sai com erro depois das tentativas). A build final do `537131e` tem setup
      25.384.938 bytes (`6e0513c57a4f3e4d8469aa8ae7a638f3f9ac6c585e09baaa0cd628ddb7705767`)
      e portátil 33.096.468 bytes
      (`02a3abd595a907784544cc089c613eeb629583d2bd50db7ac0ab2f3bcbd9911d`), com hashes em
      `docs/WINDOWS.md`; `ctest` 11/11 e `verify-windows-build.ps1` 0 falhas.
      **Validação externa que ainda falta** (checklist em `docs/WINDOWS.md` §4): botões do SMTC
      numa barra de mídia real, CI Windows em runner real (a única execução, em `e895311`,
      falhou no *Configure*), troca de dispositivo de áudio em tempo real, download/instalação
      do auto-update contra uma release real, DPI real 100–200% (o simulado foi com
      `QT_SCALE_FACTOR`), multimonitor e VM limpa. A assinatura de código foi descartada por
      decisão do autor (m06862; o custo de uma CA confiável não se justifica); o release Windows
      sai sem assinatura e o SmartScreen mostrará “editor desconhecido” na primeira execução.

- [ ] **R2.1k — assinatura dos arquivos do release (Sigstore/cosign keyless — caminho mapeado
      em 15/12, sem data)**: o caminho registrado pelo autor como preferido para provar
      autenticidade e integridade dos assets além do `SHA256SUMS` (D-176). Assinar com
      `cosign sign-blob` no modo keyless — certificado efêmero da Fulcio e assinatura
      registrada no log de transparência Rekor —, verificando com bundle + trust root (o
      cosign v3 permite verificação offline). Quando a build estiver no GitHub Actions
      (R2.1h), o modo keyless usa OIDC e pode vir junto das **artifact attestations** do
      GitHub, gratuitas em repositório público (`gh attestation verify`). O `minisign`
      continua como opção leve (Ed25519 no `SHA256SUMS`). Isso **não** resolve o SmartScreen:
      o Windows só confia em Authenticode, e para isso a única alternativa gratuita levantada
      foi a SignPath Foundation (OSS, build por GitHub Actions, sujeito às condições dela).
      Nada implementado.

**Fora por enquanto:** Snap (loja própria e sandbox a manter) e Nix — entram se houver pedido. macOS
fica fora do roadmap: exigiria CoreAudio e outro ciclo de vida de janela, sem público estimado.

**Pronto quando:** uma tag publica todos os formatos de uma vez; o AppImage abre numa máquina
com glibc 2.35 sem instalar nada; o `.deb`/`.rpm` abrem com a biblioteca que veio do Flatpak já
importada; e o `.exe` toca a mesma biblioteca no Windows, com o mesmo banco e os mesmos presets.

## F10 — Conversão de formatos (era F4B)

**Reordenada em 11/12 (autor):** sai de depois do QoL e vai para **depois do R2.1, inclusive o
Windows**. O motivo é o retorno: conversão já tem boas ferramentas externas e não traz gente nova
para o app, enquanto instalar em qualquer sistema é o que permite a expansão — e centralizar tudo
numa ferramenta só deixa de ser urgente quando o resto do caminho já está fechado. A ideia
continua a mesma, vinda do plugin de conversão do Winamp.

O que o runtime já entrega: `libavformat`/`libavcodec` são dependências do decoder e o
`libmp3lame` está no `org.kde.Platform` — codificar é código nosso, não empacotamento. Saídas
possíveis no mesmo dia: **MP3** (CBR e VBR com presets do LAME), **FLAC** (sem perda), **Opus** e
**Vorbis**.

- [ ] Diálogo **Converter…** na playlist, na Biblioteca e no Alt+3: formato, qualidade, pasta de
      destino e "manter o original"
- [ ] Fila de conversão com progresso por faixa e **cancelar** — uma conversão por vez, sem travar
      a interface
- [ ] Tags e capa levadas junto: reusa `TagFields` e o escritor da **D-147**
- [ ] Nome de arquivo previsível (`Artista - Título.mp3`), com sufixo quando já existe
- [ ] Opção **"adicionar à biblioteca"** ao terminar, para fechar o ciclo com a indexação
- [ ] Medir: uma faixa de 4 min para MP3 192 kbps deve ficar na mesma ordem de grandeza do tempo
      de leitura do arquivo; se ficar muito acima, o gargalo é o transporte, não o encoder

Fora do escopo do primeiro corte: recodificar vídeo, converter em lote com regras por pasta e
presets nomeados pelo usuário. O desenho da fila deixa espaço para os três.

**Estimativa como o `docs/ESTIMATIVAS.md` passou a pedir:** 8–16 horas de relógio para o corte
completo, 3–4 horas para o caminho curto (só MP3, VBR, sem fila).

---

## F11 — Plugins `.so` (era F9; foi F4 em 26/11)

- [ ] ABI C versionada (`amplia_plugin_v1`)
- [ ] Pontos de extensão: DSP e visualização
- [ ] Carregamento por diretório de plugins + isolamento de falha (plugin não derruba o app)
- [ ] Plugin de exemplo no repositório

**Pronto quando:** um plugin de DSP externo altera o som sem recompilar o app.

---

## F12 — Skins clássicas (`.wsz`) (era F8; foi F7 em 26/11)

Foi a **F7** entre 20/11 e 12/12 (na época a F5 ficou reservada para os atalhos e a F6 para a
busca de tags, que está em pausa); virou **F12** em 12/12, quando a numeração passou a separar
revisão (R) de expansão (F).

Alinhado em 20/11: **só skins clássicas**, que é o que o acervo público guarda — o
[Winamp Skin Museum](https://skins.webamp.org/) expõe mais de 100 mil `.wsz` vindos da
coleção do Internet Archive. Skins "modern" (`.wal`, Wasabi XML + Maki) ficam de fora: são
um motor de interface inteiro, e o próprio autor do Webamp desistiu delas.

O que uma skin clássica **é**, na prática: um conjunto de bitmaps com coordenadas fixas
(`main.bmp`, `cbuttons.bmp`, `numbers.bmp`, `text.bmp`, `posbar.bmp`, `volume.bmp`,
`shufrep.bmp`, `monoster.bmp`) mais um `viscolor.txt` com os 24 tons do espectro. O visual
é a imagem; o comportamento continua sendo o nosso.

**Consequência do Wayland (medida em 20/11, D-081):** o protocolo não permite posicionar
janela nem esconder uma janela da barra de tarefas — só diálogos **modais** recebem
`xdg_toplevel.set_parent`. Logo, o modelo original de **três janelas acopladas** (main, PL, EQ
se movendo juntas) não é reproduzível no Wayland. O caminho é a skin em **janela única**: a
imagem compõe main + playlist + EQ como painéis internos, arrastáveis *dentro* da janela
(é o que o Webamp faz no navegador). Multi-janela fica como recurso **só de X11**.

**Consequência de arquitetura:** skin é um **modo de UI alternativo**. Não dá para "vestir"
widgets Qt com esses sprites — em modo skin a janela inteira passa a ser composta com
`QPainter` a partir dos recortes, com regiões de clique mapeadas. O layout moderno fica
desativado enquanto uma skin está ativa, como no original.

- **F5a — janela principal**: leitor do `.wsz` (zip, com fallback para BMP/PNG soltos),
  `main.bmp`, transporte com estados, números, posbar, volume, `viscolor.txt` no espectro.
  *2–3 sessões.*
- **F5b — janelas auxiliares**: playlist editor e equalizador em janelas próprias, fontes
  bitmap, `pledit.txt`. *2 sessões.*
- **F5c — fidelidade**: windowshade, regiões/máscaras, animações de sprite, double-size e
  escala. *2–3 sessões.*

**Riscos conhecidos**

- **Wayland**: a skin clássica pressupõe três janelas posicionáveis e "coladas". O compositor
  não deixa o cliente posicionar janela, então o encaixe do original se perde; a mitigação é
  desenhar as três numa janela só (menos fiel) ou aceitar janelas soltas.
- **Licença**: o formato não é protegido, cada skin tem a licença do autor. Carregar arquivos
  locais e nunca redistribuir nos deixa na mesma posição de VLC/Audacious/Qmmp, que já tocam
  `.wsz` no Linux.

**Pré-requisitos baratos (feitos antes de começar):** cores centralizadas num `Theme` (F2D),
desenho separado do layout (o `DisplayPanel` já se pinta sozinho) e nenhuma geometria sagrada
no motor de áudio.

**Pronto quando:** um `.wsz` clássico carrega e a janela principal fica visualmente
equivalente à do Winamp 2.x, com transporte, números, posição e volume respondendo.

## F13 — Perfis compartilhados (era F6; condicional à adesão)

**Reordenada em 11/12 (autor):** fica **parada até haver uso que justifique**. Perfil é
empréstimo de gosto: sem gente suficiente usando o app e trocando análises, é custo sem retorno.
O gatilho para retomar: existir circulação real do arquivo de análises (F5) ou pedido de usuários
— e aí o perfil nasce sobre um dataset que já anda.

O gosto cabe num arquivo: agitação, tom, estabilidade, mistura e léxico, com nome e autor. É o
`HumorPreset` que já existe, exportável ([`COMPARTILHAMENTO.md`](COMPARTILHAMENTO.md) §6).

- [ ] **Exportar perfil** a partir de um preset salvo (`amplia-perfil/v1`, JSON)
- [ ] **Importar perfil** como preset salvo, com o autor no nome; presets de fábrica não mudam
- [ ] Nada de histórico sai do banco: nem skip, nem playcount, nem data

**Pronto quando:** um perfil salvo numa máquina abre na outra e toca a mesma estação.

---

## F3.1 — Capa de álbum (absorvida pela F4 em 26/11)

Saiu da F3 a pedido do autor: é semi-cosmético e não muda achar música.

- [ ] Ler a capa embutida nas tags (e a `folder.jpg`/`cover.jpg` da pasta como queda)
- [ ] Cache em disco por álbum, com tamanho limitado
- [ ] Mostrar no painel do player, no Alt+3 e na lista da Biblioteca

**Pronto quando:** a capa aparece no Alt+3 sem abrir o arquivo duas vezes.

---

## Atalhos do Winamp (a F5 antiga — concluída)

Renumeração de 20/11: a F5 é a paridade de **teclado** com o Winamp 2.x, que é barata e
aparece a cada uso — e fica na frente de funcionalidades grandes.

**Já implementado**

| Tecla | Ação |
|---|---|
| `Espaço` | tocar/pausar |
| `X` / `C` / `V` | tocar / pausar / parar |
| `Z` / `B` | anterior / próxima |
| `L` / `Shift+L` | adicionar arquivos / pasta |
| `Ctrl+O` / `Ctrl+N` / `Ctrl+S` | abrir playlist / nova / salvar |
| `,` / `J` / `Num .` | ir para a faixa (Jump to File) |
| `Alt+3` / `Alt+G` / `Ctrl+P` | informações / equalizador / preferências |
| `S` / `R` / `Ctrl+Shift+R` | sorteio / repetir / embaralhar lista |
| `Delete` / `Ctrl+Delete` / `Ctrl+Shift+Delete` | remover / manter só a seleção / limpar |
| `Ctrl+R` / `Ctrl+Shift+1..3` | inverter / ordenar por título, arquivo, caminho |
| `Alt+Delete` | remover inexistentes |
| `Ctrl+J` | ir para o tempo… |
| `1`…`9` / `0` | pular para 10%…100% da faixa |
| `Ctrl+Z` / `Ctrl+B` | início / fim da lista |
| `Alt+↑` / `Alt+↓` | mover a seleção na playlist |
| `Ctrl+F` | abrir a pasta da faixa selecionada (playlist) |
| `Ctrl+V` | parar depois da faixa atual (alias de `Shift+R`) |
| `Ctrl+Alt+B` / `Ctrl+Alt+I` / `Alt+I` | marcadores: adicionar a faixa atual / editar / marcar a seleção |

**A implementar (mapa clássico)**

- `←` / `→` → retroceder/avançar 5 s; `↑` / `↓` → volume.
- `Ctrl+T` → alternar decorrido/restante no relógio.
- `Ctrl+L` → adicionar URL.
- `Alt+W` / `Alt+E` / `Alt+L` → mostrar janela, editor de playlist, biblioteca.
- `T` (sempre no topo), `D` (double size — depende da F7), `Esc` (fechar diálogos).
- `Ctrl+A` selecionar tudo (hoje `Ctrl+Alt+A`), `Ctrl+Alt+A` como alias.
- `R` já cicla repetir; falta o terceiro estado ser anunciado na barra.

**Fora de escopo:** teclas que só faziam sentido com janelas que não temos (skin browser,
visual plug-in, ML) e macros/plugins de teclado.

**Pronto quando:** o mapa clássico acima funciona sem conflito, e a janela de atalhos
(`Ctrl+?` ou Ajuda ▸ Atalhos) lista o que existe.

## F6B — Busca de tags (absorvida pela F4 em 26/11)

Avaliada em 20/11 e parada na época ("chegando lá avaliamos o custo"); a F4 entregou a busca por
texto no Alt+3 e o lote com revisão. O que sobrou dela está na própria F4 como refino (comparação
campo a campo no diálogo) e o resto — capa do Cover Art Archive como opção separada — continua
aqui, sem data. A rota com fingerprint (AcoustID) está em **"Funções desejadas, mas ainda fora de
planejamento"**, no fim deste arquivo.

## Avaliado e descartado

**Vídeo (F6, recusada).** O Winamp original abria MPG/AVI/WMV via DirectShow. Reproduzir
isso no Amplia custaria 3–5 sessões e traria os riscos que o app hoje não tem: saída de
imagem, sincronia áudio-vídeo, frames perdidos no redimensionamento, decode por hardware.
O decode em si é grátis (o FFmpeg já está linkado) — o trabalho é todo no output. Fica de
fora por decisão (D-043), e a aplicação continua leve. Quem tentar abrir um vídeo recebe
uma explicação com atalho para o player do sistema.

**Captura da saída do sistema** (visualizar outros apps): exigiria permissão de captura e
mostraria áudio alheio. O visualizador da F2C mede só o sinal do Amplia.

## Depois (avaliado, não planejado)

### Porte para Windows — "possível, não planejado"

Objetivo de longo prazo declarado pelo autor: um player multiplataforma, compartilhável com
amigos que usam Windows e querem um Winamp com cara de 2026.

O que o porte exige (nada disso está no escopo atual):

- **Saída de áudio**: implementar `IAudioOutput` sobre **WASAPI** (compartilhado, evento,
  float32). Gapless, EQ, analisador, ReplayGain e scrobble não mudam — trabalham em PCM.
- **Integrações**: MPRIS → SMTC; bandeja e atalhos já são Qt.
- **Instância única**: socket abstrato do `QLocalServer` é Linux-only → named pipe.
- **Permissões de arquivo**: `statvfs`/`::access`/`unistd.h` precisam de versão Windows.
- **Empacotamento**: zip portátil ou MSIX, `windeployqt`, FFmpeg/TagLib empacotados,
  assinatura para não cair no SmartScreen.

O que o porte **não** exige: reescrever interface, temas, playlist, biblioteca, equalizador,
scrobble ou analisador — todos são C++20 + Qt/FFmpeg/TagLib/SQLite.

### Porte para Android — em espera interna

Avaliado em 14–15/12 e deixado em espera interna por decisão do autor (m28413). Android **não é
um pacote a mais, mas não exige interface nova**: o app em Qt Widgets compila para Android, e a
mesma interface do player combinado (display + playlist + fila) com a Biblioteca paginada é
reaproveitada com um modo Android (menu hambúrguer no lugar do `QMenuBar`, toque no lugar de
hover/mouse, casca desktop fora, ajustes de retrato). O código novo de verdade é a camada de
plataforma: SAF/MediaStore, AAudio + foco, serviço em primeiro plano/`MediaSession`, APK/AAB +
Play Store, cross-compile de FFmpeg/TagLib/SQLite. O celular **só toca**: sem medição de BPM/tom,
sem edição/busca de tags e sem curadoria; as tags viajam nos arquivos e as medições vêm do TSV
`# amplia analises norm/v1` exportado pelo desktop. Estações e humor ficam, com o motor puro de
`src/library` e histórico no SQLite local. Estimativa: a da avaliação (MVP 2–4 semanas depois de
UI nova em QML; paridade 2–4 meses) fica revista — com Widgets reaproveitado, o MVP depende do
protótipo da camada de plataforma em aparelho real. O plano completo está em
[`docs/ANDROID.md`](ANDROID.md) (D-175); retomar só por pedido do autor.

## Dívida técnica — o `MainWindow` precisa de controladores

A auditoria externa apontou o tamanho do `src/ui/main_window.cpp`: **5.587 linhas e 163 métodos**
(era 4.338/115 antes da fila e do humor). Ele acumulava quatro papéis: janela, player, fila e
biblioteca. Não é urgente, mas cada entrega nova fica mais caro.

- [x] Extrair `PlaylistController` (carregar/salvar, ordens, enfileirar, arrastar)
- [x] Extrair `QueueController` (fila, origens, sementes, painel)
- [x] Extrair `LibraryController` (raízes, varredura, humores, prévia)
- [x] `MainWindow` fica só com janela, menus, atalhos e o que liga os três

**Pronto quando:** nenhum controlador passar de ~1.200 linhas e o `main_window.cpp` ficar abaixo
de 2.000.

**Feito em 15/12/2026**: `main_window.cpp` com 1.788 linhas, `queue_controller.cpp` com 188,
`library_controller.cpp` com 1.004 e `playlist_controller.cpp` com 571; o restante do
`MainWindow` foi dividido em `main_window_{playback,settings,events,theme,tray,tools,visual}.cpp`,
os helpers foram para `main_window_helpers.h/.cpp` e os includes comuns para
`main_window_common.h`. `ctest` 11/11 verde e `lupdate` mantendo o contexto `MainWindow`
(D-173).

## Funções desejadas, mas ainda fora de planejamento

Coisas que foram pensadas, avaliadas e **deliberadamente deixadas de fora** — não são dívida, não
têm data e não bloqueiam fase nenhuma. Ficam escritas para quem quiser retomá-las, inclusive
alguém de fora do projeto.

### Fingerprint de áudio (AcoustID / `libchromaprint`)

Era o penúltimo item da F4, como **critério de desempate** do autotag: quando dois candidatos do
MusicBrainz empatavam na pontuação, o fingerprint de áudio dizia qual é a mesma gravação. Saiu em
27/11 por decisão do autor: o desempate **já tem solução melhor** — a tela de revisão, com a
pessoa olhando os dois lados campo a campo. O custo não se justificava: `libchromaprint` não
existe no `org.kde.Platform` (teria de virar módulo compilado no manifesto) e o AcoustID exige
**chave de API registrada em nome do projeto**, a primeira dependência de credencial de terceiro
do app.

Se alguém quiser retomar: o módulo do Flatpak é o primeiro obstáculo, a chave do AcoustID o
segundo, e o lugar de encaixe é `autotagScore`/`rankCandidates` (hoje em
`src/library/src/autotag.cpp`), como um peso a mais quando os dois primeiros candidatos estão a
menos de `kAutoMargin` entre si. Também serve à F5, para casar "mesma gravação" entre bibliotecas
de pessoas diferentes.
