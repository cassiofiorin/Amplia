# Plano do Android — em espera interna

Documento interno de planejamento, registrado em **15/12/2026** por pedido do autor (m29109),
com o que foi combinado nas conversas de 14 e 15/12. **Não é compromisso público, não entra na
vitrine nem nas notas de release** (princípio 7 — "Provar antes de prometer"), e a implementação
**não começou**: a retomada depende de pedido do autor (m28413 — "Certo, vamos deixar isso em
espera interna"). A decisão de registrar o plano está em D-175.

## Decisão

- Android **não é "mais um pacote"** do mesmo app, mas **não exige interface nova**: o app em
  Qt Widgets compila para Android, e a interface — a mesma do player atual combinado, com
  adaptações para o retrato e o toque — é **reaproveitada** com um modo Android (mudanças
  condicionais por `#ifdef Q_OS_ANDROID`). O que é código novo de verdade é a **camada de
  plataforma** (áudio, `MediaSession`, arquivos/permissões e empacotamento). QML fica como opção
  de UX futura, não como requisito técnico (validação de 15/12).
- **Agora, não.** A recomendação da avaliação de 15/12 foi de não começar; o autor concordou em
  deixar o assunto em espera interna e pediu só o registro do plano.
- **Vitrine:** o `summary` do metainfo diz `(Android em planejamento!)`
  (`packaging/io.github.cassiofiorin.Amplia.metainfo.xml:6-8`). A auditoria de 15/12 apontou a
  tensão disso com o princípio 7; a decisão de manter ou retirar da vitrine é do autor e ainda
  não foi tomada.

## Base reaproveitável

`src/` tem 33.476 linhas; **9.772 delas (~29%)** estão nas bibliotecas sem interface. Para o
celular, o aproveitamento é `core` + `library` + parte de `scrobble` — `tags` fica de fora, por
ser o editor (curadoria):

| parte | linhas | depende de | no Android |
|---|---:|---|---|
| `src/core` | 4.167 | C++20 + FFmpeg; PipeWire/WASAPI só nas duas implementações de saída | motor de reprodução (`PlayerEngine`, 48 kHz em `src/core/include/wamp/types.h:56`), decodificação, leitura de tags via FFmpeg (`metadata.cpp`), equalizador, ReplayGain, playlists, análise |
| `src/library` | 4.151 | C++ puro + SQLite | banco e consulta da biblioteca (`tag_cache`), estações e humores (`radio.cpp`/`radio.h`), `norm/v1` e TSV (`share.cpp`/`share.h`, `work_key`), plano de análise |
| `src/tags` | 855 | TagLib | editor de tags e remux (curadoria) — **fora do escopo do celular**; a leitura normal de metadados já é feita pelo `core` via FFmpeg |
| `src/scrobble` | 599 | QtCore/QtNetwork | scrobble (opcional; depende de conta do usuário) |
| `src/platform` | 1.035 | QtCore + MPRIS (sd-bus) / SMTC | trocado por uma implementação Android (`IMediaServer`) |
| `src/ui` | 22.669 (~67%) | Qt Widgets (19 classes `QDialog`/`QWidget`/`QMainWindow`, 21 `.exec()`) | **reaproveitada** com adaptações de modo Android — compila para Android (Qt Widgets é suportado); interface a mesma, com ajustes de retrato, toque, menu e casca desktop |

As costuras já existem: `IAudioOutput` (`src/core/include/wamp/audio_output.h`) é a interface de
saída; `PlayerEngine` recebe o PCM pelo ring buffer; `IMediaServer`
(`src/platform/include/wamp/media_server.h`) é a interface de integração com o sistema. A saída
e o servidor de mídia atuais são escolhidos em `makeDefaultAudioOutput()`
(`src/core/src/audio_output_factory.cpp`).

## Interface acordada (m28351)

Proposta do autor, aceita na avaliação: **a mesma interface do player atual combinado**, com
**paginação na Biblioteca**, reaproveitando o Qt Widgets — o código da camada de apresentação é
o mesmo, com adaptações condicionais para Android; não há reescrita em QML.

- **Player combinado**: a janela principal já é display + playlist + fila; o painel da playlist e
  o da fila dividem a altura num `QSplitter` vertical. No celular, a mesma composição, com o
  layout adaptado ao retrato e ao toque.
- **Biblioteca paginada**: páginas carregadas do banco (`LIMIT`/`OFFSET`), em vez de trazer as
  7.651 faixas de uma vez. Fica para o desenho: o tamanho da página e se as ações em lote valem
  para a página ou para a consulta filtrada inteira.
- **A casca desktop desaparece**: barra de título própria, barra de menus, bandeja, atalhos de
  teclado, geometria salva, atualizador dentro do app e menu de contexto do desktop não existem
  no Android; o ciclo de vida, as permissões e as notificações são da plataforma.
- **Modo Android do Qt Widgets** (validação de 15/12): o `QMenuBar` é o ponto mais frágil no
  Android — vira um botão hambúrguer com `QMenu` flutuante; o resto são adaptações pontuais, não
  reescrita. O APK cresce por linkar Widgets, o que é aceitável para um app de música.

## Como a interface é reaproveitada

Qt Widgets é suportado no Android (a documentação do Qt para Android lista "Qt Widgets for
traditional desktop-style widgets, if needed"; o guia da KDE só recomenda *não* linkar Widgets
pelo tamanho do APK). Portanto `src/ui` compila para Android: `MainWindow` e os controladores,
os diálogos existentes (playlist, fila, biblioteca, equalizador, preferências, temas, análises,
ajuda), QSS/temas, delegates e i18n. As adaptações são condicionais (`Q_OS_ANDROID`):

- **menu**: `buildMenus` perde a barra e ganha o menu hambúrguer/flutuante;
- **toque**: sem hover e sem mouse — tooltips, estilos `:hover`, arrastar linhas da
  playlist/fila, clique direito e bordas de redimensionamento ganham equivalentes por toque
  (botões, pressionar-e-segurar), concentrados no `eventFilter` e nos delegates;
- **casca desktop**: barra de título, bandeja, atalhos (`wireShortcuts`), geometria salva,
  "sempre no topo" e atualizador interno saem;
- **tamanho e layout**: fontes, alvos de toque, `kCompactFloor` e a proporção inicial do
  `QSplitter` no retrato; diálogos `.exec()` podem virar folhas/tela cheia depois, se preciso;
- **arquivos**: o `QFileDialog` já usa o seletor nativo (SAF) no Android, mas os caminhos
  escolhidos por SAF e as permissões pedem uma camada de importação (ver abaixo).

QML **não** é requisito: fica como opção de UX se um protótipo no aparelho mostrar que Widgets é
inaceitável.

## O que entra e o que sai do celular

**Só toca** (m28363): a avaliação das faixas e a curadoria ficam no desktop. No celular não há:

- medição de BPM/tom (a "análise" local);
- edição de tags, busca de tags, lote de análise/edição ou escrita de arquivo;
- qualquer etapa de curadoria da biblioteca.

**Tags viajam com os arquivos**: a leitura de metadados já é feita no `core` — `metadata.cpp` /
`MetadataScanner` leem as tags via FFmpeg —, e a biblioteca local indexa o que o usuário
escolher no aparelho. O editor de tags (`src/tags`, TagLib) fica no desktop.

**Medições vêm do desktop**: arquivo TSV com cabeçalho `# amplia analises norm/v1`
(`src/library/include/wamp/share.h:17`), colunas `key artist album title dur_s bpm key_pc
key_major confidence measurements`. O parser, a validação e o consenso já são C++ puro
(`isShareHeader`, `parseShareLine`, `shareRowValid`, `pickShareConsensus` em
`share.h`/`share.cpp`). O desktop **já exporta a biblioteca inteira ou só um artista**
(`exportSharedAnalyses`, escopos "Só este artista" e "Biblioteca inteira" em
`src/ui/main_window_tools.cpp:250-263`; `TagCache::shareExport("")` em
`src/library/src/tag_cache.cpp:1321`), então o celular precisa apenas **importar de novo** um TSV
atualizado. O que entra no banco local como herança de outro fica com a origem compartilhada
(`analyzed = 2`, origem `shared`, D-161); como o celular não mede, não há medição local a
sobrescrever.

**Estações e humor ficam** (m28369): "estações/humor é importante no mobile". O motor é C++ puro
de `src/library` (`radio.cpp`/`radio.h`: `radioHumorReading`, `radioScore`, `radioPick`,
`recordRadioEvent`, `recentPlays`, `factoryHumorPresets`), com os oito presets de fábrica em
`factoryHumorPresets()` (`src/library/src/radio.cpp:415`): Treino, Alegre, Dia de sol, Trabalho
duro, Dia frio, Pra baixo, Foco e **Estrada**. O preset Estrada foi criado em D-158 (adendo) já
pensando em viagem e num eventual empacotamento móvel. No celular, BPM/tom vêm do TSV importado e
o histórico de pulos/execuções e os presets ficam no SQLite local — sem nuvem e sem telemetria
(princípio 2).

## Camada de plataforma (o custo real)

- **Arquivos**: SAF/MediaStore no lugar de caminhos de arquivo comuns; permissões de mídia do
  Android moderno; o banco local e as capas vivem na pasta privada do app.
- **Áudio**: nova implementação de `IAudioOutput` sobre **AAudio** (PCM float 48 kHz, o fluxo
  atual), com pedido e devolução de foco de áudio (pausar em chamada ou quando outro player
  assume).
- **Segundo plano e controles**: **serviço em primeiro plano** e **`MediaSession`** no lugar de
  MPRIS/SMTC (implementação de `IMediaServer`), para tocar com o app em segundo plano e aparecer
  na notificação e na tela de bloqueio.
- **Empacotamento**: APK/AAB e Play Store (conta de US$ 25 uma vez); toolchain Qt para Android
  (Qt Widgets, com o modo Android; QML opcional); cross-compile de FFmpeg, TagLib e SQLite.
  Licença mantida: GPL-3.0-or-later, com comercial sob consulta (D-079).

## Estimativa

- **MVP**: a estimativa de 2–4 semanas feita na avaliação pressupunha UI nova em QML; revisada em
  15/12 com o reaproveitamento de Widgets, o esforço passa a ser a camada Android (áudio,
  `MediaSession`, arquivos/permissões, empacotamento) e as adaptações de toque — precisa ser
  refeita depois de um protótipo num aparelho real; não é contagem medida.
- **Paridade** com o desktop (o que fizer sentido no formato): 2–4 meses (estimativa da avaliação).
- O custo principal não é o código de biblioteca e estações, que já existe e é reaproveitável,
  nem a interface (que também é reaproveitada); é a camada de plataforma acima — em especial o
  fluxo de arquivos/permissões e o serviço de reprodução em segundo plano.

## O que falta decidir antes de começar

- As adaptações de interface no modo Android (menu hambúrguer, toque em playlist/fila, tamanhos e
  layout do retrato), incluindo o tamanho da página da Biblioteca e o alcance das ações de
  seleção (página × consulta filtrada); QML só se o protótipo em Widgets se mostrar inadequado.
- Como as músicas chegam ao aparelho: o plano assume músicas locais **escolhidas pelo usuário**
  via SAF/MediaStore, sem servidor e sem sincronização.
- Comportamento em segundo plano, notificação e foco de áudio (serviço em primeiro plano).
- Distribuição e assinatura do APK, e eventuais acertos de licenciamento do Qt no Android.

## Decisões relacionadas

- D-079 — licença GPL-3.0-or-later com comercial sob consulta.
- D-130 — cada fase concluída sai em todos os formatos disponíveis.
- D-158 (adendo) — o preset "Estrada", preparando um eventual empacotamento móvel.
- D-161 — TSV `norm/v1`, herança `analyzed = 2` + origem `shared`, consenso, nunca sobrescreve
  medição local.
- D-175 — registro deste plano e da espera interna.
