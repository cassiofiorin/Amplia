# Decisões de arquitetura

Formato curto: contexto, decisão, consequência. Uma decisão só é revista com uma nova
entrada que a substitua explicitamente.

---

## D-001 — Qt 6 Widgets como front-end

**Contexto.** As opções eram GTK4, Qt Widgets e Qt Quick/QML.

**Decisão.** Qt 6 Widgets para a UI da F0–F4; QML fica reservado para a F5.

**Consequência.** Widgets resolvem bem janela compacta, always-on-top e desenho com
`QPainter` — que é o que a UI "aproximada" do Winamp pede. QML entra depois, quando o
requisito for skin com layout arbitrário e animação, sem reescrever o core. Custo: dependência
do runtime `org.kde.Platform`, que é o maior download do projeto.

---

## D-002 — FFmpeg como backend único de decode

**Contexto.** O Winamp usa um plugin por formato (`in_mp3`, `in_flac`, `in_vorbis`…), cada
um com seu decoder e suas peculiaridades.

**Decisão.** Um único caminho de decode via `libavformat`/`libavcodec`/`libswresample`.

**Consequência.** Um só código para 6 formatos, com metadados, capa e gapless no mesmo
lugar. Perde-se o "um plugin por formato" — que só faria sentido se o requisito fosse
compatibilidade com plugins Win32, que está fora de escopo. Se algum formato exigir
decoder próprio no futuro, a interface `IDecoder` já permite.

---

## D-003 — Saída PipeWire nativa, com fallback

**Contexto.** O ponto de atrito do uso via Bottles é a camada de tradução no caminho de
áudio. ALSA direto funciona em qualquer lugar; PipeWire é o servidor real na maioria dos
desktops atuais.

**Decisão.** `pw_stream` como saída principal. Se o serviço não estiver acessível, cair
para o PulseAudio (que conversa com o PipeWire-pulse) e, por último, ALSA.

**Consequência.** Latência baixa e integração com o mixer do desktop. Custo: três backends
para manter; a interface `IAudioOutput` mantém isso isolado em um arquivo por backend.

---

## D-004 — Formato interno fixo: F32 estéreo 48 kHz

**Contexto.** Arquivos vêm em 44,1/48/96 kHz, mono/estéreo, 8–32 bits.

**Decisão.** Converter tudo uma vez, na entrada, para F32 intercalado 48 kHz estéreo.

**Consequência.** EQ, plugins e saída lidam com um único layout — sem `switch` de formato
espalhado. Custo: um resample para arquivos de 44,1 kHz, feito pelo swresample (decente),
em vez de pelo servidor.

---

## D-005 — SQLite para a biblioteca

**Contexto.** O `ml_local` do Winamp tem banco próprio e é acoplado a COM/Wasabi.

**Decisão.** Reimplementar sobre SQLite, com esquema próprio.

**Consequência.** Consultas, FTS5 e migração trivial; independência total do código antigo.
Custo: nenhuma compatibilidade com o banco antigo do Winamp (não é requisito).

---

## D-006 — Plugins próprios em `.so`, sem carregador PE

**Contexto.** "Suporte a plugins" é o item que decide se o projeto precisa de emulação.

**Decisão.** API própria, bibliotecas `.so`, ABI versionada em C.

**Consequência.** Nada de Wine no caminho. O ecossistema de plugins Winamp não é
compatível — decisão consciente, registrada aqui para não ser reaberta por acidente. Um
bridge Wine dedicado a plugins específicos fica como experimento isolado, nunca como
dependência.

---

## D-007 — Projeto privado; o fonte do Winamp é especificação

**Contexto.** A licença do Winamp (WCL 1.0, cláusula 5) proíbe distribuir versões
modificadas e forks.

**Decisão.** Código em repositório privado, sem publicação. O fonte do Winamp é lido como
referência de comportamento, nunca copiado para `amplia/`.

**Consequência.** Portfólio se apoia em demo, screenshots e documentação. Copiar trechos
do Winamp para dentro de `amplia/` contaminaria o projeto inteiro — a regra é "reimplementar
a partir do comportamento, escrever o código do zero".

---

## D-008 — Identificador `io.github.cassiofiorin.Amplia`

**Contexto.** O Flatpak exige um app-id estável, usado também em D-Bus e nos caminhos de
configuração.

**Decisão.** `io.github.cassiofiorin.Amplia`.

**Consequência.** Renomear depois implica migrar `~/.var/app/...`, MPRIS e o desktop file.
Como é local, o custo de errar agora seria baixo — mas não há motivo para errar.

---

## D-009 — Scrobbling por sinks nativos + MPRIS2

**Contexto.** O plugin de Last.fm do Winamp é uma DLL Win32; os dados que ele envia são
apenas HTTP assinado.

**Decisão.** `ScrobbleController` com dois sinks (`LastFmSink`, `ListenBrainzSink`),
alimentados pelos eventos do engine; MPRIS2 publicado sempre.

**Consequência.** Independência de daemons externos e controle exato de "now playing".
MPRIS correto também permite que um daemon externo faça o trabalho, como compatibilidade.

---

## D-010 — sd-bus para MPRIS2

**Contexto.** Opções: `sdbus-c++`, `libdbus`, `sd-bus`.

**Decisão.** `sd-bus` (`libsystemd`).

**Consequência.** Sem dependência extra no runtime, API enxuta, `sd_event` para o loop.
Custo: API em C, mais verbosa que `sdbus-c++`.

---

## D-011 — Configuração em INI

**Contexto.** JSON ou TOML seriam escolhas modernas.

**Decisão.** INI, em `~/.config/amplia/amplia.ini`.

**Consequência.** Legível e editável à mão, como o `winamp.ini` que o público-alvo conhece;
parser trivial de escrever. Custo: sem tipos aninhados — irrelevante para o volume de
configuração aqui.

---

## D-012 — CMake + Ninja, compilando dentro do SDK

**Contexto.** Meson é mais agradável, mas o SDK do KDE e o `flatpak-builder` tratam CMake
como cidadão de primeira classe.

**Decisão.** CMake ≥ 3.25 com `cmake-ninja` no manifest; presets para debug/release.

**Consequência.** Um comando para build local e o mesmo para o Flatpak. Custo: nenhum
relevante.

---

## D-013 — `flatpak-builder` do host, não o `org.flatpak.Builder`

**Contexto.** O caminho natural seria `flatpak run --command=flatpak-builder
org.flatpak.Builder`. Ele falha no `flatpak info --arch=x86_64 --show-commit org.kde.Sdk
6.10` com `error: org.kde.Sdk/x86_64/6.10 not installed`, embora o mesmo comando funcione
no host e dentro do próprio sandbox do Builder — a falha vem do escape para o host que o
flatpak-builder faz com ambiente próprio, onde a instalação de usuário do Flatpak (a única
que tem o SDK, porque não há root aqui) não é encontrada.

**Decisão.** Usar o binário `flatpak-builder` do host. Sem root, ele vem de
`dnf download flatpak-builder` + `rpm2cpio`, extraído em
`~/.local/share/amplia-tools/flatpak-builder/`; `scripts/build-flatpak.sh` resolve a ordem
de preferência e documenta o caso no README.

**Consequência.** Build funciona sem root e sem depender do app Builder. Custo: um passo
manual de bootstrap documentado (trivial assim que houver root para `dnf install`).

---

## D-014 — Metadados em fila própria, lendo só o cabeçalho

**Contexto.** A playlist precisa mostrar "Artista - Título" como no Winamp, mas abrir
cada arquivo com `avcodec_open2` custa uma thread e um decoder por faixa — inviável para
pastas grandes, e bloquearia a janela se fosse feito na UI.

**Decisão.** Uma `MetadataScanner` no core, com thread própria e fila FIFO, que usa
`probeTrack()`: `avformat_open_input` + `avformat_find_stream_info` + leitura de tags, sem
abrir codec. A UI enfileira ao adicionar (arquivo, drop, `.m3u`) e atualiza as linhas
conforme os resultados chegam por `invokeMethod`. `fillTrackInfo` é compartilhada com o
decoder, então a lista e o player nunca discordam do que é uma faixa.

**Consequência.** Importar milhares de faixas é instantâneo e a reprodução não espera a
leitura. Custo: duração de alguns formatos pode diferir ligeiramente da decodificada
(estimativa do container); quando a faixa toca, o valor do decoder prevalece.

---

## D-015 — Delegate próprio para as colunas da lista

**Contexto.** Número da faixa e posição na fila parecem texto, mas alinhar à direita com
espaços depende da fonte e quebra ao passar de 9/99 itens; além disso o número da fila
precisa de cor própria.

**Decisão.** `PlaylistDelegate` (em `src/ui/playlist_delegate.h`) desenha três colunas:
gutter do número, rótulo elidido no meio e badge da fila. A posição vem do role
`kQueueRole`, recalculada por `MainWindow::refreshQueue()` depois de enfileirar, consumir
a fila ou remontar a lista. `Playlist::queuePosition(index)` devolve 1-based ou 0.

**Consequência.** Colunas estáveis em qualquer fonte e contagem. Custo: `tools/preview.cpp`
(`amplia-ui-preview`) renderiza a lista num PNG para conferir o desenho sem abrir janela —
foi assim que a dupla pintura de texto do estilo padrão foi pega.

## D-016 — Sorteio com janela deslizante (o *morph rate* do Winamp)

O Winamp não sorteava a playlist inteira: tinha um nível que misturava sequencial e
aleatório. Reaproveitamos a ideia como janela deslizante: com nível `L`, o próximo
índice sai de `(atual + 1 + U[0, round(L × N))) % N`. Em `L = 0` a janela é 1 e vira a
próxima faixa; em `L = 1` a janela cobre a lista toda. Valores intermediários mantêm
coerência (o sorteio "pula perto" em vez de teleportar) e o histórico das últimas
faixas evita repetição imediata, com desempate quando a lista é pequena demais.

Alternativa descartada: sortear duas listas e intercalar (padrão de "shuffle on/off"
de outros players). Não tem nível — com ele, ou é sequencial ou é aleatório.

## D-017 — Playlist na mesma janela, crescendo para baixo

Primeiro a lista era um painel embutido que esticava a janela; depois virou janela
própria para a principal não se mexer. Nenhum dos dois ficou bom: no Wayland o cliente
não posiciona janelas, então o "acoplamento" do Winamp (uma janela arrastar a outra) é
impossível, e duas janelas viram duas entradas na barra de tarefas.

Voltamos para **uma janela**: a lista entra embaixo e `PL` acrescenta 300 px de altura,
crescendo para baixo. Como só existe uma janela, "acoplado" é o estado natural e a barra
de tarefas mostra um item só. A geometria vai para a INI (`saveGeometry`): o tamanho
sempre volta; a posição, só onde o compositor deixa (X11).

Trade-off aceito: sem posicionamento não dá para "empurrar" a janela para cima quando
ela está no rodapé da tela, então a lista pode nascer parcialmente fora da área visível
nesse caso.

## D-018 — INI na mão, com `QSettings` e caminho explícito

`QSettings` com organização/app grava em `~/.config/cassiofiorin/Amplia.conf` (hoje `Amplia.conf`); a
arquitetura promete `~/.config/amplia/amplia.ini`. Passando o caminho completo no
construtor (`QSettings(path, QSettings::IniFormat)`) o formato e o lugar ficam iguais
aos documentados, e continuamos sem dependência nova.

## D-019 — Gapless por prefetch com troca de metadados pendente

O engine abre o decoder seguinte 2 s antes do fim e troca o ponteiro no `EOF`, sem limpar
o ring — é o que garante ausência de silêncio. Mas anunciar a faixa nova no `EOF` faria o
título mudar 2 s antes de o som virar.

Por isso a UI recebe `onTrackChanged` só quando o contador de frames da faixa antiga zera
no `pull()`: o anúncio acontece no sample em que a faixa nova começa a soar. Um seek nessa
janela reabre a faixa visível antes de reposicionar, para não cair na próxima.

Alternativa descartada: notificar no `EOF` e aceitar a antecedência; o título adiantado é
visível e passaria por bug para quem conhece o Winamp.

## D-020 — Slider de posição próprio e limpeza com confirmação

O `QSlider` do Qt trata clique na trilha como *page step*: com faixa em milissegundos isso
salta minutos, e o usuário lê como "só funciona arrastando". `src/ui/click_slider.h`
(`ClickSlider`) posiciona o valor no ponto clicado e deixa o arrasto seguir dali,
mantendo os sinais `sliderPressed`/`sliderReleased` de que a janela já depende para não
brigar com o timer. O mesmo widget serve ao volume (0–100), onde o clique parecia não
fazer nada; lá o `valueChanged` já mexe no ganho, então o ajuste é imediato.

Limpar a playlist passou a pedir confirmação: a lista pode representar horas de curadoria
e fica a um clique de um botão do rodapé. As demais ações ficam num menu, não em botões
soltos, para reduzir clique acidental sem esconder o que é frequente.

## D-021 — Arrasto aceita só caminhos locais; rede fica para depois

Diagnóstico do arrasto que "não funcionava": os eventos chegam ao app (confirmado com log),
mas o Dolphin entrega URLs `smb://` quando a música está num compartilhamento aberto por
KIO — e `QUrl::toLocalFile()` devolve vazio para elas. O mount do `kio-fuse`
(`/run/user/1000/kio-fuse-XXXX`) não existe dentro do sandbox Flatpak, então nem dá para
traduzir a URL em caminho.

Decisão desta rodada: aceitar apenas caminhos locais e responder com mensagem na barra de
status quando o arrasto trouxer outra coisa. Tocar da rede é recurso próprio (KIO, ou
streaming por FFmpeg com protocolo remoto), não conserto de arrasto — entra no roadmap
quando o usuário decidir se a biblioteca fica no NAS.

Alternativa que já funciona sem código: montar o compartilhamento como caminho real
(`cifs` no fstab ou `gio mount`), porque aí a URL é `file://` e o drag entra.

## D-022 — MPRIS2 com sd-bus, não com QtDBus

Contexto: a primeira versão do servidor MPRIS usava QtDBus (adaptadores
`QDBusAbstractAdaptor` + `registerObject`). O nome subia no barramento e o caminho
respondia a `Introspect`, mas as interfaces MPRIS **não** apareciam: a introspecção só
listava `org.freedesktop.DBus.Properties/.Introspectable/.Peer` e `GetAll` devolvia
dicionário vazio. Registrar dois objetos no mesmo caminho também não serve — o segundo
`registerObject` devolve false.

Decisão: implementar com **sd-bus** (`libsystemd`, já previsto no D-010), com o
bombeamento integrado ao laço do Qt por `QSocketNotifier`.

Por quê: o sd-bus publica as propriedades direto da vtable (sem a camada de
adaptadores do Qt), dá controle explícito de quando emitir `PropertiesChanged` e não
depende do QtDBus para negociar interface. Custo: ~400 linhas de vtable e um ponto de
atenção — todo método precisa responder com `sd_bus_reply_method_return()`, senão a
conexão cai.

## D-023 — Aviso de arrasto de rede em caixa, não na barra de status

Contexto: arquivos arrastados do Dolphin via KIO chegam como `smb://…`; o texto na barra
de status desaparecia antes de a pessoa ler.

Decisão: `QMessageBox` não modal, com botão único **Entendido**, listando os esquemas
recusados e explicando o caminho alternativo (montar o compartilhamento / copiar para o
disco).

Por quê: o erro é de expectativa (o atalho parece um arquivo), não de digitação; precisa
ficar na tela até ser lido, mas sem travar a reprodução.

## D-024 — Tamanho da janela salvo como largura + altura compacta

Contexto: guardar `saveGeometry()` fazia a janela reabrir com a altura de quando a lista
estava aberta, deixando um vão vazio quando ela voltava fechada.

Decisão: persistir `window/width` e `window/collapsedHeight`; ao carregar, redimensionar
para a altura compacta e, se a lista estava aberta, crescer os 300 px de novo.

Por quê: o estado da lista é guardado separadamente (`playlist/visible`); a geometria
não deve depender dele.

## D-025 — Adicionar à playlist não inicia a reprodução

Contexto: arrastar arquivos para a janela, ou usar `Adicionar…`, começava a tocar assim
que a lista estava vazia. Quem estava organizando a biblioteca ouvia som sem querer.

Decisão: só inicia a reprodução quando o pedido é explícito — `Abrir…` (`Ctrl+O`), linha
de comando, duplo clique/`Enter` na lista, botão `Play` ou `OpenUri` pelo MPRIS. Arrastar
e `Adicionar…` carregam a primeira faixa em pausa (a janela mostra título e posição) e
avisam na barra de status.

Por quê: "adicionar" e "tocar" são intenções diferentes; o Winamp clássico também separa
`Enqueue` de `Play`. Carregar em pausa mantém a janela informativa sem fazer barulho.

## D-026 — Scrobbling com Qt Network e fila em JSON

Contexto: o plano original da F1 previa libcurl + lotes de 50 scrobbles para o Last.fm.

Decisão: usar `QNetworkAccessManager` (Qt6::Network, já presente no runtime KDE) num módulo
próprio `src/scrobble/`, um scrobble por requisição, e uma fila de pendências num JSON
em `QStandardPaths::AppDataLocation`. O envio é assíncrono: nada de bloquear a interface
numa requisição de rede.

Por quê: libcurl exigiria mais uma dependência de runtime e código de HTTP manual (TLS,
timeouts); o Qt Network é assíncrono por natureza e o `QCryptographicHash` já resolve o
`api_sig` do Last.fm. Lote de 50 só compensa para atrasados em massa — quando a fila tiver
volume, agrupar é uma mudança localizada. A fila em disco evita perder scrobble quando o
app fecha ou a rede cai.

## D-027 — Sem "ouvindo agora" (now playing) no Last.fm

Contexto: o `track.updateNowPlaying` não tem contraparte para encerrar o anúncio, e o
Last.fm não aceita removê-lo. Se o player parasse antes do mínimo de scrobble, a faixa
ficava presa como "ouvindo agora" no perfil até outro anúncio substituí-la.

Decisão: o anúncio existe, mas **desligado por padrão** (`ScrobbleConfig::announceNowPlaying`,
caixa em Preferências ▸ Scrobbling, chave `scrobble/nowPlaying` na INI). Ligado, ele só sai
depois de 5 s de reprodução real, para faixa que nem começou a tocar não pintar o perfil.
Com a caixa desligada o app manda só o scrobble, quando a regra é atingida (>30 s de
duração e 50%/4 min tocados).

Por que desligado por padrão: o anúncio é opcional no protocolo e criava um estado que o
app não podia limpar. A opção existe porque o "ouvindo agora" é útil para quem gosta de
mostrar o que está tocando, e a limitação é do Last.fm, não do Amplia.

## D-028 — Título da janela mostra a faixa tocando

Contexto: o Winamp original mostrava a faixa no botão da barra de tarefas; no KDE o painel
de tarefas usa o título da janela, então com o título fixo em `Amplia` (hoje `Amplia`) a informação se perdia.

Decisão: `updateWindowTitle()` (chamado em `refresh()`) põe `Artista - Título — Amplia`
enquanto há faixa carregada e o estado não é `Idle`, e volta ao nome do app ao parar. O sufixo
`— Amplia` entra no próprio título porque o compositor só o anexa quando quer (no Wayland o
cliente não controla isso), e o painel de tarefas pode mostrar apenas o título.

Junto: `compactHeight_` (medida uma vez no layout compacto) passou a ser a referência de
altura da janela. Antes a altura compacta era recalculada de `height() - 300`, o que, num
fechamento com a lista aberta, gravava uma altura inflada e a janela reabria com um vão
vazio.

## D-029 — Sessão: a lista anterior volta, em pausa

Contexto: abrir o app e encontrar a playlist vazia obriga a remontar a escuta de ontem,
principalmente para quem usa fila e sorteio.

Decisão: `saveSettings()` grava `playlist/items` (caminhos) e `playlist/current` (índice);
`loadSettings()` devolve a lista, seleciona a faixa atual e a carrega **em pausa** — tocar
sozinho no start seria surpresa, e a D-025 já diz que carregar não é tocar. Arquivo passado
na linha de comando desliga a restauração (o que veio de fora é a intenção).

Bug encontrado no caminho: o construtor chamava `saveSettings()` (via `setPlaylistVisible`)
**antes** de `loadSettings()`, e aquela gravação apagava `playlist/items` da INI a cada
abertura. Corrigido com a guarda `settingsLoaded_`, ligada no fim de `loadSettings()`.

Alternativa descartada: retomar também a posição em ms; hoje o custo de decidir (retomar
do ponto ou do início?) não paga, e o Play começa do zero.

## D-030 — Pasta entra varrida, em ordem natural

Contexto: adicionar uma pasta colocava ela mesma na lista, e o item não tocava
(`avformat_open_input: É um diretório`) — o Winamp sempre varreu o conteúdo.

Decisão: `expandAudioPaths()` roda antes da playlist e troca cada pasta pelos arquivos de
áudio dentro dela, recursivamente, com lista branca de extensões (mp3, flac, ogg, opus, wav,
m4a, aac, wma, ape, wv, mpc, tta, aiff, dsf, dff, ac3, spx, caf…). A ordem é **natural**
(`QCollator` com `setNumericMode`), então uma discografia em `CD1/`, `CD2/`, `CD10/` sai na
ordem certa e não em `CD1, CD10, CD2`. Arquivos passados direto mantêm a ordem recebida, e
o conjunto todo passa por dedupe.

Arquivos que não são áudio dentro da pasta são contados e informados na barra de status
(`N arquivo(s) de M pasta(s) • K ignorado(s)`), em vez de entrarem mudos na lista.

Na linha de comando, pasta no primeiro argumento vai para `addFiles` (varredura) em vez de
`openFile`: o que se espera de `amplia ~/Música/Artista` é a lista montada, não um erro.

## D-031 — Cache de tags em SQLite (chave path + size + mtime)

Contexto: a cada abertura o app relia o cabeçalho de todas as faixas da playlist para
mostrar artista/título/duração. Com algumas centenas de arquivos isso já era perceptível,
e a ordenação por título (próxima da fila) depende de metadado imediato.

Decisão: `wamp::TagCache` em `src/library/`, SQLite em WAL no diretório de dados.
Chave `path`, validade por `size` + `mtime` (dois inteiros, sem hash de conteúdo: mover o
arquivo ou reescrever as tags muda o `mtime`). Leitura só do que falta; gravação em
transação confirmada a cada 32 faixas e no fechamento.

Alternativas descartadas: JSON (cresce e não indexa por caminho), reescrever a INI (conflita
com configuração), Relacionar com `plays` desde já (a biblioteca completa é F3; aqui o escopo
é só o cache).

## D-032 — File Info com TagLib e gravação segura

Contexto: editar tags de fora do app (EasyTAG, Kid3) quebra o fluxo, e gravar com o FFmpeg
significaria remuxar o áudio — risco desnecessário na biblioteca de alguém.

Decisão: ler e escrever com **TagLib 2.1.1**, que já existe no SDK e no runtime do KDE
(nada a empacotar) e reescreve só a região de tags. Campos genéricos pelo `Tag()`;
os que não são de primeira classe (album artist, compositor, gravadora, BPM, disco,
Replay Gain) pelo `PropertyMap`. Imagem embutida por formato (ID3v2 APIC, FLAC picture
block, MP4 `covr`).

Gravação: **cópia temporária + releitura + rename atômico** por padrão (`<arquivo>.amplia-tmp`).
Gravar não é o difícil; provar que gravou, sim — por isso a releitura antes de promover a
cópia. Ligável/desligável no rodapé da janela.

Alternativa descartada: gravar direto no arquivo (mais rápido, mas um desligamento no meio
deixa a tag pela metade) e FFmpeg para escrita (remuxa o áudio inteiro).

## D-033 — Jump to File no menu, com a vírgula vinda de `Qt::Key_Comma`

A tecla `,` não funcionava porque `QKeySequence(",")` interpreta a vírgula como separador
de acorde (`QKeySequence("Ctrl+A, B")`) e devolve uma sequência vazia — o `QShortcut`
nunca casava. Passa a ser uma `QAction` com `QKeySequence(Qt::Key_Comma)`.

Segundo detalhe: ações dentro de um `QMenu` preso a um `QPushButton` (os menus do rodapé)
não registram o atalho na janela — o menu só existe aberto. Por isso, ao montar o rodapé,
as ações com atalho são registradas também no widget principal (`addAction`), exceto as
compartilhadas com o menu do topo, que já vivem lá (registrar de novo daria atalho ambíguo).

## D-034 — PlayPause com debounce de 400 ms

O BlueZ entrega o toque do fone **duas vezes** (AVRCP + proxy do KDE). O método alternava
duas vezes e voltava ao estado inicial: para o usuário, "o botão do fone não faz nada",
enquanto o Firefox funcionava porque engolia a repetição.

Decisão: `playerPlayPause` ignora chamadas dentro de 400 ms da anterior (relógio monotônico),
respondendo D-Bus normalmente. 400 ms é folgado para o dedo e curto para quem aperta duas
vezes de propósito. Os demais métodos (Next/Previous/Stop) não têm repetição e ficaram sem
filtro.

## D-035 — File Info avisa quando não dá para gravar

Antes, `OK` tentava gravar e falhava com mensagem genérica do TagLib. Agora
`TagEditor::canSave(path, safeSave, &reason)` responde antes:

- arquivo fora do disco;
- pasta em **sistema de arquivos somente leitura** (`statvfs` + `ST_RDONLY`) — é o caso do
  NAS do usuário, montado `ro` por CIFS com modo 0755, onde o `access(W_OK)` sozinho mentiria;
- pasta sem permissão de escrita (gravação segura, que troca o arquivo por rename);
- arquivo sem permissão de escrita (gravação direta).

O diálogo mostra "Somente leitura — <motivo>" em âmbar acima do rodapé e desabilita `OK`, com
guardar também no `saveCurrent()`. Nada é escrito para descobrir isso: sem arquivo de teste,
sem tocar no disco do usuário.

## D-036 — Agente na bandeja (ícone próprio)

Contexto: o ícone que aparecia na bandeja não era nosso — é o applet "Reprodutor de mídia" do
Plasma, que se registra sozinho quando um player publica MPRIS2. Quem fechava a janela perdia o
player; o agente do Winamp resolvia isso ficando na bandeja.

Decisão: `QSystemTrayIcon` com StatusNotifierItem, criado só quando há observador de bandeja
(`isSystemTrayAvailable()`), e menu com o que o agente original oferece: Mostrar/Ocultar,
Reproduzir/Pausar, Anterior, Próxima, Aleatório, Repetir e Sair. Tooltip mostra
`Artista - Título` e o estado. Clique esquerdo alterna a janela; clique do meio alterna
play/pause.

Por que menu, e não botões: SNI não tem botões — o ícone é só um item com menu de contexto.
Os "botões" do agente do Winamp aparecem aqui como itens do menu; um painel flutuante com
botões seria outra janela para manter.

"Fechar para a bandeja" é opção (Preferências ▸ Reprodução), desligada por padrão: esconder
sem avisar quem só queria fechar seria pior que fechar. Na primeira vez o ícone mostra um
balão explicando que a música continua. O `Quit` do MPRIS e o "Sair" da bandeja encerram de
verdade (a flag `quitting_` atravessa o `closeEvent`).

Permissão: `--talk-name=org.kde.StatusNotifierWatcher` no manifest, sem a qual o registro no
observador falha dentro do sandbox.

Armadilha encontrada no teste: com o item SNI no ar, o Qt **deixa de encerrar** ao fechar a
última janela — o processo ficava vivo e sem janela. Por isso o `closeEvent`, depois do
`QMainWindow::closeEvent`, agenda `QCoreApplication::quit()` quando o fechamento é para sair
(`quitting_` ou bandeja desligada). `AMPLIA_NO_TRAY=1` desliga o agente para depurar isso.

## D-037 — Instância única com socket abstrato

Contexto: com "fechar para a bandeja", abrir o player de novo criaria um segundo processo
disputando `org.mpris.MediaPlayer2.amplia` e duas trilhas de áudio independentes.

Decisão: `QLocalServer`/`QLocalSocket` com o nome `io.github.cassiofiorin.Amplia.instance`
(socket abstrato no Linux). A segunda instância manda os caminhos recebidos na linha de
comando (um por linha), espera o envio e sai. A primeira adiciona à playlist e traz a janela
para a frente.

Por que socket abstrato: não cria arquivo, sobrevive ao `/tmp` privado do Flatpak e não exige
`XDG_RUNTIME_DIR` gravável dentro do sandbox. Alternativa descartada: lockfile em
`AppDataLocation` (sobra lixo depois de queda e não carrega os caminhos).

## D-038 — Repetir lista

Contexto: o agente do Winamp tem botão de repetir, e o Amplia não tinha repetição nenhuma —
`Playlist::nextIndex()` sempre dava a volta, mas `updateNextUp()` parava no fim por não
haver `repeat_`.

Decisão: `bool repeat_` (Opções ▸ Repetir lista, tecla `R`; acionável pela bandeja e pelo
MPRIS `LoopStatus`). `nextTrackIndex()` devolve `kNone` no fim quando não há sorteio nem
repetição; com repetição, dá a volta. O MPRIS publica `LoopStatus: Playlist` quando ligado e
emite `PropertiesChanged` na troca; "Track" (repetir uma) é ignorado de propósito até o
motor saber repetir um arquivo só, em vez de mentir para o applet.

## D-039 — Capa no MPRIS (`mpris:artUrl`)

Contexto: o applet do KDE mostrava a faixa e os controles, mas nenhuma capa — o Metadata não
tinha `mpris:artUrl`.

Decisão: a capa embutida (ID3v2 APIC, FLAC picture, MP4 covr) é extraída para
`QStandardPaths::CacheLocation/art/<sha1(caminho|mtime)>.<ext>` e o MPRIS publica
`file://...`. A chave inclui a data de modificação, então editar a capa no File Info muda o
nome do arquivo e o applet não mostra a antiga. Faixa sem capa simplesmente não publica a
chave.

Por que arquivo em cache e não `data:` URI: o KDE carrega por URL de arquivo; um data URI de
vários MB iria inteiro em cada `Metadata` e em cada `PropertiesChanged`.

## D-040 — Formatos de playlist num só lugar

Contexto: o `.m3u` já existia dentro de `Playlist`; o Winamp também lê `.pls` (rádio),
`.b4s` (o formato dele próprio) e `.wpl` (Windows Media Player). Espalhar um leitor por
formato em cada canto que abre lista (diálogo, linha de comando, arrasto) criaria quatro
caminhos com regras diferentes de caminho relativo.

Decisão: `playlist_file.{h,cpp}` concentra leitura e gravação dos quatro formatos, sem Qt
(só `std`), e `Playlist::loadPlaylist`/`savePlaylist` são invólucros finos. Quem abre lista
passa sempre por lá: diálogo "Abrir playlist", linha de comando e arquivo solto no arrasto.

Regras que valem para os quatro: caminho relativo é resolvido contra a pasta do arquivo
(é o que o Winamp faz e o que faz uma pasta de álbum portátil funcionar); `%HH` é decodificado
(`file:///x/Com%20Espaco.mp3`); `&amp;` e companhia são desfeitos nos XML; BOM é descartado;
URL de rede (`http://`, `mms://`, `rtsp://`…) é preservada como está — o FFmpeg abre stream,
então não faria sentido recusar.

Gravação escolhe o formato pela extensão; sem extensão conhecida, `.m3u`. O `.b4s` e o `.wpl`
gravam `file://` percent-encoded, que é o que os players do Windows esperam.

## D-041 — Aparência por esquema de cores, não por skin

Contexto: o pedido é dar a camada nostálgica das skins modernas do Winamp sem renderizar
arquivo externo. Um leitor de `.wsz` (F5) é um projeto à parte: extrai bitmaps, posiciona
dezenas de sprites, desenha janelas irregulares.

Decisão: a F2D troca **paleta**, não forma. O menu se chama **Aparência ▸ Esquema de cores**
e os presets têm nomes descritivos — Verde LCD, Âmbar, Grafite, Azul aço, Papel —, não nomes
de skin da Nullsoft: a cor é nossa, o nome de marca não.

O trabalho de verdade é centralizar os tokens que hoje estão espalhados (constante de
stylesheet em `main_window.cpp`, cores fixas no `PlaylistDelegate`, âmbar do aviso de
somente leitura). Depois disso um esquema é um vetor de ~12 cores.

Fica depois da F2C (visualização) e antes da F3 (biblioteca) porque o visualizador e a curva
do EQ são os consumidores de cor pesados, e porque as janelas novas da biblioteca devem
nascer lendo os tokens em vez de serem repintadas depois.

## D-042 — Capa de pasta e colunas da lista

Capa: o `mpris:artUrl` tenta primeiro a imagem embutida (ID3v2 APIC, FLAC picture, MP4
covr). Só quando a tag não traz nenhuma é que a pasta é olhada, em ordem de preferência —
`cover`, `folder`, `front`, `album`, `albumart`, `artwork`, nas extensões `.jpg`, `.jpeg`,
`.png`, `.webp` — e a comparação ignora caixa, porque discografia vinda do Windows tem
`Cover.JPG`. A busca mora em `wamp::TagEditor::folderCover` (testável), não na janela.

Cache: cada origem tem seu próprio nome (`sha1(caminho|mtime|origem)`), então trocar a
`cover.jpg` da pasta muda o arquivo no cache e ninguém vê capa velha.

Colunas: a duração saiu do meio do rótulo e virou coluna própria (`kDurationRole`,
alinhada à direita, com a largura reservada para `00:00:00`), porque antes ela desalinhava
a cada faixa com e sem tag. O rodapé da lista ganhou **Mostrar caminho completo**, guardado
em `playlist/showPath`: quando ligado, a coluna do título mostra o caminho (o caso de duas
pastas com `01 - Intro.mp3`). O elide continua no meio — é o que preserva o começo e o fim.

## D-043 — Arquivo que não toca: avisa uma vez, filtra em silêncio no lote

Contexto: abrir um `.mkv` (ou uma imagem, um `.txt`) fazia o player tentar decodificar e
falhar com "falha ao abrir" — mensagem de erro técnica para algo que é apenas fora do
escopo. E o Winamp original tocava alguns vídeos, o que levanta a pergunta de novo.

Decisão: **não** entra pipeline de vídeo. O app é de áudio e continua leve; a F6 de vídeo
foi avaliada e descartada (o custo não é o decode — é a saída de imagem com sincronia).

Em troca, o usuário recebe uma explicação quando **ele pediu aquele arquivo**: abertura
explícita (linha de comando, "Abrir…", um arquivo solto arrastado) mostra uma caixa com o
nome, o motivo (vídeo / extensão não áudio) e a lista de formatos que o Amplia toca, mais um
botão "Abrir no player do sistema". Importação em massa não pode virar 200 avisos: pasta
ou vários arquivos entram filtrando o que é áudio e só contam os ignorados na barra.

Antes de recusar por extensão, um arquivo solto é perguntado ao FFmpeg
(`wamp::probeAudioOnly`): `.mka`, `.m4b` e contêineres exóticos com **áudio e nenhum vídeo
de verdade** tocam normalmente. Capa embutida não conta como vídeo — vem como stream de
imagem com `AV_DISPOSITION_ATTACHED_PIC`, e é justamente o caso de todo MP3 com arte.

`src/ui/format_support.h` guarda as listas de extensões (áudio, playlist, vídeo) para
que o aviso, a varredura de pastas e a linha de comando não divirjam.

## D-044 — Equalizador de 10 bandas com biquads, na thread de controle

Contexto: o EQ precisa mexer em todo sample e não pode fazer a thread de áudio esperar
por um slider. Também precisa ser desligável sem custo quando está flat.

Decisão: `Equalizer` (core) é uma cascata de dez filtros **peaking** (receita do RBJ) com
Q 1.0 — a largura de oitava aproximada que o Winamp usa —, centros 60, 170, 310, 600,
1k, 3k, 6k, 12k, 14k e 16k Hz, ganhos de −12 a +12 dB, mais pré-amplificação de −12 a +12.
Coeficientes recalculados no `setGains`/`setPreamp` e trocados por `try_lock`: a thread de
áudio usa a tabela anterior se a UI estiver no meio de um ajuste — nunca bloqueia, e o pior
caso é um bloco de 1024 frames com a curva velha.

O processamento acontece na **thread de controle**, logo depois do decode e antes do
`ring.write`, junto do gapless. A thread RT continua só copiando amostras. Bandas com
ganho abaixo de 0,05 dB ficam inativas e são puladas, então um EQ flat custa quase nada.

Alternativas descartadas: FFT por bloco (mais caro, latência de janela e pré-eco) e
equalizador shelving por oitava (menos parecido com o Winamp).

Estado: `eq/enabled`, `eq/preamp`, `eq/band0..eq/band9` na INI; gravação com atraso de
500 ms para não escrever o arquivo a cada pixel de arrasto. As curvas predefinidas vivem no
diálogo (18 curvas clássicas); importar/exportar `.eqf` fica para a F2.2.

## D-045 — Limitador do EQ10 e a escala do pré-amp

Pergunta do usuário (m03607): no Winamp original a pré-amplificação não distorce; no nosso
sim. A resposta está no código do original, que está no repositório de referência
(`Src/Winamp/eq10dsp.cpp`, EQ10 da 4Front/George Yohng).

**A escala é logarítmica nos dois lugares.** `eq10_db2gain(dB) = 10^(dB/20) − 1` — o `−1`
existe porque o filtro de banda devolve uma *diferença* que é somada à entrada
(`out = y0 + in`), então o ganho aplicado é a diferença em relação a 1.0. A pré-amplificação
também é dB convertido com `10^(dB/20)`. Não é uma escala linear "mais fraca".

**O que o original tem e nós não tínhamos: um limitador dinâmico.** `EQ10_TRIM_CODE 0.930`
(teto em −0,6 dB) e `EQ10_TRIM_RELEASE 0.700` s. Um detector de pico com ataque instantâneo
e queda lenta; quando o pico passa de 0,93, a saída inteira é multiplicada por `0.93/pico`,
e o detector volta devagar. Por isso empurrar o pré-amp no Winamp comprime em vez de estourar.

Decisão: adotamos o mesmo limitador, nos mesmos números, por amostra
(`limiterDetect_ *= pow(0.001, 1/(rate*0.7))`). Ele roda depois das bandas, dentro do
`process()`, e é sempre ligado — no original o `config_eq_limiter` é o padrão.

Aproveitamos para alinhar a tabela de frequências ao original: 70, 180, 320, 600, 1k, 3k,
6k, 12k, 14k, 16k Hz (antes usávamos 60/170/310, a tabela "de livro").

Fica registrado como refinamento opcional da F2.2: o EQ10 usa **duas** tabelas de
coeficientes por banda (larguras diferentes para reforço e corte, Q globais 2.82 e 0.705),
e o filtro dele é de primeira ordem somado à entrada. Hoje usamos peaking biquad com Q 1.0
para os dois sentidos; com o limitador, a diferença audível é pequena, mas quem quiser o
timbre idêntico ao original sabe onde mexer.

Também nesta rodada: o preset **Flat** saiu do combo (o botão **Zerar** faz isso), e o
**Zerar** agora pede confirmação — apaga a curva inteira de uma vez.

## D-046 — Linhagem: reimplementação independente, não fork

Classificação honesta do que o `amplia/` é:

- **Não é fork.** Fork implica continuar a mesma árvore de código (histórico, arquivos, build).
  O `amplia/` nunca compilou uma linha do Winamp, nunca incluiu um header deles e não tem
  ancestral comum no git. A árvore original segue intocada no mesmo repositório.
- **É reimplementação independente com consulta ao fonte.** Escrevemos tudo do zero, mas eu li
  `Src/Winamp/eq10dsp.cpp` para entender por que o EQ original não distorce. Isso tira o
  projeto do conceito estrito de *clean room* (onde quem escreve o código nunca vê o original):
  a consulta existiu, e três fatos foram aproveitados — a tabela de frequências, o teto e o
  tempo de retorno do limitador.
- **O que nunca entrou**: arquivos, headers, objetos, imagens de skin, `.eqf`, textos ou ícones
  do Winamp. A UI, os parsers, o ring buffer, o gapless, o MPRIS via sd-bus e o módulo de
  scrobble são código novo.

Decisão (m03653): mantivemos os valores do limitador (0,930 e 0,7 s). Balística de limitador
com teto em −0,6 dB e retorno subsegundo é escolha genérica de engenharia de áudio, presente
em vários limitadores — não é a parte expressiva do EQ10. Se algum dia isso incomodar, o custo
de trocar por valores próprios é de duas linhas.

Consequência prática: o código do `amplia/` não é obra derivada do Winamp e pode ser licenciado
como o autor quiser. O que continua fora de alcance é o **nome e o logo** do Winamp (marca) e
a distribuição de qualquer artefato deles (`wsz`, `eqf`, binários). Se o app for publicado,
as obrigações são outras: Qt, FFmpeg (LGPL), TagLib (LGPL/MPL) e libsystemd — todas resolvidas
por linkagem dinâmica, sem modificar as bibliotecas.

## D-047 — Presets: ler o `.eqf` do Winamp, compartilhar em CSV, timbre do EQ10

**O `.eqf` tem dois formatos.** O texto (`[Equalizer Preset]`, `PresetName=`, `Band0=…`) é o
que circula em sites de preset e o que players clonados importam. Mas o próprio Winamp grava
um **binário**: assinatura `Winamp EQ library file v1.1\x1a!--`, seguida de registros fixos de
261 bytes (nome) + 10 bytes (bandas) + 4 bytes (pré-amp), com os valores no lugar do dB —
slider 0..63, meio em 31. Lemos os dois e detectamos pelo primeiro byte. Isso é ler o
**formato**, não o gerador: a conversão slider→dB é uma tabela do arquivo, não uma decisão
de design que copiamos.

**O tamanho do registro não é fixo.** A primeira versão assumia 261 bytes de nome + 10
de bandas + 4 de pré-amp (275 por curva) e recusava como "truncado" um `.eqf` real do
Winamp 5, que grava 257 + 10 + 1 = 268 (um preset de teste com 299 bytes = 31 de
assinatura + 268). Agora o registro é descoberto dividindo o que sobra da assinatura por
candidatos de 251..262 bytes de nome, com pré-amp de 1 ou 4 bytes, e só vale o candidato
cujas dez bandas caem no domínio do slider (0..63). O `.eqf` de texto e o binário seguem
detectados pela assinatura.

**Compartilhar em CSV.** Formato nosso, documentado no cabeçalho:

```
nome,preamp_db,70,180,320,600,1000,3000,6000,12000,14000,16000
Rock,0,8,5,-2,-3,-1,3,6,7,8,8
```

Abre em qualquer planilha, não precisa de código para ler, e um amigo pode te mandar uma curva
por mensagem. O `.eqf` continua sendo o caminho de entrada para os presets que você já tem.

**Timbre: agora é o EQ10.** Antes tínhamos um peaking biquad de livro. Agora a banda é a do
original — `H(z) = 1 + g·A(z)`, com `g = 10^(dB/20) − 1` (o desvio em relação a 1.0, porque
`A(z)` devolve só a diferença da banda), Q 1.41 com **reforço de Q dobrado** e **corte com Q
pela metade**. São as duas tabelas de coeficientes do EQ10 que dão o timbre.

Sobre "não é cópia": matemática de filtro não é protegida, e a mesma transferência pode ser
escrita de várias formas. O que eu **não** fiz foi transladar a função deles linha a linha—
em vez disso, escrevi a mesma transferência como **um único biquad**
(`b0 = 1 + g·a0`, `b1 = −r1`, `b2 = −r2 − g·a0`, `a1 = −r1`, `a2 = −r2`), que roda na nossa
estrutura Direct Form II já existente e produz exatamente a mesma resposta. Se a tradução
tivesse sido literal (mesmas variáveis, mesma ordem, mesmo laço), aí sim seria derivação de
fato, "outra sintaxe" não salvaria.

## D-048 — Curvas salvas: uma pasta de CSV, não um formato novo

O `.eqf` não guarda a pré-amplificação (o Winamp escreve 31 fixo) e é binário. Guardar as
curvas do usuário nele seria perder justamente o dado que o nosso CSV preserva.

Decisão: **cada curva salva é um `.csv` nosso**, em `AppDataLocation/presets/<slug>.csv`, e
a lista do diálogo é o conteúdo dessa pasta, em ordem alfabética, depois das 17 embutidas.

- "Salvar curva…" pede o nome, grava (sobrescreve o mesmo slug) e já seleciona a curva.
- "Excluir" só aparece ativo quando a selecionada é do usuário; apaga o arquivo, não mexe no
  ajuste atual.
- O nome vai para a INI em `eq/name`, então reabrir o app mostra a curva com o nome que você
  deu, e o próximo "Salvar curva…" já sugere esse nome.
- Como é o mesmo CSV do compartilhamento, copiar o arquivo para outra máquina é literalmente
  copiar o arquivo.

Alternativa descartada: uma única INI com todas as curvas — funciona, mas some do formato
aberto e complica exportar só uma.

## D-049 — ReplayGain: três modos, teto pelo pico e um bug de locale no caminho

**Onde aplicar.** No estágio de ganho do motor, multiplicado pelo volume — o mesmo ponto que
o EQ usa depois. Assim funciona com gapless (cada faixa entra com o fator dela), com seek
(nada a recalcular) e com o volume da interface sem interação.

**Modos** (`Opções ▸ ReplayGain`, em `replaygain/mode`): desligado, por faixa, por álbum.
No modo álbum, se a faixa não tiver `ALBUM_GAIN`, cai no `TRACK_GAIN` em vez de não fazer nada.

**Teto anticlipping.** ReplayGain é ganho *relativo*: somar +6 dB num arquivo que já bate no
teto estoura. O padrão é limitar o fator por `1/pico` quando o arquivo declara
`REPLAYGAIN_*_PEAK`. É o que os players sérios fazem, e é por isso que o fator final não é
só `10^(dB/20)`.

**Os picos não vêm de graça.** O `PropertyMap` do TagLib expõe `REPLAYGAIN_TRACK_GAIN` mas
**não** os `REPLAYGAIN_*_PEAK` do ID3v2 — os picos só aparecem lendo os quadros `TXXX` na
mão (MP3). Em FLAC/Ogg o `PropertyMap` traz tudo. Sem esse caminho, o teto simplesmente não
existia para MP3, que é a maioria da biblioteca.

**O bug do locale (achado testando com arquivo real).** `std::strtod("0.900000")` devolve 0
quando o locale do processo usa vírgula decimal — o app roda em `pt_BR`, então "0.9" virava
"0" e o pico era descartado silenciosamente. Trocamos o `strtod` por um leitor manual
(sinal, dígitos, ponto, dígitos), independente de locale. O teste `amplia-smoke` cobre
"0,900000" e "−4,5 dB" para não voltar.

## D-050 — Curva do EQ desenhada a partir dos coeficientes, não dos sliders

A curva é a resposta **calculada** da cascata das dez bandas, com os mesmos coeficientes que
o áudio usa (`Equalizer::bandBiquad` + `Biquad::magnitudeDb`), amostrada em 220 pontos numa
escala logarítmica de 20 Hz a 20 kHz. Interpolar os pontos dos sliders teria sido mais
simples e mentiroso: em 70 Hz a banda tem Q baixo e "vaza" para 100 Hz, e o desenho precisa
mostrar isso — é o que explica por que a curva não fica em picos separados.

**O pré-amp fica fora do desenho.** Ele muda o nível, não a forma; incluir o offset fazia o
ponto de arrasto de cada banda flutuar em relação à curva. O aviso sobre a pré-amplificação
continua no texto embaixo.

**Arrasto.** Pressionar perto de um ponto (raio de 14 px) arrasta a banda na vertical, com
passo de 1 dB e limite ±12 dB — o mesmo valor dos sliders, que ficam sincronizados. O ponto
só muda de banda quando a distância horizontal coincide, então bandas próximas (12k, 14k,
16k) continuam pegáveis.

**Teste sem capturar tela.** `amplia-ui-smoke` confere que o ponto de +8 dB fica acima do de
0 dB, que as bandas estão em ordem crescente no eixo x e que arrastar o ponto da banda 3 para
cima move o slider dela. `amplia-ui-preview --equalizer` renderiza a janela inteira com
`widget.grab()`, sem tocar na tela do usuário.

## D-051 — Texto da interface não reivindica origem

A janela do equalizador dizia "As curvas são as do Winamp". Saiu. Não porque os números
tenham mudado (as curvas continuam sendo as formas que todo player usa para Rock, Pop e
companhia), mas porque uma frase dessas, dentro do produto, é uma afirmação de origem — e
afirmação de origem é justamente o que não queremos fazer sem necessidade.

Ficou: "O limitador de pico segura a saída em −0,6 dB, então a pré-amplificação comprime em
vez de estourar." Descreve o comportamento, não de onde ele veio.

Mesma limpeza no resto da interface: o tooltip do import passou a "Abre um arquivo .eqf ou um
CSV do Amplia", o filtro de arquivo virou "Equalizador (.eqf)", e o texto das preferências
sobre sorteio não cita mais o programa de referência.

**O que continua nos documentos.** O README e as decisões técnicas seguem citando
compatibilidade — "abre `.pls`, `.b4s` (Winamp 5), `.wpl`", "atalhos no estilo Winamp",
"lê o `.eqf` binário". Isso é uso nominativo: descrever com o que o arquivo é compatível, do
mesmo jeito que qualquer manual de player faz. Nenhuma frase afirma que o código é da
Nullsoft.

**Pendência consciente.** Alguns nomes de curva são bem específicos ("Full Bass & Treble",
"Laptop"). São descrições curtas e genéricas o bastante para não valerem mudança agora; se o
projeto for publicado, renomear os mais particulares é uma troca de dez strings.

## D-052 — Painel do player: sete segmentos, tempo e controle de posição

O painel (classe `wamp::ui::DisplayPanel`) ocupa o lugar do título e da barra de posição
na janela compacta. Ele é desenhado à mão, com polígonos, e não com uma fonte de display:
assim a aresta fica nítida em qualquer DPI e a espessura acompanha o tamanho do widget.

Decisões que custaram iteração:

- **Segmentos separados, com chanfro de 45°.** A primeira versão encostava as barras nos
  cantos e o topo do dígito virava um bloco só; a segunda inclinava todos os chanfros para
  o mesmo lado, e os dígitos da direita pareciam espelhados. A forma correta é um hexágono
  chanfrado por segmento, com um fio de vão até os vizinhos.
- **Casa dos minutos reservada desde o início.** O relógio mostra `0:07` com o dígito das
  dezenas apagado, mas a casa já existe: ao passar de `9:59` nada se desloca.
- **Duração no nome da faixa**, como no original: `Artista - Título (4:54)`. O relógio
  mostra o decorrido; clicar nele alterna para o restante (persistido em `play/remaining`).
- **A barra de posição é o controle**: clique e arrasto pedem posição proporcional. O
  slider separado saiu junto com a linha em que vivia.
- **Segmento apagado quase invisível** (`#111510`): com contraste maior, `0` lia como `8`.

A cor vem do âmbar do tema. Quando a F2D criar os tokens de paleta, o painel passa a ler
o esquema (é o caminho para o "Verde LCD").

## D-053 — Repetir em três estados, ícones próprios e pílulas clicáveis

O `⇄` e o `PL` ganharam companhia: um botão de repetição ao lado, com ícone desenhado à
mão. O motivo é que "repetir" não é booleano — o uso real tem três estados:

| Estado | Ícone | MPRIS `LoopStatus` |
|---|---|---|
| Desligado | laço, apagado | `None` |
| Repetir a lista | laço, aceso | `Playlist` |
| Repetir a faixa | laço com `1` | `Track` |

A tecla `R` e o menu **Opções ▸ Repetir** percorrem os três; o agente da bandeja continua
com o liga/desliga (lista), que é o caso comum. `play/repeatMode` guarda o estado; a chave
antiga `play/repeat` (booleano) é migrada na primeira leitura.

Repetir a faixa também mexeu no gapless: com esse modo ligado o motor **não** recebe
próxima faixa (`setNextTrack("")`), porque emendar a seguinte seria o oposto do pedido. No
fim, a mesma faixa é reaberta.

Ícones: `src/ui/icons.h/.cpp` desenha play, pause, stop, anterior, próxima, sorteio
(1‑2‑3 com a seta atravessando), repetir (laço com seta) e repetir-uma (laço com `1`) em
pixmap 2×, sem depender do tema do sistema — o mesmo desenho em qualquer desktop e nítido
em HiDPI. Os dígitos do sorteio usam matriz de pixels 3×5, não texto: a 20 px um texto de
5 pt vira borrão.

As pílulas `EQ`, `REP` e `RAND` do painel passaram a ser **botões**: clicar em `EQ` liga
ou desliga o equalizador, `REP` percorre os três estados e `RAND` liga o sorteio. Eram só
indicadores; viraram o caminho mais curto para o que mostram.

Ajuste de desenho: as barras horizontais dos dígitos passaram a ficar dentro da coluna dos
segmentos verticais (antes invadiam a largura do dígito e o topo parecia largo demais).

## D-054 — Transporte circular, mute e ações empilhadas ao lado do display

Pedido do usuário: botões redondos (ocupando menos largura e sobrando mais para o volume),
avançar e voltar do mesmo tamanho, botão de mute ao lado do volume, e sorteio/playlist/
repetir empilhados à direita do display, como no original.

- `src/ui/round_button.h/.cpp`: `class RoundButton final : public QAbstractButton`
  desenha o círculo com `QPainter`, em vez de `border-radius` no QSS. Motivo prático: o
  seletor por `objectName` não fechava círculo de forma confiável entre 26 e 30 px, e o
  desenho à mão garante o mesmo formato, com estados de hover, pressionado e marcado.
- Transporte: ⏮ ▶ ⏸ ■ ⏭ e **mute**, todos de 30 px; a barra de volume ficou com o resto da
  linha (`addWidget(volumeSlider_, 1)`), o que na prática dobrou a largura útil.
- Ações de estado: sorteio (1‑2‑3), repetir (laço) e `PL` empilhados à direita do display,
  em coluna de 26 px — a disposição do original, que empilha os botões de playlist.
- Os **LEDs dentro do display** mostram os mesmos glifos (`paintRepeat`/`paintShuffle` em
  `src/ui/icons.h`), acesos em âmbar e apagados em verde-escuro. Clicar neles continua
  ligando a função — são botões com desenho de LED.
- Mute: guarda o último volume em `lastVolume_`, zera e restaura; o ícone acompanha
  (alto-falante com ondas ou cortado). O `valueChanged` do volume mantém o ícone em dia,
  então arrastar até zero também aparece como mudo.

### Play com a faixa tocando volta ao início

Item novo de comportamento, pedido do usuário. `restartOnPlay_` (INI `play/restartOnPlay`,
padrão ligado) faz o botão de reproduzir chamar `engine_->seek(0)` quando o estado já é
`Playing`; do contrário chama `play()` como antes. Fica em **Preferências ▸ Reprodução**
como "Reproduzir com a faixa tocando volta ao início".

Alternativa descartada: transformar o botão em "restart" sempre — quem quer pausar/retomar
tem o botão de pausa ao lado, e o play virando "do início" é o atalho que o original oferece.

## D-055 — O display tem altura fixa e a barra de posição tem faixa própria

Dois problemas vieram do mesmo lugar: o painel de sete segmentos era um widget flexível.

- **Altura comprimida**: com a playlist aberta, o `QListWidget` reivindicava o espaço e o
  painel caía para 86 px (o `sizeHint` era 120) — a barra de posição encostava no nome da
  faixa e nos LEDs. Correção: `display_->setFixedHeight(display_->sizeHint().height())`.
  Widget desenhado à mão não negocia altura.
- **Piso da janela**: `compactHeight_` passou a ter `kCompactFloor = 240` e a ser calculado
  depois de `layout()->activate()` — `sizeHint()` de QMainWindow só é confiável com o
  layout ativado. A INI antiga (178) é promovida para o piso ao carregar.
- **Distribuição interna do painel** (120 px): linha 1 com glifo de estado, relógio e
  KBPS/KHZ/canais; linha 2 com o título e, à direita, os LEDs `EQ`, repetir e sorteio;
  linha 3, separada, só a barra de posição — que continua sendo o controle de seek.
- **Ícone de sorteio**: os dígitos 1‑2‑3 subiram para uma matriz 3×5 maior e a seta virou
  uma reta embaixo (`paintShuffle`). A curva simétrica anterior lia como um "sorriso" e os
  dígitos ficavam ilegíveis a 18 px; os botões da coluna passaram a 28 px para o glifo
  respirar.
- **Centralização dos glifos**: `RoundButton` deixou de usar `QIcon` e passou a receber a
  própria função de pintura (`setGlyph`), desenhando num quadrado centrado no círculo. Dois
  motivos: `QIcon::paint` com retângulo inteiro deslocava o desenho meio pixel, e o glifo
  precisa pintar na cor do estado (aceso/desligado) sem gerar ícone novo a cada mudança.

## D-056 — Display em três faixas, LEDs sob o relógio e letreiro no título

Pedido do usuário: tirar os LEDs da direita (onde competiam com o espaço do futuro
visualizador), alinhar `KBPS`/`KHZ`/`canal` ao topo dos dígitos, descer o título para a linha
acima da barra e fazê-lo **rolar** quando não couber, como no original.

Composição da faixa de 120 px:

| Faixa | y | Conteúdo |
|---|---|---|
| 1 | 10–54 | glifo de estado + relógio; `KBPS`/`KHZ`/canais encostados à direita |
| 2 | 56–76 | LEDs `EQ`/laço/1‑2‑3, alinhados à borda esquerda dos dígitos |
| — | 30–76 | área livre à direita, reservada para medidor e espectro (F2C) |
| 3 | 78–98 | título em largura cheia |
| 4 | 105–109 | barra de posição |

- Os LEDs passaram a ficar **sob** o relógio, formando uma coluna com os dígitos; a área da
  direita ficou contígua e sem texto no meio.
- `updateMarquee()` mede o texto com a mesma fonte do desenho e liga o `QTimer` de 33 ms
  quando ele não cabe; o desenho corre a **45 px/s** (1,5 px por quadro) com vão de 48 px antes
  de repetir. Ao trocar de faixa o deslocamento volta a zero.
- Bug de percurso: `setTrackText` devolvia cedo quando o texto era igual ao atual e o
  `updateMarquee()` só rodava no `resizeEvent` — o letreiro nunca ligava. Agora `setTrackText`
  zera o deslocamento e reavalia.

## D-057 — Artista e título em duas linhas, duração pinada

Pedido do usuário: separar artista e faixa em duas linhas que rolam de forma **independente**
(cada uma só quando não cabe), deixar a duração **pinada à direita da barra** e liberar a
altura restante para o visualizador.

| Faixa | y | Conteúdo |
|---|---|---|
| 1 | 10–54 | ▶ + relógio; `KBPS`/`KHZ`/canal à direita |
| 2 | 56–74 | LEDs `EQ`/laço/1‑2‑3 |
| 3 | 74–92 | artista (rola se não couber) |
| 4 | 92–110 | título (rola se não couber) |
| 5 | 117–121 | barra + `4:11` fixo à direita |

- `lines_[2]` (texto, largura, deslocamento, rolando) substituiu o estado único do letreiro;
  o `QTimer` de 33 ms avança só as linhas que estão rolando, a **1,5 px por quadro** (45 px/s)
  com vão de 40 px.
- A coluna de texto tem 168 px (a largura do relógio), então o bloco da direita nasce com
  ~240 × 100 px livres para o espectro da F2C.
- A duração sai do texto do título e vai para `durationRect()`: `formatClock(total)` à direita
  da barra, sempre visível. `barRect()` encolhe para terminar 8 px antes dela.
- Painel de 120 → **132 px**; piso da janela compacta 240 → **252**.
- Fallback sem tags: linha 1 vazia, linha 2 com o título (ou o caminho); nada é repetido nas
  duas linhas — o nome do arquivo já aparece na playlist e o editor de tags resolve o resto.

## D-058 — Visualizador: amostras do áudio que sai, análise na UI

Primeira metade da F2C: medidores L/R, espectro de 20 bandas e pulso de batida dentro do
display, mais o espaçamento do painel.

### De onde vêm as amostras

`src/core/src/player_engine.cpp` empurra cada bloco em `AudioAnalyzer::push()` **depois
do EQ e antes do ring** — é exatamente o sinal que o ouvinte escuta, e a thread de controle
já está com o buffer na mão (nenhuma cópia extra no caminho de áudio).

`AudioAnalyzer` guarda 4096 amostras em um anel, com um `std::mutex` curto: o `push` faz
soma mono + `memcpy` de 1024 frames; `analyze()` copia a janela mais recente e roda a FFT
**na thread da UI**, no ritmo da pintura. A thread de áudio nunca espera por desenho.

### Análise

- FFT radix-2 de 1024 pontos com janela de Hann, escrita à mão (sem dependência nova).
- 20 bandas logarítmicas de 25 Hz a 16 kHz, ±1/4 de oitava em torno de cada centro.
- Magnitude → dBFS normalizado em −70..0 dB; ataque instantâneo e queda com constante de
  0,12 s **em função do `dt`**, para 15 e 60 fps caírem na mesma velocidade.
- *Peak hold* caindo a 0,6 unidades/s.
- Medidores L/R por RMS da janela, em −60..0 dB.
- Batida: energia das três bandas graves contra a média lenta delas, com histerese de 1,35×,
  piso de 0,25 e espera de 220 ms.

### Pintura e cadência

`DisplayPanel::setVisual(frame)` desenha no bloco da direita: dois medidores de 4 px, barras
de 20 bandas com topo em âmbar claro e um ponto que acende na batida. O `MainWindow` tem um
`QTimer` de 66 ms (~15 fps, o padrão que o usuário escolheu), **parado quando a janela está
escondida ou minimizada** — o relógio do `dt` é recalculado na volta.

Menu **Opções ▸ Visualizador** liga/desliga (INI `visual/enabled`). A calibração de fps sob
demanda (10 s, p95 do custo, 40% de folga) e o slider manual ficam para a segunda metade.

### Espaçamento

O painel foi de 132 para **154 px** e as faixas ganharam ritmo constante: relógio 12–56,
LEDs 66–84, artista 94–112, título 112–130, barra 139. O piso da janela compacta subiu de
240 para **274**, o que impede o painel de ser esmagado quando a playlist abre.

### Medidores e alinhamento dos LEDs (ajuste de 2026-11-20)

- Medidores de nível passaram de 4 para **7 px**, com trilho visível, **topo segurado**
  (peak hold caindo a 0,5 unidade/s) e queda tipo limitador: sobe no ataque e desce a
  **0,9 unidade/s** (ajustado a pedido — 1,8/s piscava junto com o espectro).
- Medidores ocupam a **altura cheia do bloco** (decisão revista com o mock do usuário: em
  60% eles liam como barras curtas fora de padrão), com 14 px de respiro até a primeira
  barra e largura de **12 px** cada.
- A cor do medidor ganha **opacidade conforme o nível** (alfa 110..255): apagado no piano,
  vivo no forte. O traço de peak hold fica em alfa cheio.
- As barras do espectro têm **largura igual** (barW inteiro) e o conjunto é recuado para que
  a **última encoste na borda direita**, no mesmo eixo do fim do número da duração. A
  primeira tentativa deixava a última barra com a sobra toda (ficava mais larga que as
  outras); agora o recuo é no início, não na última.
- Os LEDs `EQ`/repetir/sorteio ficam **agrupados e centrados no relógio**: vão fixo de 12 px e
  o grupo inteiro centrado sobre a **tinta acesa** dos dígitos (a casa das dezenas existe mas
  fica apagada abaixo de 10 minutos, então contar a caixa toda puxava o grupo para a esquerda).
  Distribuí-los pela largura foi rejeitado: ficaram longe demais.
  O texto `EQ` é centralizado pela altura das maiúsculas (`capHeight`) e cada ícone tem um
  **ajuste óptico próprio** (-2 px no laço, -1,5 px no 1‑2‑3): a caixa é igual, mas a tinta
  de cada glifo não está no centro dela.

## D-059 — O visualizador olha o passado do ring, não o último bloco decodificado

Relato do usuário: cerca de 1 s de dessincronia entre o som e o espectro/medidores.

Causa: o analisador era alimentado **no decode**, e o decode corre à frente da reprodução —
o ring tem 2 s e o backpressure mantém ele quase cheio. Analisar a janela mais recente é
analisar o **futuro**: a tela mostrava o que só ia sair dali a ~1–2 s.

Correção: `AudioAnalyzer::analyze(dt, latencyFrames)` recua a janela em `latencyFrames`, e o
motor informa esse valor como **`ring.availableFrames()`** — os frames que já foram empurrados
e ainda não saíram na caixa. O histórico do analisador subiu de 2 s para **3 s** para caber o
ring cheio (2 s) com folga para a janela da FFT.

- O atraso é medido a cada quadro, então oscila com o backpressure e com o seek — não é um
  número fixo "chutado".
- A latência do dispositivo (buffer do PipeWire, ~20–50 ms) não é compensada: fica abaixo do
  limiar perceptível e exigiria consultar o relógio do servidor de áudio.
- `AMPLIA_VISUAL_LOG=1` imprime o atraso medido a cada 20 quadros (escape de depuração).

Teste em `amplia-smoke`: um tom de 1024 amostras seguido de 60000 de silêncio — sem atraso o
analisador vê silêncio, com atraso de 512 amostras encontra o tom, e atraso maior que o
histórico cai no silêncio. As três checagens existem para impedir que alguém "conserte" a
sincronia removendo o parâmetro.

## D-060 — Malha de pontos no espectro parado

Pedido do usuário: sem som o bloco do espectro virava um retângulo vazio. O visualizador do
original nunca fica vazio — tem a malha de pontos ao fundo.

Decisão: a **malha é sempre desenhada** (20 colunas, um ponto de 2 px a cada 7 px, cor
`#1e261b`), e as barras entram por cima quando há sinal. Assim:

- o bloco parado tem textura e comunica "aqui é o espectro", sem precisar de caixa ou rótulo;
- o bloco tocando ganha uma escala visível, o que ajuda a ler a altura das bandas;
- zero estados especiais no código — não existe caminho "sem áudio" separado.

## D-061 — Analisador de desempenho e taxa do visualizador em Preferências

Pedido do usuário: o analisador de desempenho/calibração de fps podia morar dentro de
Preferências, em vez de um menu ou janela própria.

Concordo, e por três motivos: (a) é **configuração**, não ação do dia a dia — o menu de opções
serve para o que se alterna enquanto se ouve; (b) quem ajusta fps quer ver o custo junto, e a
aba mostra os três números na mesma linha; (c) a F2D (esquema de cores) já vai precisar de uma
aba de aparência, e Preferências é o lugar onde essas escolhas se acumulam.

Aba **Visualização**:
- `Mostrar espectro e medidores` (equivale ao menu **Opções ▸ Visualizador**, mesma chave
  `visual/enabled`);
- `Quadros por segundo` — slider 10–60, aplicado na hora (`visualTimer_->setInterval`);
- `Calibrar…` — mede ~10 s e mostra `Medido: X ms por quadro, Y% de um núcleo a Z fps`.

Como a calibração mede: alimenta um `AudioAnalyzer` local com um tom, desenha o painel de
verdade num `QPixmap` (`display_->render`) quadro a quadro e mede o custo de cada desenho.
Descarta o **primeiro segundo** (primeira pintura e cache de fonte não representam o regime) e
usa o **p95** das amostras. O fps escolhido é `clamp(600 / p95, 10, 60)` — ou seja, o desenho
pode ocupar no máximo **60% do orçamento de um quadro** (40% de folga). O CPU% é
`p95 × fps / 10`, a fração de um núcleo.

Chaves novas na INI: `visual/enabled`, `visual/fps`, `visual/fpsCostP95Ms`, `visual/fpsCpuPercent`
(as duas últimas só registram a medição, para não recalibrar toda vez). Escapes de QA:
`AMPLIA_CALIBRATE=1` roda a calibração no start e `AMPLIA_CALIBRATE_LOG=1` imprime o resultado.

Medição na máquina do usuário: **p95 = 0,29 ms** → 60 fps custam ~1,7% de um núcleo, muito
abaixo do padrão de 15 fps.

Junto: a nota da regra de scrobble saiu do rodapé do diálogo e voltou para dentro da aba
**Scrobbling** — ela aparecia em todas as abas.

### Medidores: sem trilho, mesma silhueta das barras (ajuste final)

Três tentativas, registradas porque cada uma explica a anterior:

1. **Altura cheia com trilho de 12 px** — a coluna escura até o topo desenha uma barra visível
   mesmo com nível baixo; parecia um "poste" mais alto que o espectro.
2. **78% de altura** — encurtou a coluna e inverteu o problema: o medidor ficou abaixo das
   barras altas.
3. **Altura cheia, trilho de 2 px** — o fio ainda subia até o topo e continuava lendo como
   "medidor mais alto" (foi o que o usuário destacou em amarelo).

Decisão: **não há trilho**. O medidor é só a coluna de nível (12 px de largura) com o topo
segurado (2 px mais claro), apoiada na mesma base e com o mesmo teto de 0 dBFS das barras.
Sem coluna de fundo, a silhueta do medidor é a mesma das barras — e o que se compara é nível
com nível, não desenho com desenho.

Consequência aceita: no silêncio os medidores desaparecem junto com as barras — por isso a
malha de pontos passou a cobrir **a área inteira** (medidores incluídos), num passo único, e
as letras **L** e **R** aparecem na base das colunas **só quando o nível está em zero**. Com
música tocando as letras sumiriam dentro da barra acesa, então elas existem exatamente para o
estado em que não há nada para indicar.

### Ajustes finais do visualizador (stop, malha e vão)

Três correções pedidas depois de usar:

1. **No stop, as barras descem completamente.** Dois motivos somados: o `PlayerEngine::stop()`
   e o `load()` limpavam o ring e o equalizador, mas **não** o analisador — a janela de 3 s
   continuava com o último áudio e o espectro congelava; e, no fim da faixa, o `Idle` mantinha
   a última janela visível. Agora o analisador é resetado em `load()`/`stop()`, e o tique do
   visualizador só analisa quando o estado é `Playing` (fora disso, quadro vazio) — o que
   também resolve o pause e o fim da faixa.
2. **A malha estava à direita das barras.** Os pontos eram desenhados num laço próprio, com
   origem e passo próprios; as barras começam em `barsStart` e têm passo `barW`. Agora cada
   fileira de pontos é calculada como `barsStart + i * barW + (barW - 2) / 2` — o centro da
   barra correspondente — e o mesmo vale para os medidores.
3. **Pontos no vão entre medidores e espectro.** O campo contínuo enchia o espaço reservado
   entre os dois blocos; a impressão era de colunas que "não estavam sendo desenhadas". O vão
   ficou limpo: só medidores e bandas têm fileira de pontos.

### Pausa congela, stop desvanece, L/R no topo

Pedido do usuário, e as três fazem sentido por motivos diferentes:

- **Pausa congela.** Pausa é um estado que se retoma: a música volta dali a instantes. Decair
  ali daria a informação errada ("acabou"). O painel guarda o último quadro bom (`lastVisual_`)
  e o redesenha enquanto o estado for `Paused`.
- **Stop desvanece.** Corte seco parece pane de render, não fim de música. O quadro decai
  exponencialmente com constante de **0,25 s** (`exp(-dt / 0.25)` em bandas, topos e medidores)
  e, quando tudo passa de 1%, vira quadro vazio — a mesma queda de um VU analógico.
- **"L" e "R" no topo.** Embaixo, a letra ficava coberta pela barra acesa; agora ficam no topo
  da coluna, desenhadas **depois** dos medidores. Ali o nível só chega em 0 dBFS, então o
  rótulo fica visível o tempo todo sem sujar o nível.

O fim da faixa (`Idle` por EOF) usa o mesmo desvanecimento do stop — para quem ouve, é o mesmo
acontecimento.

### Medidores acompanham a largura da janela

Sintoma relatado: alargando a janela, o espectro se redistribui e os medidores ficam do mesmo
tamanho — dois fios perdidos à esquerda de barras largas.

Causa: os medidores tinham largura **fixa** (12 px) enquanto as barras são calculadas como
`barsSpace / kBands`, ou seja, proporcionais. Numa janela de 760 px a área do espectro passa de
196 para ~538 px e as barras vão a 23 px, mas os medidores continuavam em 12.

Correção: largura proporcional com teto e piso — `clamp(area.width() / 16, 8, 22)` — e o vão
entre eles também cresce (`max(3, meterW / 4)`). O `barsLeft` já derivava de `meterW`, então o
espectro se ajusta sozinho.

## D-062 — Skins: só as clássicas (`.wsz`), como modo de UI (fase F7)

Alinhado antes de começar a F2D, para não descobrir depois que a F5 custava o triplo.

- **Escopo**: skins clássicas do Winamp 2.x, carregadas de arquivo local. Modernas
  (`.wal`) ficam fora — são XML + Maki, um motor de interface inteiro; o autor do Webamp
  tentou e documentou por que não fecha.
- **Acervo**: o Winamp Skin Museum serve `.wsz` originais (100 mil+), então qualquer skin
  de lá carrega no nosso renderizador. Não redistribuímos skin nenhuma.
- **Arquitetura**: skin é um modo alternativo de desenhar a janela, com bitmaps e regiões
  de clique; o layout moderno (widgets) fica desativado nesse modo. Não existe "aplicar
  skin" a widgets Qt.
- **Pré-requisitos que a F2D já paga**: tokens de cor centralizados, desenho separado do
  layout e nenhuma geometria do app amarrada ao motor de áudio.
- **Ordem sugerida**: depois da F3 (biblioteca) — a biblioteca é o que faz o app ser usado;
  a skin é o que faz ele ser mostrado. Se a prioridade virar portfólio, a F5a sobe.
- **Limite de plataforma**: no Wayland não há como posicionar as três janelas coladas; a
  alternativa é desenhar tudo numa janela só (menos fiel).

### Renumeração (20/11)

- **F5 — Atalhos do Winamp**: paridade de teclado com o 2.x. Barata, aparece a cada uso e
  não depende de nenhuma outra fase.
- **F6 — Busca de tags**: em pausa, como já estava.
- **F7 — Skins clássicas**: era F5; desceu para deixar espaço a necessidades que possam
  aparecer antes de uma frente do tamanho de um renderizador de skin.

## D-063 — Nome: Amplia

Decidido em 20/11, depois de passar por nomes que colidiam (dois players Winamp-style e um
amplificador de fone com o mesmo nome) e por um nome que evocava a Winamp de perto demais
para publicar.

- **Amplia** é verbo em português e espanhol (amplificar), a raiz `ampli-` atravessa
  idiomas, pronuncia-se sem ambiguidade ("am-PLEE-a") e não carrega a marca de nenhum
  player no nome.
- No nicho de players o nome está **livre**; a colisão conhecida é a **Lacuna Amplia**
  (identidade digital, com SDK `amplia-client` no npm) e uma org de IoT — o que, para uso
  privado, não muda nada.
- Identidade trocada: `io.github.cassiofiorin.Amplia`, binário `amplia`, MPRIS
  `org.mpris.MediaPlayer2.amplia`, ícone/desktop renomeados, INI em
  `~/.config/amplia/amplia.ini`, dados em `…/data/cassiofiorin/Amplia`.
- Ferramentas: `amplia-smoke`, `amplia-ui-smoke`, `amplia-ui-preview`, `amplia-tray-probe`
  (os alvos do CMake seguem `amplia*`; só o `OUTPUT_NAME` mudou, para não reescrever 5 mil
  linhas de namespace de uma vez).
- Escapes de depuração deixaram o prefixo antigo e passaram a `AMPLIA_*`.
- **Ícone**: raio (áudio) + "+" (soma com a amplificação), sobre o quadrado escuro; o "+"
  em âmbar claro para não competir com o raio.
- Migração: INI, `library.db` e presets copiados do diretório do app antigo.

## D-064 — Esquema de cores por tokens (`Theme`), não por stylesheet solto

- `src/ui/theme.h/.cpp`: `struct Theme` com três grupos — moldura (fundo, borda, controles,
  texto, acento, groove, handle), lista (fundo, texto, seleção, número) e display (topo/base,
  aceso, apagado, off, rótulo, valor, malha, barra, topo da barra).
- `activeTheme()` é global e os widgets que se pintam à mão (`DisplayPanel`, `RoundButton`,
  `PlaylistDelegate`, `EqCurveView`) leem dela. O stylesheet é **gerado** por
  `styleSheet(theme)` e aplicado em `qApp` — assim diálogos e menus herdam sem cada um
  precisar de uma cópia.
- Troca de esquema: `setTheme(id)` grava `appearance/theme`, reaplica a folha e dá `update()`
  em todos os widgets (o stylesheet sozinho não repinta quem desenha com `QPainter`).
- Cinco presets: Grafite (padrão, o visual anterior), Verde LCD, Âmbar, Azul aço e Papel
  (claro). Nomes descrevem cor, não skin de origem — mesma regra da D-051.
- **Não** implementado ainda: "Seguir o sistema" e a verificação automática de contraste
  4,5:1. Ficaram no roadmap da F2D.

### Ajustes de contraste e alinhamento (20/11)

- **Display escuro recalibrado.** Fundo passou a preto de verdade (`#050505`→`#000`), o
  segmento **apagado** virou cinza neutro (`#262626`-ish) e o acento ficou só no que está
  aceso. Motivo: em LCD/CRT de matriz de pontos o segmento não desenhado **não tem cor** —
  ele é o vidro. Escurecer o próprio acento produzia "LED verde", não LCD. Valeu para
  Grafite, Verde LCD, Âmbar e Azul aço (Papel é claro e mantém o seu).
- **"L" e "R" subiram** para a linha de `KBPS`/`KHZ`: em cima do medidor, a letra ficava
  embolada com a coluna acesa dependendo da cor. Ali usam a mesma tipografia das outras
  informações e nunca encostam no nível.
- **Rótulos do EQ centrados pelo groove.** O `QLabel` do valor ocupava a largura da coluna
  (35 px) enquanto o slider tinha 26 px fixos e ficava à esquerda — o centro do texto caía
  5 px à direita do centro da barra. Correção: os rótulos de valor e de frequência têm a
  mesma largura do slider (26 px), então os três centros coincidem.
- **Sorteio agrupado** em Preferências: caixa, nível e explicação vivem num bloco indentado,
  deixando claro que o slider depende da caixa.

- **Sorteio virou `QGroupBox`.** O bloco tem moldura e título próprios, fica por último na aba
  Reprodução (depois de "fechar para a bandeja" e "play volta ao início") e desabilita
  inteiro quando a caixa está desligada. O texto da caixa virou "Ativar sorteio" para não
  repetir o título do grupo.
- **Lista preta nos temas escuros.** No Verde LCD o fundo da playlist era um verde quase
  preto; preto puro aumenta o contraste do texto claro e separa a lista do painel.

## D-065 — Misturador de cores: quatro bases e um contraste

- **Entradas**: fundo, destaque, secundária e **cor dos botões**, mais um **contraste global**
  (80–140%). O usuário mexeu naquelas quatro cores; todo o resto (33 tokens) é **derivado**.
- Derivação (`makeCustom`, em `src/ui/theme.cpp`): do fundo saem superfícies, bordas, trilhos
  e a lista (mais escura que a janela); do destaque saem display aceso, barras, seleção e
  controles marcados; da secundária saem texto, valores, rótulos e o cinza dos segmentos
  apagados; da cor de botões saem os três estados (normal, hover e pressionado). O contraste
  multiplica as distâncias de luminosidade (borda, trilho, texto fraco), sem tocar no matiz.
- **Texto sobre destaque é automático**: `readableTextOn()` escolhe preto ou branco pelo luma.
  É a única decisão que não fica na mão do usuário — sem ela, uma seleção clara com texto
  claro ficaria ilegível.
- **Editor** (`src/ui/theme_editor.{h,cpp}`): quatro amostras clicáveis (abrem o `QColorDialog`
  do Qt, **não** o nativo, para ter roda/HSV, hex e conta-gotas iguais em qualquer desktop),
  slider de contraste e "Partir de" um esquema existente. Cada mudança emite
  `previewChanged` e a janela **atrás** do diálogo repinta na hora; `Cancelar` restaura o
  esquema que estava ativo.
- Persistência: `appearance/theme=personalizado` + `customBg`, `customAccent`,
  `customSecondary`, `customButtons` (hex) e `customContrast`.
- Menu **Aparência**: presets, **Personalizado**, separador e **Editor de cores…**; o item
  marcado é sincronizado por `syncThemeChecks()` também na carga inicial.
- **Pendente**: aviso de contraste baixo (o texto de alerta quando fundo e botões ficam
  quase iguais) e o CSV de importação/exportação — desenhados, ainda não implementados.

## D-066 — Temas personalizados em CSV (um arquivo por tema)

- **Formato**: `id,nome,fundo,destaque,secundaria,botoes,contraste`, uma linha por tema, cores
  em `#RRGGBB`. Lê de volta construindo por `makeCustom` — o resto da paleta é derivado, então
  o CSV carrega quatro cores e um número, não 33.
- **Armazenamento**: `presets/themes/<id>.csv` em `AppDataLocation`, **um arquivo por tema**.
  O arquivo manda no id (`themeSlug(nome)`), assim renomear o arquivo renomeia o tema e apagar
  um não força reescrever os outros.
- **Limites**: 30 personalizados na aplicação e 30 linhas por arquivo importado. Ao encher, a
  importação é recusada inteira com mensagem — nada é truncado nem sobrescrito em silêncio.
  Linha inválida (hex quebrado, contraste fora de 80–140, campos faltando) é ignorada e vira
  aviso numerado; linha começando com `#` é comentário e não gera aviso.
- **Modelo CSV**: cabeçalho + uma linha de exemplo comentada, para servir de molde a outras
  ferramentas (inclusive geração por IA) sem que a linha de exemplo seja importada.
- **Fluxo completo**: editor de cores → **Salvar tema atual como…** (nome + arquivo) →
  exportar CSV → outra máquina → importar CSV. Sem o passo do nome, uma paleta do editor não
  teria arquivo para exportar; foi o buraco que a implementação fechou.
- `themeToCsvRow` grava as **bases** guardadas em `Theme::custom*` (não tenta "desderivar" as
  cores finais). Para temas embutidos usados como ponto de partida, a exportação usa os tokens
  equivalentes (fundo, destaque, texto, botões) com contraste 100.

## D-067 — Aparência: uma janela, sem menu suspenso; mais o tema Clássico

- **Menu**: `Aparência` deixou de ser um menu de topo. A barra voltou a três itens e a entrada
  vive em **Opções ▸ Aparência…** (`Ctrl+,`). O menu antigo misturava escolha (lista de rádio)
  com administração de arquivos (salvar/importar/exportar), e um menu suspenso não tem onde
  mostrar *como* um esquema é.
- **Janela** (`ThemeDialog`): lista à esquerda — Embutidos, Meus temas, Personalizado — e o
  editor de quatro cores à direita. Rodapé: Salvar como… · Importar/Exportar CSV… · Modelo
  CSV… · Excluir · Reverter · Fechar.
- **Aplica na hora**, sem OK/Cancelar: escolher na lista troca o esquema, mexer numa cor vira
  `Personalizado`, e **Reverter** devolve o esquema que estava ativo quando a janela abriu.
  Fechar mantém o que está na tela (e grava a paleta editada).
- **Excluir** pede confirmação, só vale para tema salvo (presets e "Personalizado" ficam
  desabilitados) e apaga o CSV do tema.
- **Contraste** passou a mexer no que se vê: o texto vai em direção a branco/preto conforme o
  valor (80% aproxima do fundo, 140% afasta), e não só bordas e trilhos. Antes a variação era
  de 0,22 → 0,31 na mistura da borda — invisível na prática.
- **Lista mais preta**: em tema escuro o fundo da playlist agora mistura 60% com preto (era
  35%), recuperando a leitura "playlist preta" do clássico.
- **Tema Clássico** (`makeClassic`): painéis azul-acinzentados, display preto com verde forte,
  playlist preta com texto verde e seleção azul — a leitura da skin base do original, feita
  só de contraste (sem relevo). Passa a ser o segundo item da lista de embutidos.

## D-068 — F2D: cada elemento é uma janela auxiliar

- **Playlist** deixou de ser painel da janela principal: virou `QWidget(this, Qt::Tool)` com
  título próprio. Consequências que motivaram a mudança:
  - o botão PL **não redimensiona mais a principal** — era isso que fazia a janela inteira
    se mexer no Wayland, onde o compositor decide posição e o crescimento obrigava o KWin a
    reencaixar a janela na área visível;
  - a auxiliar **não entra na barra de tarefas nem no Alt+Tab** (janela transiente do pai),
    então alternar entre player e playlist é um clique, não uma troca de aplicativo;
  - o espaço da lista dobra de altura sem espremer o display.
- **Equalizador** virou janela auxiliar também (`setWindowFlag(Qt::Tool)`), pelo mesmo motivo
  e porque é ele que a skin clássica desenha como janela `eqmain` na F7.
- Persistência: `window/playlistWidth` e `window/playlistHeight` (tamanho). No Wayland a
  posição é do compositor e não é salva; no X11 há espaço para guardar posição depois.
- Fechar a principal fecha a auxiliar (`closeEvent`); fechar a auxiliar só esconde e o botão
  PL desmarca (`eventFilter` no evento `Close`).
- A **Biblioteca (F3)** nasce no mesmo molde: janela auxiliar, sem entrada na barra, com
  tamanho salvo.

## D-069 — Wayland é o caminho; X11 é escape documentado

- O manifest entrega **os dois sockets** (`--socket=wayland` e `--socket=x11`). O app inicia
  em **Wayland quando existe** (verificado com `QT_DEBUG_PLUGINS=1`: carrega `libqwayland.so`
  com `DISPLAY=:0` e `WAYLAND_DISPLAY=wayland-1` presentes) e aceita
  `QT_QPA_PLATFORM=xcb` como escape para diagnóstico.
- **Não forçamos X11**: no Wayland o app é nativo (escala fracionária, latência direta); no
  XWayland ele ganharia acoplamento de janelas ao custo de tradução e de depender de um
  componente que as distros começam a reduzir.
- **Acoplamento de janelas fica parado** como **F2D.1** (só X11): trilha por delta, âncora
  eleita no início do arraste, seguidoras com *offset* preservado, encaixe a 8 px e
  desencaixe a 40 px, trava de reentrância e coalescência de `Move` em ~16 ms.
- Consequência aceita: as janelas do Amplia vivem **desacopladas** por enquanto. É a única
  limitação de produto que o Wayland nos impõe hoje.

## D-070 — Multiplataforma como direção, não como fase

O autor declarou a intenção futura de um player **multiplataforma** (Windows primeiro), com a
proposta de "retrofit": interface atual, personalizável, áudio de qualidade — não a
reconstrução pixel-a-pixel que outros projetos fazem.

Para que isso não custe retrabalho depois, valem desde já cinco regras:

1. **Nenhuma chamada POSIX no core**: `statvfs`, `::access`, `unistd.h`, sockets abstratos e
   sd-bus vivem atrás de interfaces (`IAudioOutput`, `MprisServer`, checagem de escrita), com
   `#ifdef` concentrado — nunca espalhado.
2. **Caminhos por `QStandardPaths`** e nenhuma string `XDG_*` hardcoded no core.
3. **FFmpeg em modo LGPL** no empacotamento, para o binário poder ser distribuído sem herdar
   GPL — decisão que precisa ser tomada antes do primeiro executável compartilhado.
4. **Interface independente de DPI**: já é vetorial (Qt), mas skins `.wsz` (F7) são bitmaps e
   vão exigir escala por inteiro ou *nearest neighbor* — problema do futuro, registrado.
5. **Licença do produto**: distribuir para amigos é "conveying" do **nosso** binário; o que
   continua fora de alcance é a marca e os artefatos da Nullsoft (D-007, D-046).

Estado: Windows entra no roadmap como **avaliado, não planejado**; a ordem segue
F5 (atalhos) → F7 (skins) na plataforma atual.

## D-071 — F5 camada A: teclas do original, sem inventar combinações

Antes de implementar, contei os atalhos do fonte de referência: **193 entradas** em quatro
tabelas de aceleradores (`Src/Winamp/Winamp.rc:1888`, `:1937`, `:2016`, `:2067`), que viram
**127 combinações únicas** e **119 ações**; a Biblioteca de Mídia soma mais ~120, e o
`gen_hotkeys` registra **15 atalhos globais** editáveis (`gen_hotkeys.cpp:49`).

Decisões que vieram da contagem:

- **Não copiamos os 193.** Metade depende de janelas acopladas, skins ou plugins que não
  temos; e muitos são duplicatas (teclado numérico e letra para a mesma ação).
- **Nada de dígitos para volume**: no original `1`–`0` fazem outra coisa (`3` abre o editor
  de ID3). Volume é `↑`/`↓`, como lá.
- **`Ctrl+T`**, não `T`, para alternar decorrido/restante (`Winamp.rc:2085`).
- **`Num. 1` e `Num. 3`** pulam dez faixas (`Winamp.rc:1921`); como laptop sem teclado
  numérico é maioria, `Ctrl+←`/`Ctrl+→` fazem o mesmo.
- **Tamanho do texto da playlist** aceita `Ctrl+=`, `Ctrl+-`, `Ctrl+Shift+=`, `Ctrl+Shift+-`
  e as teclas do teclado numérico (`KeypadPlus`/`KeypadMinus`, que o Qt entrega com
  `Qt::KeypadModifier` e não com `Shift`) — o "+" do numérico ficava de fora porque só
  `Ctrl+Shift+=` estava registrado. Reset em `Ctrl+Shift+0`,
  entre 9 e 22 px, salvo em `playlist/fontPx`. O QSS deixou de fixar `font-size` na lista
  (era ele que impedia qualquer ajuste), e a fonte passa a ser definida em código.
- Atalhos registrados como `QAction` com `Qt::WindowShortcut` na janela principal: valem
  quando o foco está nela, e **não roubam as setas** da playlist, que agora é outra janela.

## D-072 — Idioma como arquivos, não como código

- **Fonte em português**, tradução por arquivos `.ts` (XML do Qt Linguist) — um por locale em
  `i18n/`. Quem quiser contribuir abre um PR só com o `.ts`; `lrelease` gera o `.qm` no build.
- Dois caminhos de entrega:
  1. **embutido** — `qt_add_translations` compila pt/en/es no Flatpak;
  2. **avulso** — no Linux, `.qm` colocado em `~/.local/share/amplia/i18n/` é carregado no
     start. Isso permite traduzir sem recompilar e testar na hora; no Windows, `%APPDATA%`.
- **Sem reinício** fica fora de escopo por ora: trocar idioma pede recriar menus e diálogos
  abertos; reiniciar é mais barato e não mente para o usuário.
- Regras que entram já (mesmo antes da F6): toda string nova nasce em `tr()`; contagens usam
  `%n` (`tr("%n faixa(s)", "", n)`) — russo tem três formas plurais e concatenação quebra a
  tradução; nada de montar frase por pedaços.
- Limites conhecidos: RTL (árabe/hebraico) exigiria espelhamento de layout, fora de escopo;
  rótulos de largura fixa do display (KBPS/ESTÉREO) precisam ser conferidos idioma a idioma.
- Fluxo de tradução: PR com `.ts` (ou Weblate, que entende `.ts` nativamente) + checagem de
  que `lrelease` compila e que nenhum `<translation>` ficou malformado.

## D-073 — Termos universais no display; o resto é interface

O display fala a língua do hardware, não a do país. Ficam **fora da tradução** e são escritos
com `QStringLiteral` (nunca `tr()`), com comentário no código explicando o porquê:

| Termo | Situação |
|---|---|
| `KBPS`, `KHZ` | unidades — universais |
| `STEREO` / `MONO` | **termo de áudio**, não tradução: equipamento no mundo inteiro estampa STEREO. Em português é "estéreo", mas o rótulo do display segue o padrão do equipamento |
| `EQ`, `L` / `R` | universais |
| `dB`, `Hz`, `kHz` | unidades |
| `PL` | abreviação herdada do editor de playlist; mantida como marca visual do painel |

Consequências:

- Menos superfície de tradução na F6: o painel não precisa de arquivo de idioma.
- Layout do painel é calculado por `QFontMetrics`, então a troca de `ESTÉREO` por `STEREO`
  (7 → 6 caracteres) só desloca a linha de informações, sem quebrar o desenho.
- O texto **da interface** (menus, diálogos, barra de status, tooltips) continua em português
  até a F6; a distinção é: display = hardware, interface = idioma.

## D-074 — F5 camadas B e C: o que o original tem e o que não fazia sentido copiar

- **Camada B (playlist)**: navegação `Home`/`End`/`PgUp`/`PgDn` e setas já vinha do
  `QListWidget`; acrescentamos **`Space` = mostrar a faixa tocando** e **`Ctrl+A` = selecionar
  tudo na janela da playlist**. As ações de edição (selecionar nada, inverter, remover,
  manter só a seleção, limpar, remover inexistentes, ordenar por título/arquivo/caminho,
  inverter, embaralhar) já existiam nos menus do rodapé desde a F1.
- **Camada C (janelas)**: `Alt+W`/`Alt+E`/`Alt+G` focam player/playlist/equalizador
  (mostrando quando preciso), `Ctrl+Tab` alterna entre as janelas visíveis, `Ctrl+A` no
  player é **sempre no topo** e `Ctrl+E` liga o **arrastar de qualquer ponto**.
- **Mesma tecla, significados diferentes por janela** é intencional: `Ctrl+A` no player é
  "sempre no topo" e na playlist é "selecionar tudo" — é o que o original faz, e as janelas
  são independentes; `Space` no player é play/pause e na playlist é "voltar para a tocando".
- **`Shift+R` — parar depois desta faixa**: flag que também **desliga o prefetch do gapless**
  (`updateNextUp()` devolve sem próxima quando a flag está ligada); `onTrackEnded()` para,
  limpa a flag e avisa. Sem isso, o gapless emendaria a próxima antes da regra valer.
- **`Ctrl+L` — abrir URL**: aceita `http`, `https`, `mms`, `mmsh`, `rtsp`, `rtmp`. URL entra
  na playlist **sem** passar pela varredura de pastas nem pela fila de metadados (sondar
  rede por item atrasaria a lista); o FFmpeg abre o stream direto.
- **`Ctrl+E` — arrastar de qualquer ponto**: `QWidget::windowHandle()->startSystemMove()` no
  painel do display e no fundo da janela — botões, sliders e lista ficam de fora para não
  roubar o clique. No Wayland é o único caminho possível (o cliente não escolhe posição).
- Persistência: `window/alwaysOnTop`, `window/easyMove`, `playlist/fontPx`. Flags restauradas
  em `loadSettings()`, com os `QAction` sincronizados.

## D-075 — F6 dividida em infraestrutura, tradução e documentação

Traduzir a interface e traduzir o README são trabalhos de naturezas diferentes e foram
separados:

- **F6a (infraestrutura)**: `tr()`, `.ts`, `lrelease`, `QTranslator`, seletor nas Preferências.
  É invisível para o usuário e não muda nenhuma frase na tela.
- **F6b (tradução)**: preencher `amplia_en.ts` e revisar layout por idioma. Precisa da F6a.
- **F6c (documentação pública)**: `README.md` em inglês + `README.pt-BR.md`, `NOTICE` de
  terceiros e o aviso de não-afiliação. **Não é tradução**: é um documento para outro leitor
  (quem baixa o app), e depende da decisão de publicar.

Racional: a F6a é pré-requisito técnico de tudo e deve vir antes de novas telas (F7); a F6b é
conteúdo; a F6c é comunicação e pode esperar o primeiro pacote compartilhado. Misturar as três
numa fase só faria a fase parecer "quase pronta" por semanas.

## D-076 — F6a: infraestrutura de idioma

- **Idioma-fonte é o português.** As strings vivem em `tr()` já em português; não existe
  `.ts` de português. O inglês é tradução, em `i18n/amplia_en.ts`.
- **Carga antes da janela.** `wamp::ui::installTranslators()` roda no início do `main()`,
  antes de qualquer widget: o Qt resolve `tr()` na construção do objeto, não no `show()`.
  O idioma vem da INI (`general/language`, lido por `wamp::ui::languageFromSettings()`, que
  não depende da janela existir).
- **Dois caminhos de `.qm`**, nesta ordem: `AppDataLocation/i18n/amplia_<code>.qm` (tradução
  sem recompilar, o caminho de quem contribui) e `:/i18n/amplia_<code>.qm` (embutido pelo
  `lrelease` no build).
- **`Sistema`** resolve por `QLocale::system()`; se for português, não carrega nada (fonte).
  Escape `AMPLIA_LANG` força um idioma em testes sem mexer na INI.
- **Troca exige reabrir o app** — retraduzir ao vivo (`LanguageChange`) é possível, mas cada
  widget precisa reimplementar `changeEvent`; não vale o custo agora. A caixa avisa.
- **O display não é traduzido** (D-073): `KBPS`, `KHZ`, `STEREO`/`MONO`, `EQ`, `L`/`R`, `dB`
  ficam `QStringLiteral`. `ESTÉREO` virou `STEREO` justamente para não depender do idioma.
- `lupdate` roda à mão (binário do SDK) para gerar/atualizar o `.ts`; o build roda `lrelease`
  e embute o `.qm` nos três alvos que desenham telas (`amplia`, `amplia-ui-preview`,
  `amplia-ui-smoke`).
- Testes: `QLocale::setDefault(pt_BR)` no começo do smoke (as asserções são em português) e
  duas checagens novas — o `.qm` traduz `&Arquivo` → `&File` e o idioma-fonte não é alterado.

## D-077 — "Reiniciar agora" recria a janela no mesmo processo

Trocar idioma exige retraduzir tudo, e o Qt não retraduz widgets que já nasceram. Em vez de
abrir um segundo processo (impossível dentro do Flatpak sem `flatpak-spawn`, além da corrida
com o socket de instância única), o app **recria a `MainWindow` no mesmo processo**:

1. a janela atual grava a INI (`saveSettingsNow()`);
2. `installTranslators()` carrega o `.qm` novo;
3. uma `MainWindow` nova nasce e é mostrada (restaura a playlist da INI, em pausa);
4. a antiga é destruída com `deleteLater()`.

A posse fica num `std::shared_ptr<std::unique_ptr<MainWindow>>` no `main()`, então os lambdas
de instância única e de linha de comando continuam apontando para a janela viva.

**Custo aceito pelo usuário**: a reprodução para. A playlist, o tema, o volume e as
preferências voltam; a posição da faixa volta para o começo, em pausa (a sessão não guarda
posição — D-029). Se um dia a posição importar, o caminho é extrair o estado do player para
fora da janela (`PlayerSession`), o que também destrava a F3 (biblioteca) e a F7 (skins).

Fluxo na interface: ao confirmar o idioma, `QMessageBox` com **Reiniciar agora** (padrão) e
**Na próxima**; o primeiro chama `saveSettingsNow()` + `restartHandler_()` e **retorna sem
tocar em membros da janela** — ela será destruída durante a chamada.

Escape de teste: `AMPLIA_RESTART_TEST=<idioma>` exercita o caminho 1,2 s depois de abrir,
sem diálogo; usado para validar que a interface volta em inglês e que o processo não cai.

## D-078 — F6b: tradução do inglês

- `i18n/amplia_en.ts` passou de 0 para **317 mensagens**, nenhuma `unfinished`: 268 traduzidas
  em três lotes e 49 que apareceram depois (rótulos curtos que a heurística da conversão
  automática pulou, mais as strings extraídas depois de corrigir o diálogo de temas).
- **Rótulos em `tr()` com literal, nunca com variável.** O diálogo de temas montava as linhas
  com `QString::fromUtf8(item.label)`; `tr()` em tempo de execução com variável não entra no
  `.ts` e não é traduzível. As quatro linhas viraram literais explícitos.
- **Nomes de esquema** (`Grafite`, `Clássico`, …) são dados em `Theme::name`, não `tr()`. Para
  traduzi-los sem duplicar fonte de verdade, `localizedThemeName(id)` guarda os literais num
  único lugar (contexto `Theme`) e a lista/combo chamam essa função.
- **Funções livres** não têm `tr()`: `warnAboutNetworkDrop` usa
  `QCoreApplication::translate("MainWindow", …)`; o mesmo vale para `theme.cpp`/`theme_store.cpp`
  (contexto `Theme`).
- `CONTRIBUTING-TRANSLATIONS.md` descreve o fluxo completo (lupdate → Linguist → lrelease →
  `.qm` avulso em `AppDataLocation/i18n`), as regras (não traduzir termos do display, preservar
  `%1`/`&`/`▸`) e o teste por `AMPLIA_LANG`.
- QA visual em `AMPLIA_LANG=en`: menus `File / Playback / Options`, janela de temas inteira em
  inglês (`Built-in`, `Graphite`, `Classic`, `LCD Green`, `Amber`, `Steel Blue`, `Paper`,
  `Custom`, `Background/Accent/Secondary/Buttons`, `Start from`), equalizador
  (`Enabled`, `Presets…`, `Import .eqf/CSV…`, `Export CSV…`, `Save curve…`, `Delete`, `Reset`,
  `Curve`, `Close`, rodapé do limitador).

## D-079 — Licença: GPL-3.0-or-later com licença comercial sob consulta

O projeto nasceu privado. Com a F6c (documentação pública) entrou a pergunta que não dava
mais para adiar: sob que licença o código sai.

Descartado: **CC BY-NC-SA 4.0** (não foi escrita para software — sem cláusula de código-fonte,
"não comercial" ambíguo, e o *share-alike* não conversa com o ecossistema de bibliotecas);
**MIT/Apache-2.0** (máxima adoção, mas permitem fork fechado — o oposto do que o autor quer);
**PolyForm Noncommercial** (proíbe comércio de verdade, mas sai do Flathub sem revisão manual,
não entra em distro nenhuma, afasta contribuição e a proteção é difícil de exercer).

Escolhido: **GPL-3.0-or-later** (`COPYING`, texto canônico verbatim) **+ licença comercial sob
consulta** (`NOTICE`). O raciocínio:

- Uso livre continua livre — inclusive comercial — mas derivado distribuído permanece aberto.
- Quem precisa de produto fechado (o uso comercial que incomodava) tem um caminho legítimo:
  negociar. Na prática, ninguém monta produto fechado sobre GPL sem falar com o autor.
- Distros e Flathub aceitam sem discussão, então o projeto continua distribuível.
- Copyleft é aplicável em tribunal; NC não é, na prática, para projeto pequeno.

Consequência registrada: o README passa a dizer em uma linha o que isso significa para quem
chega (usar/estudar/modificar/redistribuir; derivado aberto; licença comercial para fechado),
e o `NOTICE` lista dependências e a não-afiliação à Nullsoft/Winamp.

## D-080 — Estado da playlist ao fechar, e onde a posição de janela pode existir

Dois problemas relatados com o app em uso, de naturezas diferentes.

### A playlist não voltava aberta

`closeEvent()` fechava a janela auxiliar **antes** de `saveSettings()`, e o salvamento
perguntava `playlistWindow_->isVisible()` — que já era falso. Resultado: a INI aprendia
"fechado" em toda saída, independentemente do que o usuário via na tela.

Correção em duas partes: o estado é anotado no começo de `closeEvent()` (`playlistOpenAtExit_`)
e a flag `closing_` faz `saveSettings()` usar essa anotação em vez de reler a janela. Sem a
flag, o `hide()` da auxiliar dispara um `saveSettings()` tardio que regrava "fechada" —
foi o que aconteceu na primeira tentativa de conserto.

### Posição de janela

No Wayland **o cliente não posiciona janela**: `move()` é ignorado e o compositor escolhe
onde a janela nasce. Portanto "lembrar a posição" não é um recurso que o app possa
implementar ali — nem para a principal, nem para a playlist, nem para o equalizador.

O que foi feito: `saveGeometry()`/`restoreGeometry()` são usados **só onde posicionamento
existe** (`windowPositionSupported()` = plataforma que não é Wayland), incluindo
`window/playlistGeometry`. Em Wayland o app continua salvando largura/altura, que são
respeitadas.

No Wayland, quem resolve isso é o compositor: **KWin → janela → Mais Ações → Configurar
Configurações Especiais da Janela → Posição**, fixando a posição por aplicação. É regra do
ambiente, não do produto — e vale para qualquer app, não só este.

## D-081 — Janelas auxiliares e a barra de tarefas no Wayland

`Qt::Tool` com pai tira a janela da barra de tarefas no X11 porque o Qt define
`_NET_WM_WINDOW_TYPE_UTILITY`. No Wayland **não existe tipo de janela**: o que marca
subordinação é o `xdg_toplevel.set_parent`, e o Qt só o monta quando as duas janelas já têm
handle. Como a playlist é criada dentro de `buildUi()`, antes de a principal ser mostrada, o
parentesco nunca chegava ao compositor — resultado: duas entradas na barra de tarefas.

Correção: `createWinId()` na auxiliar seguido de `windowHandle()->setTransientParent(...)`, e
a mesma chamada depois de cada `show()` (o handle da principal pode nascer depois). O
equalizador segue o mesmo caminho. Efeito colateral: a auxiliar também passa a ficar acima da
principal e a minimizar junto, que é o comportamento esperado de janela dependente.

Verificação pelo lado do compositor: `org.kde.KWin.getWindowInfo(uuid)` devolve
`hasTransientParent`, `skipTaskbar` e `type` de cada janela (uuid vem de `kdotool search`).
Resultado medido nesta sessão: **a playlist continua com `hasTransientParent: false`** mesmo com
o cliente reportando `transiente=1`. A mesma consulta na janela de Preferências (QDialog
**modal**) devolve `true` — ou seja, no Wayland o Qt só envia `xdg_toplevel.set_parent` para
diálogos modais, não para janelas `Qt::Tool`/`QDialog` não modais.

Consequência: com playlist em janela separada, **o Wayland mostra uma entrada na barra de
tarefas** e não há API de aplicativo que mude isso (o protocolo não tem "skip taskbar"). O
caminho de sistema é a regra do KWin; o caminho de produto é a playlist voltar a ser painel da
mesma janela. Decisão pendente com o usuário.

### Sobra de copiar/colar corrigida no caminho

`setReplayGainMode()` gravava `visual/enabled`, `visual/fps`, `visual/fpsCostP95Ms` e
`visual/fpsCpuPercent` junto de `replaygain/mode` — herança de um bloco vizinho. Os valores
eram os mesmos em memória, então não corrompia nada, mas gravava quatro chaves fora de
propósito a cada troca de modo. Agora grava só a sua, e o nome exibido na barra de status
passou a vir de `tr()`.

## D-082 — Lista instantânea, tag sob demanda e "missing file"

Problema: a abertura restaurava a sessão validando o cache com `stat` de **cada** arquivo e
sondando com FFmpeg o que não batia. Com 406 faixas num share CIFS, isso era o custo inteiro
do startup (2,5–7,3 s medidos) — e não tinha nada a ver com a separação em janelas.

Agora, como no original:

| Quando | O que acontece |
|---|---|
| Abrir o app | a lista vem da INI; a tag vem do cache **sem** `stat` (`TagCache::lookupFast`); nada de sondagem |
| Adicionar arquivos/pasta/playlist | fila de metadados como antes (ação explícita, o usuário está olhando) |
| Tocar uma faixa | o decoder entrega as tags; a linha e o cache são atualizados |
| Salvar no editor de tags | reprobe + atualização da linha e do cache |
| Arquivo ausente ao tocar | linha ganha `⚠` e é **pulada** (`playIndex` percorre a lista uma vez) |

Consequências assumidas:

- Um arquivo editado por ferramenta externa mostra tag velha até ser tocado ou editado aqui.
  O cache não é revalidado em massa no startup — é o preço de abrir instantâneo.
- Faixa sem cache aparece com o **nome do arquivo** até ser tocada. A coluna de duração fica
  vazia nesse meio-tempo.
- Nada é removido da lista automaticamente: share desmontado volta ao normal quando voltar.
  "Remover inexistentes" continua sendo ação manual do menu.

O aviso `⚠` só é descoberto na hora de tocar — que é exatamente o comportamento pedido. Por
isso ele não substitui uma verificação em massa; se um dia isso for desejado, o caminho é
uma ação explícita de "verificar a lista", não um custo escondido na abertura.

## D-083 — Dois modos de playlist: integrada (padrão) e janela própria

O modo externo continuou mostrando dois problemas no Wayland — duas entradas na barra de
tarefas e as duas janelas abertas sobrepostas no centro — porque o Qt só envia
`xdg_toplevel.set_parent` para diálogos **modais**, e o protocolo não tem "skip taskbar".
Nenhum ajuste de atraso resolve isso: é capacidade ausente, não corrida de tempo.

Decisão: a lista é **um painel com dois donos**, escolhidos por `playlist/mode`.

| | `integrada` (padrão) | `externa` |
|---|---|---|
| Onde vive | `mainLayout_` da janela principal | janela auxiliar `Qt::Tool` |
| `PL` | cresce/encolhe a principal | abre/fecha a auxiliar |
| Geometria | `window/integratedHeight` | `window/playlistWidth/Height` + `playlistGeometry` |
| Barra de tarefas | uma entrada | duas no Wayland, uma no X11 |

- `applyPlaylistMode()` é o único lugar que troca o pai do painel (`setParent`) e o
  reencaixa no layout certo; `setPlaylistMode()` guarda a altura do painel antes de trocar,
  aplica e regrava.
- As teclas do Playlist Editor (`Espaço` = ir para a faixa tocando, `Ctrl+A` = selecionar
  tudo) passaram a ser `QAction` presas ao **painel** com `Qt::WidgetWithChildrenShortcut`.
  Presas à janela auxiliar, deixariam de funcionar no modo integrado; presas à principal,
  brigariam com o `Espaço` do player.
- `playlistOpen_` virou a fonte da verdade da visibilidade (antes era
  `playlistWindow_->isVisible()`, que no modo integrado é sempre falso). `closeEvent`,
  `saveSettings` e o gancho de depuração passaram a usá-la.
- Por que manter o modo externo: no Windows o posicionamento funciona e o modelo do original
  é multi-janela. O modo externo é o molde do porte, não um resto do passado.

## D-084 — Modo da playlist na aba Geral e guarda de sessão

- O seletor `Playlist:` (integrada / janela própria) saiu da aba **Reprodução** e foi para
  **Geral**, logo abaixo de `Idioma`. Os dois são escolhas estruturais — onde a lista mora e
  em que língua a interface fala —, não ajustes de audição; e são as únicas que valem para a
  próxima abertura ou para o layout inteiro.
- **Guarda de sessão**: abrir o Amplia com um arquivo na linha de comando desliga a
  restauração (D-029) e a lista começa vazia. Até agora, sair gravava essa lista vazia por
  cima da sessão anterior. Agora `saveSettings()` só grava `playlist/items`/`playlist/current`
  quando `sessionRestored_` (a lista veio da sessão) **ou** `playlistDirty_` (o usuário mexeu
  na lista nesta execução).
- `playlistDirty_` é marcado nas mutações de conteúdo: adicionar (diálogo, arrasto, pasta,
  `.m3u`, URL), remover, limpar, inverter, embaralhar, ordenar, remover inexistentes e
  "manter só a seleção". **Abrir um arquivo para tocar não marca** — inclusive pela linha de
  comando, que é justamente o caso que destruía a sessão. Quem marca ao escolher arquivo é o
  diálogo "Abrir…", porque ali a intenção é do usuário.
- Verificado nos dois sentidos: rodar com um arquivo e sair → `[playlist]` intacta; rodar
  apontando para uma pasta (adição explícita) → lista nova gravada.

## D-085 — Tamanho da janela vale em qualquer plataforma; posição só no X11

Contexto: no Wayland a janela voltava sempre ao tamanho padrão. Diagnóstico: `saveSettings()`
gravava `window/geometry` (largura + altura + posição) **atrás de `windowPositionSupported()`**,
que é falso no Wayland — então nada de tamanho era salvo, e o que sobrava
(`window/width` + `window/collapsedHeight`) não cobria a playlist aberta.

Decisão: separar as duas coisas de vez.

- **Tamanho**: `window/size` (QSize total) e `window/panelHeight` são gravados em qualquer
  plataforma; a restauração lê `window/size` e **deriva** a altura compacta
  (`total − painel`, quando a playlist veio aberta), com piso `kCompactFloor` (274).
- **Posição**: continua em `window/geometry` + `restoreGeometry`, só sob
  `windowPositionSupported()`.
- **Janela da playlist** (modo externo): mesmo raciocínio — tamanho sempre, geometria só no X11.

Por que não guardar só a compacta (como antes): com o painel aberto, `height()` inclui os 300
do painel; gravar isso como compacta reabriria a janela 300 px alta demais quando a playlist
fosse fechada. Guardar o total e a altura do painel, e derivar na leitura, mantém as duas
formas coerentes.

Verificação: resize real para 760×600 com o painel fechado → log `saveSettings: tamanho=760x572`
→ INI `size=@Size(760 572)` → reabrir → KWin reporta `760×600`. Antes disso, a medição estava
sendo feita na janela errada (`kdotool search --name "Amplia"` casa também com a aba do Firefox
que abriu o repositório): lição registrada — filtrar por `caption` exata do KWin.

## D-086 — Teclas da lista: ShortcutOverride em vez de QAction

Sintoma relatado: no modo integrado, **Ctrl+A não selecionava tudo** e as **setas mexiam no
volume** em vez de rolar a lista.

Causa: as ações da lista usavam `Qt::WidgetWithChildrenShortcut` presas ao painel, mas a
janela principal tinha os mesmos atalhos com `Qt::WindowShortcut` (`Ctrl+A` = sempre no topo,
setas = volume/seek). Com o foco na lista, os dois conjuntos ficam ativos → ambiguidade, e o
Qt simplesmente não dispara nenhum: daí "Ctrl+A não faz nada" e "seta muda o volume".

Correção: as teclas que pertencem à lista passam a ser resolvidas no `eventFilter` do
`QListWidget`, tratando `QEvent::ShortcutOverride` e chamando `accept()`. Aceitar o override
faz o Qt entregar o evento como `KeyPress` ao widget em vez de disparar o atalho da janela —
então a lista rola com as setas e recebe Ctrl+A/Espaço. As `QAction` de menu continuam
existentes (com o mesmo efeito), só deixaram de declarar atalho para não recriar o conflito.

Consequência de desenho, igual ao original: `Ctrl+A` e as setas têm significados **por
janela/foco** — no player, sempre no topo e volume; na lista, selecionar tudo e rolar.

### Correção: abrir com a playlist ligada (21/11)

Três defeitos somados, todos no caminho "abrir com o painel ligado":

1. **`showEvent` não era confiável para agendar.** Em alguns ambientes a janela é mapeada
   durante a construção, então o `showEvent` acontecia **antes** de `loadSettings()` ler
   `playlist/visible` — o agendamento nunca era feito e a lista não abria. O agendamento
   virou `schedulePendingPlaylistOpen()`, idempotente, chamado do `loadSettings()` **e** do
   `showEvent`.
2. **Altura do painel com dois nomes.** `saveSettings()` gravava `window/panelHeight`, mas
   `loadSettings()` lia `window/integratedHeight`: o painel voltava sempre com o padrão (300)
   ou com um valor velho (160), e daí a janela abria com 160 px a menos.
3. **Altura compacta derivada do tamanho total.** `compactHeight = size - panelHeight` e
   `panelHeight = height - compactHeight` se realimentavam: cada fechamento com o painel
   aberto empurrava os dois valores. Agora `window/compactHeight` é gravado explicitamente e
   a derivação só serve de migração para INIs antigas.

### Barra de status: fila de metadados e versão (21/11)

Pedido do usuário: acompanhar a leitura de tags numa lista grande ("não feche durante o
processamento") e ver a versão da build para reportar erro.

- Dois rótulos fixos na `QStatusBar`: `queueLabel_` (esquerda, `addWidget(…, 1)`) e
  `versionLabel_` (direita, `addPermanentWidget`). Mensagem passageira (`showMessage`) não
  serve: some sozinha e é sobrescrita por qualquer outro aviso.
- Texto: `Lendo metadados… 12/400 — não feche`, com o total acumulado das filas somadas
  (`metadataTotal_ += missing.size()` em cada `enqueueAll`) e `done = total - pending`.
  O aviso completo fica no tooltip.
- **Detalhe que custou duas tentativas**: os rótulos têm fundo transparente, e o texto de
  uma mensagem passageira por baixo aparecia nos vãos, deixando um "s" solto ao lado da
  versão. Correção: `statusBar()->clearMessage()` enquanto o contador está visível.
- Versão: `0.1.0 (96c818a)` — número de `project(VERSION)` e commit curto, **sem o nome do
  app** (ele já está na janela, na bandeja e no menu; repetir só gastava a largura da barra). Vem de
  **header gerado** (`src/ui/version.h.in` + `configure_file`), não de
  `target_compile_definitions`: as aspas das definições se perdem e o pré-processador
  recebe `0.1.0`, o que quebra a compilação.
- `AMPLIA_GRAB_DELAY_MS` permite capturar estados transitórios nos testes de interface.

## D-089 — Biblioteca: índice no mesmo banco, varredura separada da exibição

A F3 começou pelo caminho mais curto que entrega uso real: listar o que já está indexado
e apontar pastas-raiz.

- **Mesmo banco**: a tabela `roots(path TEXT PRIMARY KEY)` entrou no `library.db` que já
  guarda as tags. Não há segundo arquivo para manter, nem cópia de metadados: a Biblioteca
  é uma **visão** das faixas cujo caminho começa por alguma raiz.
- **`refreshLibrary()` é só banco** (`roots` + `allPaths` filtrado + `lookupFast`,
  ordenado por artista/álbum/título). Varrer pasta de rede dentro da abertura de janela
  travava a interface inteira — inclusive o timer de captura dos testes — porque cada
  arquivo novo dispara `avformat_open_input` pelo CIFS.
- **`rescanLibrary()` é a varredura**: `expandAudioPaths` por raiz, cursor de espera, e
  enfileira só o que falta (`metadataTotal_ += missing.size()`), o que faz o contador da
  barra de status funcionar igual ao de "Adicionar pasta".
- **Contador compartilhado**: `updateMetadataStatus()` também alimenta
  `library_->setStatus(...)`. A Biblioteca não tem fila própria; mostrar o andamento na
  própria janela evita fechar o app no meio da indexação.
- **Tags chegam uma a uma**: `onMetadata()` chama `library_->updateTrack(info)` quando a
  janela está visível, então a linha troca de nome de arquivo para "Artista - Título" sem
  recarregar a lista.
- Tocar da biblioteca: `playFromLibrary()` adiciona a faixa à playlist e toca — a Biblioteca
  não é um player paralelo.

---

## D-090 — Indexação que sobrevive ao fechamento (fila em disco, guarda e playcount)

**Data:** 21/11/2026

- **A fila mora no banco**: `scan_queue(path TEXT PRIMARY KEY, added_at INTEGER)`. Os
  caminhos entram **antes** da leitura e saem na mesma transação em que a tag é gravada
  (`TagCache::store()` faz o `DELETE`). Um `kill` no meio perde no máximo o arquivo em
  leitura — não a lista inteira.
- **Flush no fim do lote**: `onMetadata()` chama `cache_->flush()` quando
  `scanner_->pending() == 0`, inclusive para arquivo ilegível (que sai da fila por
  `dropFromScanQueue`). Sem isso a baixa ficava na transação aberta e um kill a desfazia.
- **Retomada automática**: `resumePendingScan()` no fim do construtor lê a fila e a
  recoloca no scanner, somando em `metadataTotal_` para o contador já nascer certo.
- **Guarda de fechamento**: `closeEvent` pergunta quando há pendentes — **diálogo próprio**
  (`QDialog`), porque o `QMessageBox` fixa o layout no tamanho do texto e corta rótulos
  longos ("Fechar mesmo assim"); "Continuar lendo" é o botão padrão e o texto avisa que a
  indexação continua na próxima abertura. Esconder para a bandeja não pergunta.
- **Playcount**: incrementa 350 ms depois de começar a tocar, e só se ainda estiver
  tocando (o original usa o mesmo timer — `wa_subclass.cpp`, `SetTimer(..., 350, ...)`).
  `lastplay` é gravado junto. Trocar de faixa antes disso não conta, igual ao Winamp.
- **Notas**: `rating INTEGER` de 0 a 5, com 0 = sem nota; a tela desenha as estrelas e o
  banco guarda só o inteiro. "Top Rated" segue o original: `rating >= 3`.
- **`dateadded`**: preenchido no `INSERT` e **preservado** no `ON CONFLICT DO UPDATE`, então
  reindexar não move a faixa para o topo de "Adicionados recentemente".

## D-091 — Biblioteca com a árvore de visões do ML

O Media Library original é uma árvore de **consultas** sobre o banco (Most Played
`playcount > 0`, Recently Added `dateadded > [3 days ago]`, Recently Modified
`lastupd > [3 days ago]`, Recently Played `lastplay > [2 weeks ago]`, Never Played
`playcount = 0`, Top Rated `rating >= 3` — `Src/Plugins/Library/ml_local/queries.cpp`).
Copiamos as consultas, não a tela: `TagCache::queryLibrary(view, filter, days)` devolve as
linhas já ordenadas por visão, e a janela só desenha.

- **Janela** 1120×620, `Qt::Tool`: árvore à esquerda (220 px) com as oito visões, busca no
  topo com debounce de 250 ms, tabela de oito colunas e rodapé com resumo
  ("135 faixa(s) — 8h 30min — 1177 MB") e ações Tocar/Enfileirar.
- **Rótulos curtos na árvore** ("Adicionadas (3 dias)"): os nomes do original não cabem em
  220 px e o parêntese diz a janela de tempo, que é a informação que o nome longo carrega.
- **Ordenação numérica**: `NumericItem` compara `Qt::UserRole`, senão a duração ordenaria
  como texto ("10:02" antes de "3:05") e as estrelas por quantidade de caracteres.
- **Nota por clique** na coluna Nota: a estrela sai da posição do clique (largura/5), clicar
  na nota atual limpa; o banco guarda o inteiro, a tela guarda as estrelas.
- **Recarga no fim do lote**: enquanto o scanner trabalha, a tabela **não** recarrega a cada
  tag (as linhas pulariam); recarrega quando `scanner_->pending() == 0`.
- A consulta é sobre o banco inteiro e a janela filtra pelas raízes: um arquivo tocado da
  playlist entra no cache, mas só aparece na Biblioteca se estiver sob uma pasta indexada.

## D-092 — Coluna de estado com quatro botões (sorteio, repetir, ML, PL)

A coluna à direita passou a ter quatro botões, na ordem do original: **em cima os modos de
reprodução** (sorteio, repetir) e **embaixo as janelas** (ML, PL). O PL fica por último
porque é o único que cresce para baixo — o botão encosta na borda de onde a expansão sai.

- A coluna **desce pela faixa do transporte**, como no Winamp: quatro círculos de 28 px com
  6 de respiro pedem 130 px, mais que a altura do display (154 com a faixa do transporte,
  não caberia só ali). Por isso a linha do topo deixou de ser "display + coluna" e virou um
  bloco `display + transporte` com a coluna ao lado.
- A margem direita de 50 px da faixa de transporte saiu: quem reserva o espaço agora é o
  próprio layout, e a barra de volume termina junto com a barra de posição.
- **ML abre a Biblioteca** (`Alt+L`) e esconde se já estiver visível; ele não pinta estado
  "aberto" como o PL, porque a Biblioteca é janela própria, não um modo do player.
- **Bug de tamanho consertado de passagem**: a altura compacta era aceita até 1200 px no
  INI, então uma sessão com a playlist esticada reabria a janela com um vão enorme (1008 px
  gravados). Agora o valor é limitado à altura natural do bloco compacto, e o painel
  integrado tem altura fixa (`kPlaylistHeight` = 300) — abrir a lista soma exatamente isso.

## D-093 — Quem absorve o espaço vertical da janela

A coluna de quatro botões obrigou a linha de cima a virar um bloco `display + transporte`,
e isso expôs uma pergunta que antes não aparecia: quando a janela é esticada, quem fica com
a altura extra?

- **Display com altura fixa** (`QSizePolicy::Fixed` na vertical). Enquanto ele era elástico,
  esticar a janela abria um vão em cima e embaixo do painel e empurrava o transporte para o
  meio da janela.
- **Playlist absorve**: `mainLayout_->addWidget(playlistPanel_, 1)`. Com a lista aberta,
  aumentar a janela só aumenta a lista — nada de espaço morto.
- **Sem a lista, a janela não cresce**: `resizeEvent` devolve `height()` para
  `compactHeight_` quando a playlist está fechada. É o comportamento do Winamp, cuja janela
  principal é de tamanho fixo; e evita que um arrasto na borda deixe um vão embaixo do
  transporte sem nada para preencher.
- A altura compacta gravada no INI é limitada à altura natural do bloco
  (`sizeHint().height() + 8`); antes aceitava até 1200 px e uma sessão esticada reabria a
  janela com 1008 px de vão (o mesmo problema, visto pela porta do estado salvo).

## D-094 — Posição de janela no Wayland: a opção XWayland

O protocolo `xdg_toplevel` **não tem pedido de posição**: o compositor decide onde a janela
abre, e `QWindow::setPosition`/`move()` não têm efeito em janela de topo. O atraso que
resolveu o `set_parent` da playlist externa não muda isso — ele só adiou o mapeamento para o
pai já estar mapeado, o que é sobre subordinação, não sobre geometria.

- **O padrão continua Wayland nativo**, com a playlist integrada (a posição nem entra na
  conversa, é a mesma janela).
- **Preferências ▸ Geral ▸ "Guardar a posição das janelas (usa XWayland)"** liga o único
  backend em que o cliente posiciona a si mesmo. O `main()` lê a chave **antes do
  `QApplication`** (`qputenv("QT_QPA_PLATFORM", "xcb")`), porque é o plugin de plataforma que
  a consome na construção; a troca pede reinício, como a do idioma.
- Com a opção ligada, a janela externa da playlist e a Biblioteca salvam e restauram
  geometria (`window/playlistGeometry`, `window/libraryGeometry`); com ela desligada, só o
  tamanho é guardado — o compositor escolhe o lugar.
- Medido: Wayland nativo reabre a playlist em `1060,304` (escolha do KWin) ignorando o
  `320,210` salvo; em XWayland reabre em `320,210`, e a Biblioteca em `120,90`.
- O `--socket=x11` já estava nas `finish-args`, então isso não muda empacotamento.
- **Áudio saiu da árvore** da Biblioteca: não há outro tipo de mídia na interface, então a
  visão só repetia "todas as faixas". O enum `LibraryView::Audio` fica (é a consulta base),
  mas sem item na árvore.
- **Altura da playlist é lembrada de novo**: `window/panelHeight` volta a ser lido, agora com
  piso `kPlaylistHeight` (300) e teto 900 — esticar a janela com a lista aberta vale para a
  próxima sessão, sem reabrir o vão que a D-093 fechou (a altura compacta continua limitada
  ao bloco natural).

## D-095 — Quando a geometria é gravada (por que "não funcionava")

A opção XWayland existia, mas a posição **nunca era gravada** na maioria dos caminhos: só o
`closeEvent` chamava `saveSettings()`. Quem fechava pela bandeja (`closeToTray`) ou perdia o
app num kill reabria com a geometria antiga — ou com nenhuma, no primeiro teste depois de
ligar a opção, e aí o compositor centralizava as duas janelas.

- **Gravação por movimento**: `moveEvent` da janela principal e um `eventFilter` em
  `QEvent::Move` da playlist externa e da Biblioteca agendam `saveSettings()` 700 ms depois
  do último movimento (`scheduleSettingsSave`). Assim a posição sobrevive a kill e a queda,
  não só a um fechamento limpo.
- **Fechar para a bandeja grava antes de esconder**: `saveSettings()` no ramo do
  `closeToTray` do `closeEvent`. Esconder é o "terminei por agora" de quem usa o agente.
- Condições para gravar continuam: `windowPositionSupported()` (backend X11/XWayland) e
  janela não maximizada/nem em tela cheia. O tamanho é gravado em qualquer plataforma.
- **Medido**: mover para `300,200`, `flatpak kill` e reabrir → `300,200`; playlist em
  `420,300` idem; `restoreGeometry` aplica `300,228` no widget (o X reporta o quadro em
  `300,200`, que é o que o usuário vê).
- Escape de diagnóstico: `AMPLIA_DEBUG_GEOM=1` loga `save: gravando posição …` e
  `restore: geometria salva aplicada em …`; `AMPLIA_TEST_HIDE=1` fecha pelo caminho normal.

## D-096 — Coluna centrada no display, atraso só na janela externa

- **Coluna de estado centralizada**: os quatro botões ficam ao lado do display e centrados
  nele (`AlignVCenter`), não mais descendo pela faixa do transporte. Com 28 px de botão e 4
  de respiro o bloco dá 124 px e cabe nos 154 do display; o transporte continua ocupando a
  largura inteira logo abaixo.
- **Atraso de abertura só quando serve**: os 200 ms existem para o KWin receber o
  `xdg_toplevel.set_parent` da janela **externa** (que só é enviado com a principal já
  mapeada). Com a playlist integrada não há janela para subordinar, e em X11 o parentesco
  não depende do mapeamento — então o atraso passou a valer só para "externa + Wayland".
- **Trocar de modo em tempo de execução** agora funciona nos dois sentidos: ao ir para
  externa no Wayland, a janela é mostrada um ciclo depois (`QTimer::singleShot(200, …)`) com
  o mesmo cuidado da abertura inicial; ao voltar para integrada, o painel é reparentado ao
  widget central e entra no layout com stretch 1. Antes, a troca em execução deixava a
  janela externa saindo sem `set_parent` (e o painel parecia não voltar).
- **Nomes padronizados**: "Janela integrada" e "Janela externa" no combo de Preferências, com
  a dica reescrita (o que cada modo faz, sem falar em "própria"/"combinada").
- **Texto do play**: "Reproduzir com a faixa tocando volta ao início" virou "O botão
  Reproduzir recomeça a faixa do zero" — o sujeito agora é o botão, não a ação ambígua.
- Verificação: alternância por `AMPLIA_TEST_MODE=externa|integrada` (escape de depuração),
  log `teste modo=… externa_visivel=… pai_do_painel=…`; captura da janela compacta com a
  coluna centrada (`/home/cassio/sideD.png`).

## D-097 — Troca de backend exige processo novo (e o que travava a janela)

- **A opção XWayland não podia ser desligada** porque o "Reiniciar agora" chamava o mesmo
  `restartHandler_` do idioma, que **recria a janela no mesmo processo**. Plataforma é
  escolhida na construção do `QApplication`, então nada mudava: o app continuava em xcb e a
  impressão era "não desmarca". Agora existe `restartWithPlatformChange()`: limpa
  `QT_QPA_PLATFORM` (senão o filho herda xcb), inicia um processo novo (`/bin/sh -c 'sleep 1;
  exec "$0"'`) e encerra o atual — o servidor de instância única já morreu, então o filho
  vira a instância.
- **A janela não encolhia** porque `setPlaylistVisible(false)` deixava `setMaximumHeight`
  preso em `compactHeight_` e o mínimo podia ficar em `compactHeight_ + 160` (vindo do modo
  integrado com lista aberta). A troca para janela externa acontece sem passar por esse
  ramo, então a janela ficava grande com vão morto e sem poder diminuir. Agora os limites
  são recalculados em **todo** `setPlaylistVisible` (`mín = compacto` ou `compacto + 160`,
  `máx = livre`) e o modo externo sempre devolve a principal ao tamanho compacto.
- **"Sempre no topo" voltava ligado** porque o save podia rodar antes de o menu refletir o
  estado; `saveSettings()` passou a gravar `alwaysOnTopAction_->isChecked()` (fonte da
  verdade na interface). Verificado com `AMPLIA_TEST_TOGGLE_TOP=1`: `true → trigger → false`,
  e `false` depois de fechar.
- Escapes de teste novos: `AMPLIA_TEST_TOGGLE_TOP`, `AMPLIA_TEST_MODE=externa|integrada`,
  `AMPLIA_TEST_XWAYLAND_OFF` (grava `false` e reinicia de verdade).
- Verificação da troca de backend: log mostra `plataforma xcb` na sessão antiga e
  `plataforma wayland` na nova, com `xwaylandPosition=false` no INI.

## D-098 — Piso da janela integrada: o dobro do player compacto

Ao voltar da janela externa para a integrada, a altura ia para `compacto + painel` e, alguns
milissegundos depois, um `resize` de 582 → 282 chegava **de fora do layout** (a troca de dono
do painel) e espremia display e transporte um sobre o outro. `setMinimumHeight` sozinho não
segurava: o pedido não vem do layout, então Qt o aplica.

- **Regra** (decisão do usuário): com a playlist **integrada e aberta**, o piso é **2× o
  player compacto** (564 px com o compacto de 282) — garante display + transporte inteiros e
  uma faixa de lista utilizável. Fechada, ou em janela externa, o piso volta ao compacto.
- **Reasserção no `resizeEvent`**: se a altura cair abaixo do piso com a lista aberta, a
  janela volta para `max(piso, compacto + altura da lista)`. É a única forma de segurar um
  pedido que não passa pelo layout.
- **Lembrar o que foi esticado**: quando o usuário aumenta a janela de propósito, a altura
  extra vai para `integratedHeight_` (clamp 160–900) e é gravada em `window/panelHeight`.
- O máximo **nunca** é fixado (`QWIDGETSIZE_MAX`): era o que impedia diminuir o reprodutor
  depois de fechar a lista (D-097).
- Medido: externa → integrada reaplica 564 e depois 582, com `piso: 282 < 564, voltando para
  582` no log; integrada → externa volta a 282 (`min=282`).
- Escape: `AMPLIA_DEBUG_WINDOWS=1` loga `resize:`, `piso:` e os estados de `setPlaylistVisible`.

## D-099 — "Reiniciar agora" reinicia de verdade: `execv`, não processo destacado

Ligar a posição em XWayland exige um processo novo: o backend é escolhido quando o
`QApplication` é construído, então recriar a janela no mesmo processo não muda nada (D-097).

O caminho anterior disparava um processo **destacado** (`/bin/sh -c 'sleep 1; exec …'`). Dentro
do Flatpak isso não sobrevive: quando a instância sai, o `bwrap` derruba o que sobrou, então o
filho morria junto — na prática, escolher "Reiniciar agora" fechava o app e nada voltava, e a
preferência parecia não funcionar.

- **Agora o restart é `execv`**: mesmo PID e mesmo sandbox, a imagem do processo é trocada
  pelo mesmo binário. `main()` roda de novo, lê a INI e escolhe o backend.
- Antes do `execv`: `saveSettings()` (geometria e modo já gravados) e
  `qunsetenv("QT_QPA_PLATFORM")` — sem isso o filho herdaria `xcb` e desligar a opção não
  teria efeito.
- Se o `execv` falhar, cai no caminho antigo de processo destacado (melhor que ficar sem
  janela) e registra o `strerror`.
- Os escapes de teste (`AMPLIA_TEST_XWAYLAND_ON/OFF`) ficaram **idempotentes**: depois do
  `execv` o ambiente é herdado, então eles só reiniciam quando o valor realmente muda —
  antes entravam em laço de reinício.
- Medido: ligando, `plataforma wayland` → `plataforma xcb` (uma única transição, uma
  instância); desligando, `xcb` → `wayland`. Geometria sobrevive a `flatpak kill`:
  `save: gravando posição 340,400` e, na volta, `restore: geometria salva aplicada em
  340,428` com o X reportando `340,400` (28 px do quadro).

## D-100 — A posição "voltava para o centro" mesmo com XWayland

Dois defeitos somados, nenhum na preferência:

1. **O compacto vinha da geometria restaurada.** O `loadSettings()` fazia
   `compactHeight_ = alturaRestaurada`. Uma sessão com a playlist aberta gravava 1010 px,
   então a sessão seguinte abria a janela **mais alta que a tela**; o gerenciador de janelas
   a empurrava para `y = 0` e parecia que a posição tinha sido esquecida. Agora o compacto
   vem de `window/compactHeight`, limitado ao bloco natural (282), e a janela é
   redimensionada para ele quando a lista está fechada.
2. **Correção de posição com `move()` misturava quadro e cliente.** O `restoreGeometry` já
   aplica a posição; a "correção" extra reaplicava o `y` com `move()`, que posiciona o
   quadro, e cada sessão ganhava/perdia um título de janela (28 px) — deriva de 28 px por
   abertura. A correção saiu: fica só o `restoreGeometry`, e `window/posX`/`posY` são
   gravados como registro para depuração.

Medido em três aberturas seguidas, com a lista fechada e com ela aberta: `420,260`
estável nas duas, `507x282` (cliente) fechada e `507x582` aberta.

## D-101 — Largura mínima e a primeira abertura depois de trocar de backend

- **Largura mínima = largura natural do bloco** (`max(480, sizeHint().width())`, na prática
  514 com o quadro). Antes o mínimo era 400 px e, ao espremer, display/transporte/coluna se
  sobrepunham. Como o player é de largura fixa (display 453 + coluna 46 + margens), o mínimo
  acompanha o natural em vez de tentar reflow.
- **Troca de backend confirmada na tela**: `restartWithPlatformChange()` marca
  `AMPLIA_BACKEND_SWITCHED`; a sessão nova mostra na barra de status "Posição das janelas
  ativa — arraste o player para o lugar" (ou "Modo Wayland: a posição é decidida pelo
  sistema") e, 1,5 s depois, agenda um save. Assim a **primeira** abertura em XWayland já
  registra a posição onde a janela apareceu, em vez de parecer que a opção não pegou e exigir
  uma segunda passada em Preferências.
- **(0,0) não é posição**: o Qt reporta 0,0 antes de o gerenciador posicionar; `saveSettings`
  ignora esse par para não abrir no canto na sessão seguinte.

## D-102 — "OK" só quando há mudança; desligar a posição apaga o que estava guardado

- **Preferências sem alteração**: o diálogo fotografa os valores ao abrir
  (`captureInitial()`) e reavalia a cada mudança de checkbox, slider, combo ou campo de texto
  (`updateOkState()`). O **OK fica visível e apagado** enquanto nada mudou — antes um clique
  sem alteração ainda disparava o aviso de reinício.
- **Desligar a posição esquecia o arquivo**: `persistXwaylandChoice(false)` remove
  `window/geometry`, `window/playlistGeometry`, `window/libraryGeometry`, `window/posX` e
  `window/posY`. Sem isso a geometria antiga ficava no INI e voltava a valer assim que o
  XWayland fosse reativado — no modo externo (janela desacoplada) dava a impressão de que
  desligar a opção não fazia efeito.
- **Escape novo `AMPLIA_TEST_XWAYLAND_DIALOG=0|1`**: percorre o mesmo caminho do diálogo
  (grava/ limpa + reinicia), para testar ligar e desligar de ponta a ponta sem clique.

## D-103 — Diário de geometria e o ajuste ao mínimo antes de mostrar

Não consegui reproduzir "abre no centro" nesta máquina: com `xcb`, os dois modos (integrada
e externa) voltam para a posição movida, em vários ciclos e tanto com `flatpak kill` quanto
com fechar pela janela. Como o sintoma depende do ambiente, o app passou a **registrar** o
que decide, num arquivo pequeno (`AppDataLocation/geometry.log`, teto de 64 KB):

```
abrir: plataforma=xcb pref=1
load: plataforma=xcb salva=66 bytes
pos: após mostrar 280,198 (plataforma xcb)
saveSettings: plataforma=xcb posiçãoSuportada=1 maximizada=0
save: cliente=280,170 quadro=280,170 tamanho=514x282
pos: após 2s 280,170 tamanho 514x282
close: plataforma=xcb banda=0 saindo=0
```

Se `abrir:` vier com `plataforma=wayland` e `pref=1`, o reinício não trocou o backend; se
`pos: após 2s` diferir do `save:` anterior, quem moveu a janela foi o gerenciador.

Junto: **ajuste ao mínimo antes de mostrar** — uma geometria salva por uma versão anterior
(507 px) era menor que o novo mínimo (514 px), então a janela crescia no `showEvent` e o
gerenciador podia reposicioná-la; agora o `resize` ao mínimo acontece ainda no
`loadSettings`, mantendo o canto.

## D-104 — Desligar a posição precisa apagar a geometria *depois* do save do restart

O caminho "abrir → desmarcar Guardar a posição → Reiniciar agora → abrir" parecia não
funcionar: a janela voltava ao mesmo lugar. Eram dois problemas:

- O `persistXwaylandChoice(false)` removia `window/geometry`, `window/playlistGeometry`,
  `window/libraryGeometry`, `window/posX` e `window/posY`, mas o `restartWithPlatformChange()`
  chamava `saveSettings()` **logo depois** — e o processo ainda era xcb, então a geometria
  era regravada na mesma sessão. Resultado: voltar a ligar a opção ressuscitava a posição
  antiga, e no modo externo parecia que desligar não tinha efeito. Agora existe a marca
  `forgetGeometry_`, ligada em `persistXwaylandChoice(false)` e desligada ao fim do save do
  restart: enquanto ela está ativa, `saveSettings()` não grava posição nem geometria.
- O escape de teste `AMPLIA_TEST_XWAYLAND_DIALOG` era herdado pelo `execv` e rodava de novo a
  cada sessão quando o valor pedido já era o estado atual, causando laço de reinícios. Passou
  a comparar com a preferência gravada e a fazer `qunsetenv` antes de reiniciar.

Com a correção, o fluxo de desligar deixa o INI com **zero** chaves de geometria e a sessão
seguinte reporta `load: plataforma=wayland salva=0 bytes` — não há nada para restaurar. O
lugar onde a janela aparece depois disso é escolha do compositor, e no KWin o padrão para uma
janela nova é o centro da tela (`1023,363` nesta máquina), que é justamente onde estava a
posição salva nos testes — o que fazia a mudança parecer inócua.

## D-105 — INI com seções repetidas "engolia" a preferência

O sintoma foi "desmarco Guardar a posição, reinicio, e volta marcado". A causa não estava no
código de gravação: o `amplia.ini` tinha **duas** seções `[%General]`. O `QSettings` lê esse
arquivo em ordem e, com seção repetida, passa a devolver valor errado para chaves que
deveriam estar em outra seção — inclusive `window/xwaylandPosition`, que continuava lendo
`true` depois de gravada `false`. Como o app também salvava nesse arquivo, o defeito se
retroalimentava.

- `wamp::ui::sanitizeSettingsFile()` roda no `main()`, **antes** de qualquer leitura
  (`QT_QPA_PLATFORM` inclusive): se encontra seção repetida, copia o arquivo para
  `amplia.ini.bak`, lê todas as chaves com `QSettings` e regrava o INI limpo. Log:
  `amplia: INI tinha secoes repetidas; regravado limpo (N chaves, copia em …)`.
- O aviso de idioma ficou chato de disparar: comparar `chosen` com a string crua fazia
  "sistema" (padrão do combo) parecer mudança quando a chave não existia. Agora a comparação
  é com o valor efetivo — chave vazia equivale a `sistema`.
- E a escolha de posição é **gravada antes** do bloco do idioma: se o usuário escolhesse
  reiniciar por causa do idioma, o `return` daquele trecho pulava a troca de backend.

## D-106 — P0 da auditoria externa: três corridas e um bug de busca

Uma auditoria externa apontou, e a leitura do código confirmou, quatro defeitos baratos de
corrigir e caros de conviver:

- **`prebuffered` era `bool` compartilhado**: a thread de controle escrevia (`player_engine.cpp:238`)
  e a UI lia/escrevia nos comandos (play, stop, seek) sem sincronização. Virou
  `std::atomic<bool>` — o valor é só "o áudio já foi liberado", então um atômico basta e
  não custa nada no caminho de áudio.
- **`Equalizer::reset()` mexia no estado dos filtros pela thread da UI** enquanto
  `process()` rodava na thread de controle. Agora `reset()` apenas levanta
  `resetRequested_` (atômico) e o `process()` atende no início do bloco: quem zera o estado
  é sempre a thread que o usa.
- **Limitador decaía por amostra de canal**: em estéreo o `*= limiterDecay_` rodava duas
  vezes por quadro, soltando o pico na metade do tempo nominal. A queda passou para o fim
  do quadro.
- **Busca com `%` e `_`**: o texto era escapado com `\`, mas o `LIKE` não tinha cláusula
  `ESCAPE`, então o SQLite tratava a barra como literal e a busca por esses caracteres não
  achava nada. Medido num banco de teste: `LIKE '%\%%'` = 0 linhas; com `ESCAPE '\'` = 1.
- **Cabeçalhos de licença**: `theme.h`, `theme.cpp`, `theme_editor.h` e `theme_editor.cpp`
  diziam "Projeto privado (ver LICENSE na raiz do Amplia)" e apontavam para um arquivo que não
  existe (é `COPYING`). Passaram para "GPL-3.0-or-later; ver COPYING", coerente com o repo
  público.

## D-107 — O I/O do decoder sai do mutex de estado

O `decoder->read()` rodava segurando o `mutex` do engine. Num arquivo local isso é
imperceptível; num NAS com a rede travada, a leitura demora e **qualquer** comando de UI —
play, pause, volume, consulta de estado — ficava esperando o mesmo mutex. O sintoma que o
usuário via era "o player congela ao apertar pause".

- O `decoder` ganhou um mutex próprio (`decoderMutex`), separado do mutex de estado: a
  thread de controle o segura **só** durante `read()`, e a UI nunca fica presa atrás de I/O
  para mudar o estado de reprodução.
- Quem abre, posiciona ou troca o decoder (`load`, `seek`, `stop`, o restart de EOF do
  `play`) passa a adquirir o `decoderMutex` em volta da operação de arquivo.
- Ordem de aquisição é sempre **estado → decoder**, nunca o contrário; é o que evita
  deadlock entre a UI e a thread de controle.
- **Residual conhecido**: `seek` e `load` ainda esperam uma leitura em andamento terminar —
  é aceitável (o usuário pediu troca de posição/faixa) e bem diferente de travar o
  play/pause. A solução completa é o decoder pertencer à thread de controle, com fila de
  comandos; fica registrada como evolução, não como pendência desta fatia.

## D-108 — Remover da biblioteca, limpar e o Ctrl+A que não era da lista

A Biblioteca ganhou as ações que faltavam para ser usável com o acervo grande, e o
comportamento de "remover" foi escolhido para não brigar com a varredura.

- **Remover = marcar como ignorada**: `TagCache::forgetTracks(paths)` apaga a linha de
  `tracks` e grava o caminho em `ignored (path, ignored_at)` na mesma transação. A varredura
  consulta `ignoredPaths()` e **pula** o arquivo — sem isso a faixa voltava no próximo
  "Atualizar" e parecia que a remoção não funcionou. O arquivo no disco não é tocado.
- **Limpar biblioteca** (`TagCache::clearLibrary`) apaga `tracks`, `roots`, `scan_queue` e
  `ignored`, ou seja, volta ao estado de primeira execução.
- As duas funções chamam `flush()` antes de abrir transação: a gravação de metadados mantém
  uma transação aberta por lote, e o `BEGIN` aninhado falhava com "cannot start a
  transaction within a transaction" (o teste do `ui_smoke` pegou isso).
- **Três confirmações** (`src/ui/confirm_dialog.cpp`, `confirmDestructive`): a primeira com
  botão padrão "Continuar" (Enter resolve), a segunda **1,5× maior e sem botão padrão** (Enter
  não faz nada; é preciso tabular até o botão) e a terceira **1,25×**, sem padrão e com o
  botão de prosseguir **desabilitado por 700 ms**. Escape cancela em qualquer camada. A ideia
  é que o "clicar duas vezes rápido" ou "Enter, Enter" não destrua nada.
- **Ctrl+A e Delete dentro da Biblioteca**: `LibraryWindow::eventFilter` trata `Ctrl+A`
  (selecionar tudo) e `Delete` (remover seleção) na tabela. O `Ctrl+A` estava preso ao
  "Sempre no topo" da janela principal — atalho que o usuário pediu para remover, porque
  isso é função do gerenciador de janelas (Wayland/KWin), não do player.
- Botões no rodapé: **Remover** (habilita com seleção), **Limpar biblioteca…**, além de
  Adicionar pasta…/Atualizar.
- Verificação: `ui_smoke` cobre o banco (remover tira a linha, grava o marcador; limpar apaga
  faixas e marcadores). O fluxo das três janelas é modal e depende de interação — fica para
  conferência manual, porque a sessão de teste não consegue injetar teclado (o KDE pede
  autorização de "controle remoto" para o xdotool).

## D-109 — Release Candidate 1 publicada como Flatpak

O marco de "primeira build instalável" foi fechado em `v0.1.0-rc1`: README com a versão e o
estado, tag anotada, e o binário publicado em Releases.

- **Pacote**: `flatpak build-export --arch=x86_64 <repo> <builddir> master` (o ramo é o
  terceiro argumento — passar o app-id ali cria um ramo com esse nome e o `build-bundle`
  depois não acha `master`) e `flatpak build-bundle --runtime-repo=https://flathub.org/repo/flathub.flatpakrepo`.
  O `--runtime-repo` é o que faz o `flatpak install` buscar o `org.kde.Platform//6.10` sozinho.
- **Validação**: instalar o `.flatpak` com `flatpak install --user --reinstall` antes de
  publicar; é o teste que pega manifesto incompleto.
- **Release**: criada como *pre-release* (`prerelease: true`) porque a F3 ainda não está
  completa (falta incremental, filtros e capa). O asset tem ~21 MB.
- O que fica de fora do escopo declarado: skins `.wsz`, plugins `.so`, auto-tag e análise
  local (próximas etapas).

## D-110 — Análise local preguiçosa de BPM e tonalidade

A análise roda **só no que toca**, aproveitando o bloco que o decode já entregou — nada de
varrer a biblioteca nem abrir arquivo duas vezes.

- **Onde**: `TrackAnalyzer` (`src/core/include/wamp/track_analysis.h`) recebe o mesmo PCM do
  visualizador na thread de controle; o custo por bloco é uma soma e uma média.
- **BPM**: envelope de energia em hops de ~10 ms e autocorrelação das diferenças positivas
  (ataques) para 60–200 BPM, acumulada num histograma a cada ~0,5 s. O pico passa por média
  ponderada da vizinhança (o bin de 0,5 BPM oscila entre janelas).
- **Tonalidade**: croma por FFT de **8192 amostras** — com 1024 os harmônicos caíam em
  classes erradas e Lá maior saía como outra tonalidade (o teste de fumaça pegou). Correlação
  com os perfis de Krumhansl–Kessler, 12 rotações × maior/menor.
- **Fonte única de FFT**: `src/core/include/wamp/dsp_fft.h`; o visualizador passou a incluir a
  mesma função em vez de manter a cópia local.
- **Quando grava**: um timer de 20 s na janela principal olha a análise da faixa corrente e,
  se houver ≥ 12 s de áudio, grava `bpm`, `key_pc`, `key_major` e `analyzed = 1` em `tracks`.
  Um caminho já gravado nesta sessão não é regravado (repeat não conta de novo).
- **Progresso**: o rodapé da Biblioteca mostra `— N analisada(s) (Xh Ymin)` a partir de
  `analysisStats()` (contagem e soma de `duration_ms` das faixas analisadas).
- Verificação no `amplia-smoke`: clique sintético de 120 BPM sai 116–124 e um acorde de Lá
  maior é identificado como Lá maior; em uso real, uma faixa tocada 30 s gravou `117.0` e
  `key_pc = 7 (Sol), maior`.
- Fora desta fatia: colunas de BPM/tonalidade na tabela e filtros por elas (dependem dos
  filtros combinados).

## D-111 — Análise local visível no Alt+3, só leitura

O Alt+3 já tem um campo **BPM**, que é a tag `TBPM` — editável e gravada no arquivo. A
estimativa da análise é outra coisa: vem do banco, é medida enquanto a faixa toca e **não
vai para as tags**. Por isso o grupo novo fica separado, abaixo do Replay Gain:

- **BPM calculado** e **Tom analisado** (`Lá menor (8A)`), este com o código Camelot entre
  parênteses, que é a notação usada em playlist.
- Legenda "estimado ao tocar — não é gravado nas tags" dentro do grupo, para não sugerir que
  o OK do diálogo salva aquele número.
- Sem análise: `—`. O grupo aparece sempre; esconder faria parecer que a faixa "não tem
  análise" por erro.
- Fonte: `TagCache::analysisFor(path, &bpm, &keyPc, &keyMajor, &valid)`, consultado ao abrir a
  janela em `MainWindow::showFileInfo()`.
- Precedência combinada com o usuário: **tag vence** para o número que vale (`TBPM` quando
  existe); a estimativa é o que aparece neste grupo. Divergência acima de 8 BPM será
  mostrada quando a leitura de `TKEY` entrar.
- `tools/preview.cpp --fileinfo` passou a renderizar o diálogo com valores de amostra (o alvo
  ganhou `src/ui/file_info_dialog.cpp` e `amplia-tags`), para conferir o desenho sem arquivo.

## D-112 — Biblioteca com menu "Opções" e sempre-no-topo fora do app

Duas correções de desenho que vieram do uso:

- **Menus em vez de botões no rodapé da Biblioteca**: *Adicionar pasta…*, *Atualizar*,
  *Remover selecionadas* (Delete) e *Limpar biblioteca…* passaram para um `QMenuBar` com o
  menu **Opções**, como a janela principal. O rodapé ficou com o resumo e as ações de uso
  imediato (Tocar, Enfileirar). Botão de manutenção no rodapé parecia convite para clicar,
  além de competir por largura com o resumo da coleção.
- **"Sempre no topo" saiu do Amplia**: manter a janela acima é regra do gerenciador de
  janelas (KWin), não do player. Havia dois donos para o mesmo estado — o menu do app e o
  menu do compositor — e o app reaplicava o valor salvo na abertura, desfazendo qualquer
  ajuste feito no KWin. Some o item de menu, a chave `window/alwaysOnTop` e a reaplicação no
  `loadSettings`. Usar o menu do título (Manter acima) ou uma regra de janela do KWin.
- **Varredura da biblioteca sem a janela aberta**: `rescanLibrary()` exigia `library_`
  existir e por isso "não varria nada" quando chamada pela linha de comando ou por um
  atalho sem a Biblioteca aberta; agora relê as raízes do banco e só atualiza a interface
  se ela estiver aberta.

## D-113 — ETA da indexação, painel dinâmico, memória da Biblioteca e ✔ desenhado

- **ETA**: a barra de status mostra `Lendo metadados… 330/1500 — faltam 1 min — não feche`.
  A taxa é uma média móvel exponencial (0,7/0,3) de faixas por segundo, porque a rede
  oscila e a média de tudo deixaria o número preso numa fase lenta. **Sem ETA nos primeiros
  25 s** — nessa janela a taxa ainda está subindo.
- **"Composições dinâmicas"** virou o segundo nó da árvore da Biblioteca. Ele não lista
  faixas: mostra o painel `Analisando suas músicas`, com `x de y analisadas (%)`, o tempo de
  música analisado, a barra e o que falta (`Faltam N faixa(s) analisada(s) para liberar a
  Rádio local`). O mínimo combinado é **40 faixas**; a filha "Rádio local" nasce quando ele
  for atingido. A busca e a tabela somem nesse nó (não se aplicam).
- **`library/reopen`** (Preferências ▸ Geral ▸ **"Lembrar estado da Biblioteca ao iniciar"**):
  se estava aberta ao fechar, reabre na próxima abertura. Fica em Preferências porque é
  comportamento, não ação sobre a seleção.
- **✔ desenhado**: `src/ui/check_style.h/.cpp` (`CheckStyle : QProxyStyle`) pinta
  `PE_IndicatorCheckBox` e `PE_IndicatorRadioButton` com as cores do tema — caixa com borda,
  fundo `accent` quando marcada e ✔ escuro (`readableTextOn`), 45% de opacidade desabilitado.
  Detalhe que custou uma rodada: **o QSS não pode declarar `QCheckBox::indicator`** — com
  qualquer regra ali o `QStyleSheetStyle` assume o desenho do subcontrole e o proxy nunca é
  chamado (a marca aparecia solta, sem caixa). O estilo também foi instalado no
  `amplia-ui-preview`, senão as capturas mostravam o indicador nativo do Fusion.
- Verificação: ETA medido numa reindexação de 1.500 faixas (`330/1500 — faltam 1 min`);
  painel com `0 de 7650 analisadas (0%)` e a dica dos 40; ✔ conferido nas Preferências com o
  tema grafite (fundo âmbar, marca escura).

## D-114 — Rodapé da Biblioteca: dias e GB

- **Tempo** continua em horas/minutos, com os dias entre parênteses quando passa de 24 h:
  `515h 42min (21 dias e 11h)`. Fora dos parênteses fica o número exato (horas), porque é
  dele que se precisa ao comparar coleções; os dias dão a escala.
- **Tamanho** troca de unidade acima de 1 GB (`63 GB` em vez de `64531 MB`), com uma casa
  decimal abaixo de 10 GB. Formatação por `QLocale()` para usar a vírgula decimal do idioma.

## D-115 — "BPM percebido" e "Tom percebido"

A medição do app não é o BPM notado da partitura: é o **tactus** — o nível de pulso que uma
pessoa bate o pé ouvindo. Numa faixa de 150 BPM com metade das batidas preenchidas na
introdução, o que se percebe ali é ~75; numa seção em tercina o pulso parece outro sem que o
tempo tenha mudado. Chamar aquilo de "BPM calculado" sugeria precisão que o método não tem.

- Rótulos: **"BPM percebido"** e **"Tom percebido"** no grupo *Análise local* do Alt+3; a
  legenda "estimado ao tocar — não é gravado nas tags" continua.
- O campo **BPM** em *Metadados* segue sendo a tag `TBPM` — valor do arquivo, gravável.
- Banco: `bpm` = tag; `bpm_perceived`, `bpm_confidence` (0–100) e `bpm_candidates`
  (`"150:0.62,75:0.28"`) entram junto da revisão do estimador.
- Listas por energia/clima usam o percebido; grid de DJ usa a tag. Os dois convivem, com
  nomes distintos, em vez de um sobrescrever o outro.

## D-116 — Rádio local: pontuação por tags, estação e eventos de contexto

A primeira rádio não depende de aprendizado: ela usa o que já existe no banco.

- **Pontuação** (`src/library/src/radio.cpp`): artista 0,30 · álbum 0,25 · gênero 0,10 ·
  ano 0,10 (decaimento de 12 anos) · BPM 0,15 com **dobra/metade** (razão normalizada para
  0,75–1,5) · tom 0,15 pela roda de Camelot (igual 1,0, relativo 0,7, vizinho ±1 0,6) ·
  nota 0,03 · ouvidas 0,02.
- **Pulos reduzem sem excluir**: `nota *= 0,55 + 0,45 × aceitação`, com aceitação de Laplace
  `(1 + fim) / (2 + fim + pulos)`. É o caso do disco agitado que tem uma faixa acústica: ela
  perde peso no contexto errado e volta no certo.
- **Diversidade**: no máximo um artista a cada 5 escolhas e uma "descoberta" (faixas com até
  3 execuções) a cada 7.
- **Sementes**: `radio_events(path, kind, ctx_bpm, ctx_key, ctx_genre, ctx_artist, ts)` —
  `kind` 0 = pulou, 1 = ouviu até o fim, 2 = removeu da fila (recusa explícita). O contador
  `skips` na faixa é o resumo; a tabela guarda o contexto de cada evento.
- **Estação enfileira**: *Biblioteca ▸ Opções ▸ Tocar estação local* (`Ctrl+Shift+R`) e o
  botão **"Tocar essa estação local"** no rodapé da Biblioteca geram 20 faixas e as
  **acrescentam** ao fim da playlist — a lista do usuário nunca é substituída.
- **Pulo** conta quando a faixa começou e saiu antes de 30 s por troca de faixa (Próxima,
  anterior, clique em outra); parar, terminar ou sair nos últimos segundos não contam.

## D-117 — A fila é uma entidade, não uma marca na playlist

A fila antiga marcava a linha da playlist com um número (`kQueueRole`). Isso não serve para o
que a fila virou: ela recebe itens de três origens diferentes, e um deles pode nem estar na
playlist.

- **Modelo**: `QueueEntry { path, origin, seed }` e uma lista só (`pathQueue_`), com
  `enqueuePaths(paths, origin, seed)` como único caminho de entrada. `origin` 0 = playlist,
  1 = biblioteca, 2 = rádio.
- **Interface**: bloco "Na fila (N)" abaixo da lista da playlist, com
  `posição · artista — título · ORIGEM · m:ss`, e botão `Fila (N) ⌄/⌃` ao lado de
  *Enfileirar* (desabilitado quando vazia). **Ctrl+Shift+Q** abre e fecha (Ctrl+Q é o
  `QKeySequence::Quit`). `ui/queueVisible` guarda se ficou aberto.
- **A marca numérica saiu** da playlist e do delegate: com a fila visível, o número na linha
  virou ruído — a ordem está no bloco.
- **Remoção é recusa**: apagar um item pela lista (Delete ou menu de contexto) grava
  `kind=2` em `radio_events` **só quando a origem é rádio**. Alt+clique e "remover da fila"
  na playlist são ação do usuário, não juízo sobre a escolha da estação.
- A estação enfileira e o painel abre sozinho, porque é ali que o usuário vê o que vem
  depois.

## D-118 — A fila sobrevive ao fechamento, em pausa

A fila era só memória: fechar o app com uma estação pela metade perdia as sugestões
pendentes (a playlist restaurava, o "o que vem depois" não). Agora ela vai para a INI.

- **Formato**: uma chave, `queue/items`, com JSON compacto de `[{path, origin, seed}]`.
  Uma chave por item (`queue/0/path`…) faria a INI crescer em pares desnecessários, e
  separador textual (`:`, `|`, tab) quebraria num caminho real — JSON é o único que aceita
  qualquer nome de arquivo sem escape próprio.
- **Escrita**: só quando `sessionRestored_` — a mesma regra da playlist. Aberto com
  arquivos na linha de comando, a fila em memória começou vazia e gravar isso apagaria a
  estação da sessão anterior. Fila vazia **remove** a chave: estação terminada não volta.
- **Leitura**: em `restoreSession_`, reconstrói `pathQueue_` com origem e semente e chama
  `refreshQueuePanel()`. A faixa atual é a mesma da playlist, que volta em pausa
  (`openPath(..., false)`); a fila só é reposta — **nada toca**. O painel abre depois,
  conforme `ui/queueVisible` (D-117).
- **A estação é a fila**: a semente vai em cada entrada, então restaurar a fila restaura a
  estação — inclusive `rejectQueuedItem` continua gravando `kind=2` com o contexto certo
  depois de um reinício.

## D-119 — A semente da Rádio local é uma mistura, e o nó dela mostra a prévia

A estação partia só da faixa tocando: com um artista de catálogo homogêneo ela virava "mais
do mesmo", e com um disco isolado não conversava com o que o usuário vinha ouvindo. Agora a
semente é **composta**, com um slider no nó "Rádio local" da Biblioteca.

- **Mistura, não troca**: `radio/seedBlend` (0–100, padrão 0) pondera a pontuação das duas
  sementes — `score = (1-w)·faixa + w·clima`, com `w = blend/100`. No meio, a candidata que
  combina com as duas pontua mais que a que combina com uma só. Extremos rotulados no
  painel: "esta faixa" e "o que venho ouvindo".
- **Clima de agora** = centroide das últimas 5 faixas tocadas (`TagCache::recentPlays`):
  gênero e tom **modais**, ano **mediano**, BPM **médio geométrico**. Artista e álbum ficam
  de fora de propósito — identidade não é clima; se entrassem, o histórico puxaria a estação
  de volta para o mesmo artista, que é justamente o que a mistura existe para evitar.
- **A faixa da semente nunca se sugere**, mesmo com o clima dando nota a ela: o
  `candidate.path == mix.track.path → 0` vale no caminho da mistura também.
- **Cinco, não mais**: cinco faixas é o bastante para ter "um clima" (gênero e BPM estáveis)
  e curto o bastante para ser o agora, não a semana passada. A própria faixa sai do
  histórico — a estação já parte dela.
- **O nó "Rádio local"** mora dentro de "Composições dinâmicas" e lista **a mesma prévia**
  que a estação usaria (`stationRows()` e `startRadioStation()` compartilham `stationMix()`,
  então nunca discordam). A prévia acompanha a troca de faixa enquanto o nó está aberto. O
  slider grava na hora; o botão "Tocar estação dessa música" continua no rodapé e funciona
  com ou sem seleção.
- **Climas ainda não**: as gerações por clima (BPM/energia/tom como eixos próprios) ficam
  para a próxima etapa; o nó e a mistura são a estrutura sobre a qual elas entram.

## D-120 — O Alt+3 mostra o BPM e o tom da tag ao lado dos percebidos

O grupo *Análise local* mostrava só o que o Amplia estimou ao tocar. Numa faixa ainda não
analisada — a maioria, numa biblioteca recém-indexada — tudo aparecia como "—", e o tom da
tag não aparecia em lugar nenhum (o BPM da tag estava no formulário, o tom não).

- **Quatro linhas, duas fontes**: `BPM da tag` e `Tom da tag` (TBPM e TKEY); `BPM percebido`
  e `Tom percebido` (banco). O rodapé do grupo diz qual é qual: "da tag" vem do arquivo,
  "percebido" é estimado ao tocar e não é gravado.
- **A janela troca de faixa** com `<<` e `>>`, então os quatro valores são recarregados a
  cada troca (`trackChanged` → `MainWindow::openFileInfo`). A tag vem de `metadata_` e, para
  a faixa que ainda não passou por aqui nesta sessão, do banco (`lookupFast`).
- **O tom da tag passa a ser lido nas duas grafias**: "Am"/"F#m" (nota) e "8A"/"8B"
  (Camelot). O leitor recusava "Am" (o `M` era confundido com parte do nome da nota) e as
  tabelas do Camelot estavam invertidas — 8A dava Fá menor em vez de Lá menor. Nenhuma das
  duas coisas aparecia antes porque o tom da tag não ia para a tela.

## D-121 — Clima é um ponto num plano, e o preset é um pino nele

As estações por clima nascem de dois eixos que a análise local já consegue medir — e não de
uma lista de nomes no código. "Alegre", "Treino", "Dia frio" viram **coordenadas**.

- **Agitação** (0–100) vem do BPM: 50 BPM → 0, 190 BPM → 100, em escala log, com dobra/metade
  antes (40 e 80 caem no mesmo lugar — pulso percebido, não o número da tag). **Tom** (0–100)
  vem do modo: menor → 0 ("frio"), maior → 100 ("quente"). É a valência que a gente mede; a
  outra metade (brilho, textura) fica para quando a energia medida for guardada.
- **Estabilidade é largura, não posição.** Agitação e Tom dizem *para onde* a estação aponta;
  a estabilidade diz *quanto o alvo abraça*: `σ = 0,08 + 0,27·estabilidade/100`, e a nota cai
  gaussiana (`0,08 + 0,92·exp(-d²/σ²)`). Se fosse um terceiro eixo de posição, dois presets com
  os mesmos Agitação/Tom soariam diferente sem motivo visível. A deriva que a estabilidade alta
  permite é **ancorada**: o alvo pode andar no plano, nunca a mais de 0,5 do ponto do preset,
  então "Dia frio" não vira "Treino" sozinho.
- **Tom é categoria, não gradiente contínuo.** A análise entrega maior ou menor; "frio" é 0 e
  "quente" é 100, e os presets de fábrica ficam nos extremos (Foco, que aceita os dois, fica em
  50). Alvo em 50 ± 10 significa **indiferença**: o eixo do tom sai da conta em vez de punir os
  dois lados. Sem essa regra, um preset em 30 penalizava toda faixa menor — que é o lado certo.
- **Sem medição, neutro em vez de vazio.** Faixa sem BPM ou sem tom fica de fora da distância,
  e o neutro é 0,25: **abaixo** de um casamento decente e **acima** de um desastre (0,08). Com
  um eixo só, `0,25 + 0,65·(gauss − 0,25)` — informação parcial não vale o mesmo que a
  completa. Sem essa regra, uma biblioteca ainda não analisada (hoje: 0 de 7.650) produziria
  estação vazia; com ela, o neutro é a base e a ordem vem do léxico, da nota e das escutas.
  A calibragem foi verificada fora do app (`radio.cpp` compilado avulso com casos sintéticos):
  sem o piso e com o neutro em 0,5, a faixa *não medida* ganhava de todas as medidas.
- **Léxico de gênero dá identidade** onde o plano não distingue: casa → 1,0; gênero conhecido
  e fora → 0,6; arquivo sem gênero → 0,85 (não punir o que o arquivo não declara). É o único
  ajuste que **não** deriva com a estabilidade — identidade não é humor.
- **Presets de fábrica são código; variações são banco.** `factoryHumorPresets()` devolve os
  sete pontos iniciais e não tem escrita; o que o usuário salva vai para `humor_presets`
  (nome único, sem diferenciar maiúsculas, porque o nome é o rótulo na árvore). Mover os
  sliders sobre um preset de fábrica cria uma *variação*; "Salvar como…" batiza a cópia e
  sair do nó descarta o que não foi salvo. O preset guarda o estado inteiro — agitação, tom,
  estabilidade, mistura e léxico — senão o nome salvo não reproduziria o som.
- **Na geração**, `RadioMix` ganhou `hasHumor`/`humor`/`genres`: com clima o alvo substitui a
  faixa da semente e o `blend` passa a misturar **clima × histórico** (0 = só o clima, 1 = só
  o que venho ouvindo). A mesma máquina `radioPick` serve às três coisas — semente, mistura e
  clima — sem um caminho de código por clima.
- **A tela vem depois**: os sliders (com o aviso laranja "modificações não aplicadas" e a
  aplicação no Tocar) e o nó na árvore são o passo seguinte; esta etapa entrega a tabela, a
  pontuação e a persistência, já verificadas pelo hook `AMPLIA_HUMOR_TEST`/`AMPLIA_HUMOR_WRITE`.

## D-122 — O humor vira um nó, e o rascunho anda antes da fila

Os climas existiam só no código e no banco: dava para pontuar e salvar, mas não para escolher.
Agora a árvore da Biblioteca tem **Humor** (o antigo "Composições dinâmicas") com um nó por
preset — os sete de fábrica e os salvos, nessa ordem — e **Rádio local** por último.

- **O nó é o preset; o painel é o rascunho.** Selecionar "Treino" carrega os quatro sliders
  (Agitação, Tom, Estabilidade, Mistura) e mostra, na tabela, as 20 faixas que a estação
  escolheria. Mexer num slider **move o rascunho e a prévia junto** — é barato (uma consulta
  ao pool + pontuação) e é o que deixa ver o que o slider faz.
- **A fila só nasce no Tocar.** Prévia não é estação: enquanto o rascunho não foi aplicado, a
  fila antiga continua de pé e um aviso laranja embaixo dos sliders diz "modificações não
  aplicadas, clique em tocar para aplicar". No humor, Tocar e Enfileirar agem no rascunho
  (aplicar e tocar / aplicar e só enfileirar), não na seleção da tabela — e "Tocar estação
  dessa música" fica desligado, porque ali ele trocaria o clima pelo histórico.
- **Salvar como… e Remover** ficam no painel. Salvar cria uma *variação* com nome próprio (os
  de fábrica não mudam); Remover só habilita para humor salvo. O léxico de gênero e a mistura
  vão junto no preset — é o estado inteiro, senão o nome não reproduziria o som.
- **Escolher um nó não é modificação**: o rascunho é recarregado do preset e o aviso some.
  O aviso só aparece quando o rascunho diverge do que já foi aplicado.
- **Escrita de preset precisa de commit.** O `TagCache` escreve dentro de uma transação e
  quem chama faz o `flush()`; sem ele, o preset recém-salvo sumia quando o app era fechado à
  força — o teste com `flatpak kill` mostrou a linha desaparecendo do banco. Agora
  `saveHumorPresetNamed` e `removeHumorPresetNow` fazem `flush()` na hora.
- **A janela avisa o que falta medir**: o rodapé da prévia mostra "N faixa(s) · X de Y
  medidas · P% clima, Q% do que venho ouvindo". Com a biblioteca ainda não analisada, é o
  painel que explica por que a estação não muda muito de clima — e não um texto de ajuda.

## D-123 — Dia frio não é tristeza: o frio é temperatura, não valência

O preset "Dia frio" apontava para tom 0 ("frio" = menor, na nossa escala), o que na prática
significava "triste". Frio é outra coisa: é temperatura. O preset passa a **não opinar sobre o
modo** (tom 50, indiferente) e a abraçar mais (estabilidade 60).

- Antes: 70 BPM menor 0,775 · 70 BPM maior 0,062 — uma faixa folk em maior era praticamente
  banida do dia frio.
- Depois: 0,572 para os dois modos, e 140 BPM cai para 0,113 (o que o preset quer excluir é a
  agitação, não o modo).
- Quem separa "Dia frio" de "Pra baixo" agora é o **léxico** (folk/indie/jazz ×
  slowcore/emo/blues) e a agitação: "Pra baixo" continua em tom 0 (0,593 no menor, 0,062 no
  maior). Ou seja, tristeza virou o único preset que exige menor — e é o que o nome promete.

## D-124 — A lista de humores é um combo, e o Reverter pertence ao rascunho

Ter um nó por humor na árvore funcionava e não escalava: cada "Salvar como…" empurrava mais
um nó, e "escolher um humor" virava uma navegação de árvore em vez de uma escolha. A árvore
volta a ter **três nós fixos** — Biblioteca local, Humor, Rádio local — e a lista de humores
mora num `QComboBox` no painel, como a lista de curvas do equalizador
(`src/ui/equalizer_dialog.cpp:81-84`). É o mesmo gesto que o usuário já conhece.

- O combo é a fonte do nome e do id do humor aberto (o título virou só "Humor"); de fábrica e
  salvos ficam na mesma lista, com tooltip dizendo de onde cada um veio.
- **Reverter** entrou ao lado do aviso laranja, não no canto dos botões: ele desfaz o
  rascunho, que é exatamente o que o aviso denuncia. Fica apagado quando não há o que
  reverter, e voltar ao ponto do humor escolhido também apaga o aviso.
- O painel "Analisando suas músicas" saiu. Ele existia para o nó antigo de "Composições
  dinâmicas" e só repetia o que o rodapé já diz ("N de M medidas"): duas fontes de progresso
  para a mesma informação. Sobrou o rodapé, que é onde o número é lido junto da prévia.

## D-125 — A ajuda é texto, em arquivo por idioma, e o "Sobre" dá nome a quem traduz

A hierarquia do Winamp original para o menu Ajuda era clara: ajuda longa (F1), um canal de
retorno e o "Sobre". Mantivemos as três, sem o "Register Pro" que não existe aqui — o que
entrou no lugar foi o link das issues, que é o canal real de retorno do projeto.

- **O texto da ajuda não vive no código.** Fica em `help/ajuda-pt.md` e `help/ajuda-en.md`,
  Markdown puro compilado nos recursos Qt; o mesmo arquivo é a documentação do repositório
  e o README linka o par. Quem traduz mexe num arquivo de texto e numa linha de
  `help/idiomas.txt` — nenhum `tr()` novo, nenhum rebuild de tradução.
- **O idioma da ajuda segue o idioma da interface** (`activeLanguageCode()`), não o locale
  da máquina: quem escolheu inglês no app recebe a ajuda em inglês mesmo com o desktop em
  português. Idioma sem arquivo cai no inglês, que é a aposta para quem não lê português.
- **Crédito por idioma e por PR.** `help/idiomas.txt` tem uma linha por idioma, com nome e
  PR; o "Sobre" mostra a linha do idioma ativo e, quando ainda está vaga ("—"), convida a
  mandar a sua. O autor do PR vira contribuidor sem ninguém editar código.
- Janela da ajuda: `QTextBrowser` com `setMarkdown`, links externos abertos no navegador do
  sistema, uma instância só (F1 repetido ergue a mesma janela). O "Fechar" tem texto
  próprio em `tr()`: o rótulo padrão do `QDialogButtonBox` vem do tema do desktop e
  apareceria em português numa janela em inglês.

## D-126 — O Amplia não é um Winamp para Linux, e a versão diz isso (0.9.0-rc2)

O slogan "um Winamp para o Linux" descreve o que o projeto **não** é. O Amplia é um player
novo: a janela, o desenho e o código são nossos, e a referência ao Winamp é de **alma** —
uma janela só, tudo à mão, a música tocando enquanto se mexe na lista. O "Sobre" passa a
dizer "Um novo player com inspiração na alma do Winamp", e a ajuda abre do mesmo jeito. A fidelidade
que existe é de **formato e de hábito** (`.wsz`, `.eqf`, `.m3u`, teclas), não de código.

A versão também estava mentindo: `0.1.0-rc1` descrevia um projeto que já entregou player,
playlist, equalizador, biblioteca, fila, humor, rádio local e ajuda bilíngue. O canal de
entrega vira **0.9.0-rc2**: todas as funções base estão enquadradas, faltam as etapas que o
ROADMAP chama pelo nome (plugins `.so`, skins, o que a F3 ainda deve). O sufixo vem de
`AMPLIA_RELEASE` no `version.h.in` e aparece na barra de status e no "Sobre"
(`0.9.0-rc2 (hash)`); no pacote final, basta esvaziar a variável.

Idiomas: o "Sobre" não fala em "tradução". Português e inglês são **idiomas nativos** —
foram escritos como texto de origem, não traduzidos um do outro —, então o rótulo é
**Idiomas** e os dois aparecem como `(Nativo)`. A lista é `help/idiomas.txt` no formato
`código | nome | nativo`, mostrada em **texto corrido** ("PT-BR (Nativo) Cassio Fiorin; EN
(Nativo) Cassio Fiorin"): o espaço para um idioma novo é o próprio texto, sem moldura.

O slogan ganhou a palavra que faltava: "Um novo player **com inspiração na** alma do
Winamp". Não há código do Winamp no projeto, nem cópia, nem porta: há inspiração de alma.

## D-127 — O mouse da Biblioteca: clique direito abre a faixa, arrastar carrega URL (0.9.1)

Dois gestos que todo mundo tenta primeiro não funcionavam na Biblioteca, e o conserto é
menor do que o sintoma sugere:

- **Clique direito sem menu.** A tabela nunca teve `Qt::CustomContextMenu`: o botão direito
  caía no comportamento padrão do `QTableWidget`, que não abre nada. Agora abre o menu da
  faixa, e o clique fora da seleção **seleciona a linha primeiro** — é o que se espera de
  lista no desktop. Itens: Tocar, Enfileirar, Tocar estação dessa música, Copiar
  caminho(s), Abrir pasta, Remover da biblioteca. A remoção continua sendo confirmada em
  três camadas pela `MainWindow`, como o Delete.
- **Arrastar que não arrasta.** O `QTableWidget` padrão arrasta *os próprios itens* — um
  `QMimeData` interno com o papel `application/x-qabstractitemmodeldatalist`. A playlist
  aceita **URLs** (`text/uri-list`, é o que o gerenciador de arquivos também manda), então
  o drop era recusado sem aviso. A tabela passou a ser `LibraryTable`, uma subclasse que
  sobrescreve `mimeData()` para emitir `QUrl::fromLocalFile(path)` de cada linha
  selecionada, sem duplicar caminho. O arrasto é **só de saída** (`DragOnly`, cópia por
  padrão): a biblioteca nunca recebe faixa arrastada de fora.

Os dois gestos agora têm o mesmo destino dos botões: o menu emite os sinais que já existiam
(`playSelectionRequested`, `enqueueSelectionRequested`, `stationRequested`), então não há
segundo caminho de código para a fila, a estação ou a remoção. Versão **0.9.1** — correção
de uso.

O menu também lê e relê tags, sem sair da Biblioteca:

- **Ver tag (Alt+3)** abre a mesma janela do Alt+3 para a faixa do menu. Uma entrada só em
  `openFileInfoAt(items, index)`: se a faixa está na playlist, a janela navega por ela com
  `<<` e `>>`; se veio só da Biblioteca, abre sozinha, sem inventar playlist.
- **Atualizar tag** reenfileira a faixa no `MetadataScanner` — o mesmo caminho da indexação,
  então o banco é reescrito e o `onMetadata` atualiza a linha da playlist e a tabela. O
  painel da faixa **tocando** só muda no próximo play: o `TrackInfo` do motor é do arquivo
  aberto, e não há setter público (`PlayerEngine::track()` é leitura).

A fila virou alvo de arrasto também: soltar ali enfileira com origem `BIBLIOTECA` (era o
buraco que sobrava do arrasto), e o menu da fila ganhou **Ver tag** e **Atualizar tag** além
de "Remover da fila" — os dois lugares onde a faixa aparece respondem ao mesmo conjunto.

## D-128 — Arrastar reordena para onde soltar, e a fila vazia pode ficar à vista (0.9.3-rc3)

O arrasto tinha três buracos: soltar sempre acrescentava no fim, a fila só aparecia com
algum item e o cursor virava 🚫 ao arrastar linhas (a view não aceitava o arrasto, então o
Qt desenhava "proibido").

- **Posição do drop manda.** Tanto a playlist quanto a fila calculam o índice com
  `indexAt(pos)` e inserem/movem ali (`insertDroppedAt`, `moveQueueRows`,
  `movePlaylistRows`); fora de uma linha, cai no fim. Reordenar na playlist preserva a
  faixa tocando: o caminho atual é achado de novo depois da mudança.
- **Origem do arrasto vai no mime.** `application/x-amplia-playlist-rows`,
  `application/x-amplia-queue-rows` e `application/x-amplia-source` (library / playlist /
  queue) dizem o que está sendo movido; as URLs continuam no mime, então a faixa também
  cai no gerenciador de arquivos e em outros programas. Fila para playlist move (sai da
  fila), Biblioteca para fila copia (origem `PLAYLIST` ou `BIBLIOTECA`).
- **O cursor segue o jogo.** `setDragDropMode(QAbstractItemView::DragDrop)` nas duas listas
  é o que troca o 🚫 pelo ícone de mover/copiar; o `defaultDropAction` diz qual aparece.
- **A view tem a última palavra sobre as linhas.** Ao terminar um arrasto aceito como
  Move, o `QAbstractItemView` apaga as linhas de origem do próprio modelo — como a lista é
  reconstruída do vetor (`pathQueue_`, `playlist_`), isso deixava uma linha faltando até o
  próximo refresh. A solução foi repovoar num `QTimer::singleShot(0, …)`, depois que a
  view termina o serviço; as linhas voltam na ordem do vetor e o resultado é imediato.
- **A caixa da fila deixou de depender do número.** `queueToggle_` fica sempre habilitado e
  alterna `queuePanelUserHidden_`; a fila vazia mostra um convite ("A fila está vazia —
  solte faixas aqui.") em vez de sumir. Enfileirar abre a caixa, porque quem enfileira quer
  ver a fila.

---

## D-129 — A varredura da Biblioteca é incremental, e os filtros combinam

A F3 fechou com dois itens que faltavam desde o começo da Biblioteca. O terceiro — capa de
álbum — saiu da F3 e virou **F3.1**, depois do README: é cosmético e não atrapalha achar
música. O critério de velocidade ("10 mil faixas em menos de um minuto") também não é
bloqueio agora; a coleção de teste tem 7.650 faixas e a medição fica para quando houver
uma máquina e um disco de referência.

- **A varredura compara ficha, não caminho.** Cada arquivo entra na comparação com
  caminho, tamanho e mtime (`wamp::TrackStamp`); `TagCache::staleFiles` devolve só o que é
  novo ou mudou. A fila de indexação recebe apenas esses — arquivo intocado não é reaberto,
  e o que mudou é relido do zero.
- **Um caminho só de varredura.** `rescanLibrary()` monta as fichas de todas as raízes e
  pergunta o que está estale; "Adicionar pasta…" chama a mesma rotina em vez de ter a sua
  própria lista de faltantes. Menos código para duas respostas divergirem.
- **Filtro é cláusula, não string colada.** `queryLibrary` recebe texto e os três filtros
  exatos (artista, álbum, gênero) e monta a consulta com um parâmetro por cláusula
  (`artist = ?N COLLATE NOCASE`), então os filtros combinam entre si e com a busca. As
  caixas vêm de `distinctValues("artist" | "album" | "genre")` — sempre com o banco, nunca
  de uma lista guardada na memória, que envelheceria depois de remover uma pasta.
- **A escolha sobrevive ao recarregamento.** `setFilterOptions` reenche as caixas
  preservando o valor escolhido (`findData`); quem troca de visão não perde o filtro.

**Consequências imediatas:** `rescanLibrary()` é o único caminho de varredura; a fila de
indexação é a fonte de verdade do que falta ler; e qualquer visão nova da Biblioteca precisa
passar por `queryLibrary` em vez de filtragem em memória.

## D-130 — O Amplia sai em todos os formatos, e a base é glibc 2.35

O Flatpak resolveu o problema de "rodar igual em qualquer distro", mas cobra um preço: só
existe para quem já usa Flatpak. A publicação passa a cobrir **AppImage**, `.deb`, `.rpm`,
portátil `.tar.gz`, `PKGBUILD` (AUR) e a entrada no Flathub — a fase **F8**, logo depois da
F6c do README.

- **Cada fase concluída publica uma versão com todos os formatos disponíveis.** Não é um
  esforço de empacotamento no fim do projeto: se uma fase fecha e o binário não sai em
  `.deb`, quem usa Debian continua numa versão velha. A F8 cria os formatos uma vez; as fases
  seguintes só rodam o mesmo workflow.
- **A base é Ubuntu 22.04 (glibc 2.35), compilada em contêiner.** AppImage roda no glibc do
  sistema; o binário do Flatpak nasce contra o SDK 6.10 e exigiria distro de ponta. Compilar
  numa base antiga é a única forma de o mesmo arquivo abrir em Debian 12, Ubuntu 22.04 e
  Fedora recente. O SDK do Flatpak continua sendo o ambiente do Flatpak, não o da release.
- **O que embarca depende do formato.** AppImage e `.tar.gz` levam tudo (Qt 6 com xcb e
  wayland, FFmpeg, TagLib, SQLite, `libsystemd`, `libpipewire`/`libspa`) porque não existe
  nada instalado do outro lado. `.deb` e `.rpm` **declaram** as dependências e usam as do
  sistema — embarcar Qt num pacote de distro duplica biblioteca e briga com o gerenciador.
- **PipeWire viaja junto no AppImage.** O cliente fala com o daemon do usuário; um
  `libpipewire` antigo do sistema pode não entender o protocolo. É o mesmo caminho que
  Audacity e OBS seguem.
- **Os dados não são os mesmos do Flatpak.** Flatpak grava em `~/.var/app/…`; AppImage e
  `.deb` usam `~/.config/cassiofiorin/` e `~/.local/share/cassiofiorin/Amplia/`. A F8 inclui
  "Importar dados do Flatpak" em Preferências, senão a biblioteca indexada some na primeira
  abertura fora do sandbox.
- **Fora por enquanto:** Snap (loja própria e outro sandbox para manter) e Nix. Entram se
  alguém pedir — a F8 não bloqueia neles.

**Consequências:** o `NOTICE` passa a ser revisado a cada release com as versões realmente
empacotadas; a tag `vX.Y.Z` gera todos os artefatos no mesmo workflow, com checksums; e
metainfo do AppStream entra junto (sem ele, o ícone e a descrição não aparecem nem no Flathub
nem nos menus de algumas distros).

## D-131 — Nome de dado guarda o original; o rótulo é que se traduz

A tradução do inglês fechou em 522 textos, mas dois grupos de texto não podiam simplesmente
entrar no catálogo:

- **Os sete rótulos da árvore da Biblioteca** (`Todas as faixas`, `Nunca tocadas`…) viviam numa
  tabela `const char*` que nunca passava por `tr()`. Agora cada um é declarado com
  `QT_TRANSLATE_NOOP("wamp::ui::LibraryWindow", …)` e traduzido na hora de montar o item.
- **Os nomes dos humores de fábrica** nascem no motor (`radio.cpp`) como **dado**, porque é o
  nome que identifica o preset no banco, no léxico da estação e no "Salvar como…". Traduzir o
  dado quebraria essas referências. A solução foi exibir o rótulo traduzido
  (`QCoreApplication::translate("wamp::ui::HumorPresets", nome)`) e guardar o nome original no
  item do combo (`kPresetNameRole`); `humorPresetName()` e `selectHumor()` passaram a ler o
  original, nunca o rótulo.

**Regra geral:** texto que **identifica** não se traduz; texto que **descreve** se traduz na
borda da interface. O motor trabalha com identificadores estáveis; a janela é quem conhece o
idioma.

## D-132 — A rádio distingue relativo de paralelo, e o I/O saiu de baixo do mutex de estado

A auditoria externa achou um erro de harmonia e três resíduos de concorrência. Todos foram
corrigidos e verificados.

**O erro de harmonia.** `keyWeight` tratava `pcA == pcB && majorA != majorB` (Dó maior × Dó menor)
como "relativo" e dava 0,7; o relativo de verdade (8B × 8A, mesma posição na roda de Camelot)
ficava com 0. A estação de rádio estava premiando justamente o par mais distante em afeto.
Agora:

- `codeA == codeB && majorA != majorB` → **0,7** (relativo: 8B × 8A);
- `pcA == pcB && majorA != majorB` → **0,3** (paralelo: 8B × 5A);
- mesmo acorde → 1,0; vizinho na roda → 0,6.

Um teste no `smoke` fixa os três números: com todos os outros eixos zerados, o mesmo acorde dá
0,116, o relativo 0,081 e o paralelo 0,035.

**Os resíduos de concorrência.**

1. `enabled_` do equalizador virou `std::atomic<bool>` (a UI escrevia enquanto a worker lia).
2. Em `player_engine.cpp`, o I/O do decoder deixou de rodar sob o mutex de estado: `load()`,
   `play()` (rewind de EOF), `stop()` e `seek()` soltam o decoder e fazem o trabalho pesado só sob
   `decoderMutex`. A regra virou explícita: **nunca segurar `mutex` esperando `decoderMutex`** —
   era isso que ainda congelava a janela num seek em arquivo de rede.
3. As três esperas de rede do scrobbler ganharam teto de 15 s (`waitReply`): autenticar no Last.fm
   ou no ListenBrainz com a rede pendurada não trava mais a interface para sempre.

**De brinde:** `project(Amplia …)` virou `project(Amplia …)`, os `#include` repetidos do smoke
sumiram, e o projeto passou a ter CI (`.github/workflows/build.yml`): build no Ubuntu 24.04 e um
job que falha se o catálogo inglês tiver texto pendente. O teste de fumaça **não** roda no CI de
propósito — ele abre dispositivo de áudio de verdade e falharia por ambiente, não por código.

## D-133 — A biblioteca tem versão de esquema, e a migração nunca perde linha

O `library.db` já migrava por tentativa (`ALTER TABLE … ADD COLUMN` para cada coluna nova,
erro ignorado quando a coluna já existia), mas nada dizia **qual** versão o arquivo tinha.
Sem esse número não há como recusar um banco de versão futura nem saber o que já foi aplicado.

Agora `PRAGMA user_version` é a marca:

- `kSchemaVersion = 1` em `tag_cache.cpp` descreve a forma atual (faixas, raízes, fila de
  varredura, ignorados, presets de humor, eventos da rádio).
- Banco com `user_version = 0` (todo banco criado até a 0.9.6) passa pelos `CREATE`/`ALTER`
  idempotentes e sai marcado como 1 — **com as linhas que já tinha**. Migração é sempre
  "levar o banco antigo até a versão corrente", nunca recriar.
- Banco com versão **maior** que a do código é recusado: o app avisa "a biblioteca foi criada
  por uma versão mais nova do Amplia" e não toca no arquivo. Antes, uma coluna removida no
  futuro viraria "a biblioteca sumiu" sem explicação.
- Subir de versão de esquema, daqui pra frente, obriga a acrescentar um passo em
  `ensureSchema` (e, no 1.0, a promessa é explícita: mudança de esquema só com migração;
  quebra de compatibilidade é 2.0).

O aviso de falha ao abrir o banco também saiu do log: aparece numa caixa, porque biblioteca
vazia sem explicação parece perda de dados.

## D-134 — O transporte termina onde o contador termina, e o título da árvore não é uma visão

Duas correções de desenho apontadas no uso:

- **Barra de volume**: ela esticava até a borda da janela e atravessava a faixa dos botões de
  estado (EQ/ML/PL), ficando mais larga que o display. Agora a linha do transporte ganha uma
  margem à direita igual à coluna de estado (28 px) + o respiro (6 px) + a margem interna do
  contador de tempo (16 px, exposta como `DisplayPanel::kTimeInset`). O volume termina
  alinhado ao "3:41".
- **"Biblioteca local"**: o nó de topo é um título, não uma visão — clicar nele não filtra
  nada. Sem `Qt::ItemIsSelectable` e com o texto no tom desabilitado da paleta, ele deixa de
  receber seleção. O clique no texto é engolido na viewport (senão o Qt limpa a seleção
  antes de qualquer conserto) e devolve o destaque para a última visão escolhida
  (`lastViewItem_`); a setinha de recolher, que fica à esquerda do retângulo do item,
  continua valendo — recolher a árvore não sumiu.

## D-135 — O metainfo viaja pelo manifesto, não pelo CMake

O Flathub exige um metainfo do AppStream, e o caminho de instalação óbvio seria uma regra no
`src/ui/CMakeLists.txt`. Testei e não dá: o flatpak-builder 1.4.12 roda `appstreamcli compose`
sozinho ao terminar o build, sempre que encontra um metainfo instalado, e essa etapa exige um
addon que não temos aqui (o erro é `AppStream Compose binary '/usr/libexec/appstreamcli-compose'
was not found`). Com o metainfo vindo do CMake, o build local passa a falhar no fim — troco um
requisito de loja por um build quebrado toda vez.

Então: o CMake continua instalando desktop, ícone e **licença** (`COPYING` e `NOTICE` em
`share/licenses/io.github.cassiofiorin.Amplia`, que é onde o pacote espera achar), e o
metainfo mora em `packaging/io.github.cassiofiorin.Amplia.metainfo.xml` à espera do manifesto.
Quem instala o metainfo é o manifesto de empacotamento (`install -Dm644 …` para
`$FLATPAK_DEST/share/metainfo/`) — e lá o Flathub tem o ferramental completo.

O XML foi validado com `appstreamcli validate` (SDK 6.10): sem erros; resta um pedido de
pedanteria, o "A" maiúsculo do app-id, que é aceito pela loja e não vale renomear.

## D-136 — A Biblioteca ganha colunas que ordenam de verdade, e a estação respeita a variedade

Os 22 itens do `docs/BACKLOG.md` mexeram em quase toda a interface. As escolhas que valem
registro são as que decidem comportamento, não as que só acertam pixel.

**Coluna "Ano" e a chave escondida.** A tabela passou a ter dez colunas visíveis, com "Ano" por
último e "Pulos" logo antes. Para a ordem padrão ser Ano → Álbum → Faixa sem inventar um
comparador para cada coluna, a tabela carrega uma **coluna 10 escondida** com uma chave de texto
(`ano de quatro dígitos \x01 álbum em caixa baixa \x01 faixa com zero à esquerda \x01 título`)
e ordena por ela. Ano zero vira `9999`: disco sem ano vai para o fim, não para 1900. As visões
por data e por contagem mantêm a ordem própria — "Tocadas" ordenada por ano não diria nada.

**Estrelas sempre visíveis, nota 1 como mínimo.** A célula da nota desenha cinco estrelas com o
mesmo cálculo de fatias que o clique usa (`starSliceWidth(cellWidth)`), então onde clicar é o
que se vê: acesas até a nota, esmaecidas a 25% depois dela. **Zero é "sem preferência", não nota
baixa** — a estação não pune quem não foi avaliado, "Melhor avaliadas" só lista nota maior que
zero, e clicar de novo na mesma estrela (inclusive a primeira) desfaz.

**Gênero é lista, e o filtro casa termo inteiro.** O campo `genre` guarda valores como
`Alternative Rock / Post-Grunge`. As caixas passaram a quebrar por `/`, `,` e `;`, aparar as
pontas e agrupar sem caixa; o filtro virou comparação de termo inteiro
(`';' || genre normalizado || ';' LIKE '%;termo;%'`), não `LIKE '%Rock%'` — que traria Post-Rock
e Pop-Rock junto. Sobre a biblioteca do autor: 60 termos, nenhum par diferindo só por caixa,
`Rock` 2752, `Pop Rock` 80, `Post-Rock` 0, `pop punk` 269 (sem caixa).

**Cota por artista na lista toda, e reposição ancorada.** O item 16 nasceu de uma estação com 13
de 20 faixas do Pearl Jam. A cota agora vale para a lista inteira (2 por artista, 3 quando a base
medida passa de 500 faixas), com duas regras que sobrevivem ao fim da cota: nunca dois do mesmo
artista em sequência e nunca o mesmo álbum em sequência. A segunda passada — para preencher a
lista quando a cota trava — roda **em rodadas**: a primeira versão varria a lista de rejeitados
uma vez só e devolvia 6 de 20 num acervo concentrado. A estação também passou a **se repor**
quando a fila baixa de cinco, sempre a partir da **semente original** — repor pela última tocada
faria a estação derivar.

**O cursor de arrasto é da janela, não da lista.** O 🚫 aparecia porque só as viewports das
listas respondiam ao arrasto: `dragMoveEvent` não existia na `MainWindow` e o Qt desenhava o
sinal de proibido em tudo o que era cabeçalho, margem ou barra. Agora a janela aceita o arrasto
inteiro e decide a ação pela origem: de dentro da playlist/fila move, de fora copia.

**Análise mais cedo, com a mesma amostra.** A checagem passou de 20 s para 5 s, mas a amostra
continua exigindo 12 s de áudio: o resultado sai entre 12 e 17 s em vez de 12 e 32 — sem
encurtar a janela que dá a confiança do BPM.

**Cache de capas com prazo.** Uma passada por execução, fora da thread da interface, apaga capas
com mais de 30 dias, poupando a da faixa atual. Sem isso o diretório só cresce.

**Uma tecla, um caminho: o caso do `Alt+G`.** A janela do equalizador abria pelo botão, mas o
atalho não fazia nada. A causa era a tecla registrada **duas vezes** — na camada de atalhos de
janelas (`Alt+W/E/G`) e na ação do menu "Equalizador…". Duas ações com a mesma tecla na mesma
janela deixam o Qt em *ambiguous shortcut overload*, e ele não dispara nenhuma das duas. Ficou
uma só: a tecla pertence à ação do menu, que chama `focusEqualizer()` e abre ou traz a janela
para frente. Varri os outros atalhos: `Alt+W`, `Alt+E`, `Ctrl+Tab`, `Ctrl+Shift+Q` e os demais
não têm duplicata.

## D-137 — A identidade da obra é uma função pura, com teste no CI

`norm/v1` (F4) é `sha1(norm(artista) 0x1f norm(álbum) 0x1f norm(título))`, com a duração **fora**
da chave. Ficou em `src/library/include/wamp/work_key.h` como função pura — sem Qt, sem rede, sem
banco —, porque o mesmo código vai servir ao player, ao importador do dataset (F5) e a quem
escrever a ferramenta que valida o repositório.

**Por que sem Qt:** a normalização precisa rodar num teste que não abre janela nem áudio. Um
`QString::normalized(NFD)` traria Qt para dentro da regra e o teste deixaria de ser barato. A
decomposição cobre Latin-1 e Latin Extended-A à mão — o suficiente para tag de música ocidental —
e outros alfabetos passam como estão. Quando isso importar, a regra sobe para `norm/v2`; a versão
está na chave do arquivo compartilhado justamente para não misturar.

**O que se remove e o que não se remove.** A lista de sufixos removíveis é fechada (remaster,
deluxe, bonus, mono/stereo, explicit, clean), aceita o ano colado ("(Remastered 2011)") e ignora
marcador de disco no álbum ("(CD1)", "disc 2"). Já `live`, `ao vivo`, `acústico`, `instrumental`,
`demo`, `remix`, `edit`, `radio edit`, `extended`, `reprise` e `session` **ficam** — são outra
gravação, e colapsá-las faria a estação sugerir o ao vivo no lugar do estúdio.

**Teste onde dá para rodar.** `tests/work_key_test.cpp` cobre os vetores conhecidos do SHA-1, o
casamento de tiragens e a separação de gravações, e roda por `ctest` no CI — é o único teste do
projeto que pode rodar num runner, porque o `amplia-smoke` abre dispositivo de áudio. O teste é o
que impede alguém de "só ajustar" a regra e mudar a chave de uma biblioteca inteira sem perceber.

## D-138 — A capa entra pela largura que sobra, e o anterior segue o sorteio

**A capa não disputa espaço: ela ocupa o que já estava vazio.** O painel do player tem os
medidores L/R à esquerda e vinte bandas de espectro à direita, com um corredor de respiro entre
eles. Alargar a janela só engordava as bandas. A capa do álbum entra nesse corredor **quando há
largura para ela** (janela com 700 px ou mais, e ainda assim só se as vinte bandas mantiverem
pelo menos 3 px cada). No tamanho padrão ela não aparece, e nada mais se mexe — é a mesma ideia do
display clássico, que revela mais informação conforme a janela cresce.

O cache é **por álbum**, não por faixa: as doze faixas de um disco compartilham uma leitura só, e a
chave é a identidade da obra (`norm/v1`), então uma tag que alterna caixa ou acento entre as
faixas não parte o álbum em dois. A extração roda em `QThreadPool`; o painel pede o pixmap e
recebe nulo enquanto carrega, sem marcador cinza — no display, um retângulo vazio chamaria mais
atenção que a própria capa.

**O botão "anterior" com sorteio ligado anda no histórico do sorteio.** Antes ele usava
`previousIndex()`, a ordem da lista — justamente a ordem que o sorteio ignorou. Agora a `Playlist`
guarda os caminhos tocados desde que o sorteio ligou (cem entradas) e "anterior" devolve a faixa
que tocou imediatamente antes, mesmo que na lista ela esteja longe. Repetir a mesma faixa não
duplica a entrada, e desfazer uma volta não prende o botão na mesma faixa. O histórico guarda
**caminhos**, não índices: reordenar ou arrastar linhas não estraga a memória. Com o sorteio
desligado, nada muda.

## D-139 — A busca por texto vem antes do fingerprint, e o diálogo não grava nada

**O caminho do autotag começa pela tag, não pelo áudio.** O MusicBrainz responde por artista e
título com uma qualidade que dispensa processar a biblioteca inteira, e o fingerprint (chromaprint)
fica para o fim da fila, como desempate de quem não casou por texto — além de ser o item que exige
um módulo compilado no manifesto, porque a biblioteca não existe no runtime.

**O diálogo "Buscar tags…" só devolve uma escolha; quem grava é o Alt+3.** Ele abre já consultando,
mostra os candidatos com pontuação e motivo, e a escolha volta para o formulário. A gravação
continua sendo a de sempre: cópia temporária, conferência e carimbo `tag_fixed_at`. Assim a busca
não introduz um segundo caminho de escrita de tags no aplicativo.

**Preencher só o que está vazio.** `planTagFill` nunca sobrescreve campo preenchido, e a escolha
humana vence a pontuação: mesmo quando o casamento é automático, o que a pessoa escreveu fica.
Gravar sozinho exige score ≥ 0,90 **e** margem ≥ 0,15 sobre o segundo candidato — sem as duas
condições, o caso é de revisão.

**A consulta é montada com `QUrlQuery`, não com string.** A primeira versão colava os termos na
URL com `%1`; o Qt enviava espaço cru no caminho e o serviço respondia 503. Com `QUrlQuery` o
espaço vira `%20` e aspas/dois-pontos saem codificados como o serviço espera. A fila do cliente é
única, com 1,1 s entre requisições — o limite que o MusicBrainz pede — e user agent identificando o
aplicativo com o endereço do projeto.

**Analisar resposta é função pura.** `parseRecordingSearch` e `parseReleaseSearch` recebem JSON e
devolvem candidatos, e têm teste com resposta gravada: "nada encontrado" é resposta válida, JSON
quebrado é erro, e nenhum campo é inventado quando o serviço não manda.

## D-140 — O diário do autotag guarda valores, não bytes

**Desfazer não é desfazer o arquivo: é reescrever os campos.** Cada lote grava
`<CacheLocation>/autotag/<carimbo>/journal.json` com, por faixa, os campos que mudaram e o valor
que cada um tinha antes. Desfazer passa esses valores de volta pelo `TagEditor`, que já faz cópia
temporária e conferência — o mesmo caminho de escrita de sempre, sem um segundo mecanismo.

**A capa é a exceção.** Um JPEG removido da tag não pode ser reconstruído a partir dela, então o
lote copia o arquivo de imagem para junto do diário (`<n>-cover.<ext>`) e guarda o mime do que
havia. Só os lotes que mexeram em capa pagam esse custo.

**O carimbo ordena como tempo.** O nome do diretório é `AAAAMMDD-HHMMSS`, então "o lote mais
recente" é uma listagem em ordem alfabética invertida — sem ler todos os arquivos para comparar
datas. Cinco lotes ficam disponíveis; a poda roda depois de cada gravação e nunca remove o que
acabou de ser gravado.

**JSON com `QSaveFile`.** O diário é lido e escrito com o Qt: `QSaveFile` troca o arquivo de uma
vez, então um desligamento no meio da escrita não deixa um diário pela metade — ele deixa o
anterior intacto. O teste cobre ida e volta, lote mais recente, poda e JSON quebrado.

## D-141 — A busca de tags só sai quando pedem, e 503 é espera, não erro

Abrir o "Buscar tags…" não consulta mais nada: o diálogo abre com os campos preenchidos e o
convite "Ajuste os campos e clique em Buscar". O usuário testou e a conclusão foi direta — a
busca automática "parece causar menos erros"… ao contrário: ela gerava mais, porque cada abertura
de janela gastava uma requisição e o MusicBrainz respondia 503 (o teste real viu o 503 duas
vezes). Menos pedidos automáticos, menos 503.

**503 e 429 são espera, não erro.** O cliente tenta de novo duas vezes, três segundos entre
elas, e só então desiste com "O MusicBrainz está ocupado agora. Tente de novo em alguns
segundos." Enquanto espera, a interface mostra "tentando de novo…" em vez de um erro que parece
definitivo. A fila continua a 1,1 s por pedido; a nova tentativa volta para a frente da fila.

**"Usar selecionada" em vez de "Usar esta".** O botão age sobre a linha marcada na lista; o nome
antigo deixava dúvida sobre qual candidato seria aplicado, principalmente quando há vários
empatados (a margem 0,00 é comum em discos com muitas edições).

**A contagem vem do plano.** O rodapé dizia "1 campo vazio" e o preenchimento mexia em cinco
(título, artista, álbum, artista do álbum, faixa, disco e ano). Agora `fillableFields` soma
exatamente o que `planTagFill` faria — se um dia o plano mudar, o número muda junto, sem
duplicar a regra em dois lugares.

**O atalho é Ctrl+F** dentro do Alt+3, e Enter na lista de candidatos aplica o escolhido: quem
está no teclado não precisa do mouse para a operação inteira.

## D-142 — O lote do autotag roda em rodadas de 250, e o excedente fica na fila

Um pedido de busca em lote sobre a biblioteca inteira pode passar de mil faixas. Duas coisas
não combinam com isso: o MusicBrainz pede **uma requisição por segundo**, então mil faixas são
~17 minutos de rede; e a máquina do usuário não precisa segurar mil resultados na memória para
mostrar três listas. A rodada existe por isso — o trabalho é dividido, e cada pedaço tem fim.

**A regra é dita antes de começar**, com os números reais daquele pedido: "Serão buscadas 250 de
678 faixas selecionadas; as próximas serão enfileiradas para serem buscadas em sequência." O
excedente vai para a tabela `autotag_queue` **antes** da primeira consulta: se o app fechar no
meio, a próxima abertura sabe o que falta, sem depender de a seleção continuar existindo. O que
a rodada processou sai da fila; o que sobrou continua lá para a próxima.

**O que a rodada grava** segue a régua do D-139/140, sem exceção para "lote": só campo vazio,
só com score ≥ 0,90 e margem ≥ 0,15, e cada gravação entra no diário antes do commit final do
lote. Quando nada passa da régua, a rodada termina sem gravar nada e diz isso — "0 gravada(s),
N para revisar" é resposta, não falha. Desfazer restaura os valores do último lote gravado;
rodadas sem gravação não deixam diário, e por isso o botão fica desligado.

**Cada faixa aparece na lista com o veredito**: gravada, revisar (com o motivo e a nota) ou sem
resultado. A revisão faixa a faixa é o próximo passo; esta rodada entrega o que grava sozinho e
o que precisa de olho humano, que é a parte que não pode errar em silêncio.

## D-143 — O campo vazio entra por consenso; o ano é o mais antigo do álbum

Quando a busca devolve várias edições do mesmo disco, o campo de texto vazio só entra se **todas
as até três melhores** (nota ≥ 0,55) concordarem — o consenso é a garantia de que o dado não é
palpite de uma edição qualquer. O ano é a exceção: entre os candidatos que têm o **mesmo álbum**,
vale o **mais antigo**, porque remaster não muda o ano da obra. O limite de 60 anos está ali só
para não aceitar 1900 quando a gravação é de 2013; a guarda que importa é o álbum. Faixa e disco
não entram na exceção: número divergente é informação divergente. Tudo o que o consenso grava
entra no diário com `source: consensus`, então o desfazer também alcança.

## D-144 — A gravação de tags passa pelo mapa de propriedades, e a conferência diz o campo

O `TagLib::Tag::setAlbum` não grava no MP4 (o álbum vive no átomo `©alb`), e era por isso que a
revisão dizia "gravou" e o arquivo continuava sem álbum. A escrita agora monta o
`PropertyMap` com as chaves canônicas (`TITLE`, `ARTIST`, `ALBUM`, `DATE`, `TRACKNUMBER`…) e
usa `setProperties`, com os setters de `Tag` como reforço para o ID3 — onde quem apaga campo é
o objeto de tag. A conferência depois de gravar passou a comparar **título, artista, álbum,
faixa e ano**, e o erro diz qual campo não voltou (`a conferência depois da gravação não bateu
(álbum)`), em vez do genérico que escondia o problema.

## D-145 — A revisão do lote é uma página por vez, e nada é salvo sem marca

A revisão abre os candidatos congelados em JSON (não consulta o MusicBrainz de novo), 20 por
página, com "No arquivo" e "Encontrado no MusicBrainz" lado a lado, marcação por campo e na
linha (que marca todos). Nada vem marcado: o que era consenso já entrou no lote, e o resto é
decisão humana. O estado fica em `autotag_review`, a página é lembrada em `autotag/reviewPage`, e
"Salvar e avançar" grava o que está marcado, escreve o diário com `source: user` e tira da
revisão o que foi escrito. O desfazer é o mesmo do lote: lê o diário mais recente e devolve os
valores de antes.

## D-146 — Falha de serviço não é resposta: a faixa fica para depois

`503`/`429` do MusicBrainz é espera, não resultado. O cliente tenta de novo duas vezes (3 s de
intervalo) **sem emitir** `finished` — antes ele avisava "tentando de novo…" como se fosse
resposta, e o lote marcava a faixa como processada e ia para a próxima. Esgotadas as tentativas,
o lote conta a faixa em "para depois", **devolve o caminho para a fila persistida** e só tira da
fila o que foi resolvido. "Sem resultado" passou a significar só o que o catálogo não tem.

## D-147 — Quando o TagLib não grava, o arquivo é reescrito por remuxagem

O TagLib do runtime (2.1.1) falha em dois casos reais: nos `.m4a` o `save()` volta verdadeiro e
**nada é escrito**, e no MP3 que também tem ID3v1 a remoção de um quadro do ID3v2 não apaga o
campo — a releitura volta a ver o valor antigo na ID3v1. Os dois sintomas eram "a gravação não
bateu", com o original intacto (o que já era o desenho certo).

A saída é o fallback por remuxagem (`src/tags/src/remux_writer.cpp`): quando a escrita pelo
TagLib falha na conferência, o arquivo é copiado com `libavformat` — fluxos copiados, sem
recodificar — para um temporário com o cabeçalho de metadados montado a partir de `TagFields`
(título, artista, álbum, artista do álbum, gênero, comentário, compositor, gravadora, ano,
faixa, disco e BPM; capa preservada como `attached_pic`). O temporário é conferido relendo com
o TagLib e só então trocado pelo original com `std::rename`.

Três consequências que valem registrar: (1) campo vazio significa "sem a chave" no cabeçalho
novo, então **apagar funciona** — e o desfazer restaura um campo criado; (2) o arquivo é
reconstruído, não editado no lugar: as tags ficam exatamente as pedidas, sem sobra de quadro
antigo; (3) áudio não é recodificado, então o resultado é bit a bit o mesmo fluxo, com outra
caixa em volta. O custo é reescrever o arquivo inteiro — só acontece no caminho de falha.

## D-148 — A conversão de formatos é fase própria (F4B), depois do QoL e antes do colaborativo

Pedido do autor em 27/11. A conversão entra como **F4B**, e não como item da F8 (empacotamento):
não é distribuição, é uso. E o lugar dela na fila tem duas bordas explícitas — **depois da
rodada de quality of life** (item 23 do `BACKLOG.md`) e **antes das fases colaborativas** (F5 e
F6).

O motivo das duas bordas: os incômodos do dia a dia valem mais que recurso novo, e a conversão,
ao contrário das colaborativas, não depende de ninguém além de quem está usando o app — o
caminho de áudio já existe e o runtime já traz o `libmp3lame`. É a melhor relação entre esforço
e entrega logo depois da F4.

Sobre o nome: usei **F4B** em vez de renumerar F5..F9. Renumerar mexeria em README, ROADMAP e
em decisões já escritas que citam "F5/F6" por número, e o histórico ficaria mentiroso para quem
ler depois. A letra sigue a convenção que o projeto já usa (F1a/F1b, F2B..F2E, F6a.1, F6B).

## D-149 — Estimativa passa a ser hora de relógio, com faixa

O `docs/ESTIMATIVAS.md` nasceu de um pedido de conferência em 27/11: as únicas estimativas em
tempo que eu tinha dado eram "4–6 semanas" (port para Windows) e "1,5–2 semanas" (conversor),
ambas nunca executadas, enquanto o trabalho entregue aparece no histórico em janelas de 10 a 50
minutos por item. A partir daqui, fase entra no ROADMAP com **faixa em horas de relógio** —
inclusive porque o que consome a janela não é o código, e sim a decisão (três idas e voltas no
espectro, desenho da revisão, diagnóstico do TagLib).

## D-150 — O fingerprint sai do planejamento; o desempate é humano

Decisão do autor em 27/11, ao revisar o que faltava na F4: **o fingerprint de áudio não é mais
critério de desempate do autotag**. Ele existia para o caso de dois candidatos do MusicBrainz com
pontuação parecida — e esse caso passou a ter solução melhor, a tela de revisão: as duas colunas,
o campo a campo e a pessoa decidindo. Trocar uma dependência cara (módulo `libchromaprint` no
manifesto, mais chave de API do AcoustID) por algo que já está na tela e funciona é a troca certa.

A função fica registrada em **"Funções desejadas, mas ainda fora de planejamento"** no
`ROADMAP.md`, com o ponto de encaixe (`autotagScore`/`rankCandidates`) e a nota de que também
serviria à F5 — qualquer pessoa, inclusive de fora do projeto, pode retomá-la sem arqueologia.

## D-151 — No Alt+3 a escolha é por campo; o disco inteiro espera a escolha do lançamento

A busca do Alt+3 passa a devolver **campos escolhidos a dedo**, não o candidato inteiro: a
tabela mostra `Campo | No arquivo | Encontrado` com uma caixa por linha, marcada de saída só
quando o arquivo não tem nada ali. Aplicar é por campo — corrigir o álbum não obriga a aceitar
o título de uma edição duvidosa —, e o que já existia só muda com marcação explícita.

A busca do **disco inteiro** no lote está implementada na mecânica: uma consulta de lançamentos
por pasta, abertura do lançamento, faixas em memória casadas por título e o mesmo caminho de
consenso/revisão.

O primeiro teste falhou por dois motivos, os dois consertados em **D-152**: o MusicBrainz escreve
`Don’t` com apóstrofo curvo e o arquivo tem o reto — sem dobrar pontuação tipográfica no `norm/v1`,
nenhum título casa; e a ordem dos candidatos trazia o single de 2 faixas antes do disco de 13 —
agora a ordem é pela distância entre o `track-count` e o número de arquivos da pasta, com até
quatro aberturas até um casar por inteiro. Com os dois, o teste deu `13 de 13 título(s) casaram`,
álbum e ano de 2005 gravados. A caixa segue **desligada por padrão e marcada "(em teste)"**: em
pasta parcial (2 de 13) o palpite por tamanho aponta para o single e nada casa, então o recurso
ainda não é o padrão.

## D-152 — A busca por disco escolhe o lançamento pelo tamanho e confere pelos títulos

Três regras fecham o disco inteiro: (1) o `norm/v1` dobra pontuação tipográfica — `Don’t` do
catálogo casa com `Don't` do arquivo —, porque sem isso nenhum título casa e a falha é silenciosa;
(2) os candidatos são ordenados pela distância entre o `track-count` e o número de arquivos da
pasta, e até quatro são abertos até um casar por inteiro; (3) só entra o lançamento em que todos
os títulos da pasta aparecem, e o que o casamento não cobre fica para a revisão. O recurso segue
**opt-in**: em pasta parcial o palpite por tamanho aponta para o single e nada casa.

## D-153 — O app carimba a tag que escreveu, e o hífen do catálogo vira o comum

**Carimbo.** Toda gravação feita pelo app (Alt+3, lote, revisão, desfazer) grava em
`tracks.tag_fixed_at` o `mtime` do arquivo naquele instante (esquema sobe para a versão 2). A
fila do autotag ignora a faixa enquanto o `mtime` do disco for igual ao carimbo: sem isso, rodar
o lote duas vezes na mesma seleção gasta as mesmas 250 consultas para redescobrir o que o app
acabou de gravar. Arquivo mexido por fora muda o `mtime`, a varredura incremental relê e a faixa
volta a ser elegível — o carimbo não é uma lista de exclusão, é uma fotografia. Verificado com um
teste de banco: nunca corrigida → elegível; corrigida e intacta → fora da fila; `touch` → volta.

**Hífen.** O MusicBrainz grava `a‑ha` com hífen tipográfico (U+2010). Mesmo desenho, byte
diferente — e o byte diferente quebra busca, filtro e comparação. Na hora de escrever, nome de
artista e de artista do álbum passam por `wamp::asciiDashes`, que troca U+2010–U+2014 pelo hífen
comum. **Título fica de fora**: ali a pontuação é escolha editorial do catálogo, e normalizar
apóstrofo ou travessão de título seria inventar. O `norm/v1` continua dobrando pontuação para
**comparar**; essa troca é para **gravar**, e são coisas diferentes.

## D-154 — O QoL entrega quatro coisas pequenas e visíveis

A rodada de qualidade de uso (itens 24, 27, 28 e 29 do `BACKLOG.md`) fecha em quatro
mudanças, todas de superfície:

- **Dormir** é um prazo absoluto no menu Reprodução (15, 30, 45, 60, 90 minutos). Ao vencer,
  a faixa atual **termina** e a próxima não começa — cortar música no meio não é dormir, é
  interromper. O item de menu mostra quanto falta ("faltam N minuto(s)") e vira "paro no fim
  desta faixa" quando o prazo chega.
- **"Anunciar ouvindo agora"** fica **desmarcado e desabilitado** quando não há Last.fm nem
  ListenBrainz: caixa cinza marcada dizia o contrário do que acontece. A escolha anterior é
  guardada em memória e volta quando um serviço é ligado.
- **Grade de controle**: campos, combos e botões de diálogo compartilham `min-height: 20px` e a
  mesma folga horizontal. Alturas diferentes por diálogo lêem como descuido.
- **Janela que não corta botão**: os botões do rodapé da Biblioteca recebem a própria largura
  preferida e a janela um mínimo que comporta o rodapé inteiro. Entre cortar o rótulo e não
  deixar encolher, a segunda opção é a que o usuário entende.

## D-155 — Existe uma fila só, e o playback fala com ela (1.1.x)

O código tinha **duas filas**: `MainWindow::pathQueue_` (painel "Na fila", persistido em
`queue/items`, com origem e semente) e `wamp::Playlist::queue_`, resíduo de antes do painel.
Nada jamais enfileirava na segunda, mas era ela que `updateNextUp()`, `playNext()` e o caminho
gapless consultavam. Resultado: a fila aparecia e não tocava — o "próximo" seguia a playlist,
e com a playlist vazia o botão não fazia nada (o early return era `playlist_->empty()`).

A decisão é que **a fila é uma só**: a da janela. O `Playlist` perde a API de fila inteira
(`enqueue`, `dequeue`, `queueFront`, `queueSize`, `queueEmpty`, `queuePosition`,
`removeFromQueue`) e o membro `queue_`; o prefetch, o botão próximo, o fim de faixa e o gapless
passam a consumir `pathQueue_` pela frente, atualizando o painel e a reposição da estação no
mesmo lugar.

Duas consequências de desenho:

- **A fila vale sem faixa atual.** `updateNextUp()` consulta `pathQueue_` antes de exigir playlist
  com faixa corrente, então "próximo" com a playlist vazia toca a primeira da fila em vez de
  não fazer nada.
- **Uma tecla, dois sentidos.** O item do menu da playlist alterna: "Enfileirar" quando a faixa
  não está na fila, "Tirar da fila" quando está — o rótulo agora diz a verdade porque o estado
  é lido da fila real.

O que ficou provado no teste de execução: fila `a, b, c` com playlist `a, b, c` — "próximo"
tocou a, b, c na ordem e o quarto toque voltou à playlist (painel em `Fila (0)`); e, deixando
a faixa terminar, o avanço automático consumiu a fila na ordem, sem toque nenhum.

## D-156 — A avaliação rápida mede fora do player, e tem dois modos

**Contexto.** A análise local só acontece ao tocar (D-116), então uma biblioteca de 7.651
faixas com 1.470 horas acumulava 47 medições — e Rádio local e Humor dependem delas.

**Decisão.** Existe uma avaliação em lote que **decodifica o arquivo fora do player** e
empurra o PCM no mesmo `TrackAnalyzer` da reprodução: nada toca, nada é mutado, o scrobbler
não é acionado e a playlist não muda. Cada faixa é lida em até três janelas (15%, 40% e 65%
da duração), com 20 s cada, e fica a de maior confiança — mais que o piso (40) grava, e a
partir da meta (60) para de tentar.

**Por que 20 s e não 12.** O analisador exige 1024 hops de histórico (~10,9 s) antes da
primeira janela e só publica confiança com 2 janelas: com 12 s a medição saía válida e com
`bpm = 0, confiança = 0`. Com 20 s sobram ~19 janelas, e a mesma pasta passou a medir entre
42 e 91 de confiança.

**Modos.** "Segundo plano" usa 1 thread e roda enquanto o computador é usado; "focado" usa
`n-2` threads. A diferença é só o tamanho do pool — o resto do caminho é idêntico.

**Segurança.** A passada grava em lotes e para sozinha depois de 20 falhas sem nenhuma
medição (foi o que faltou na primeira tentativa, que varreu a biblioteca falhando). A origem
vai no banco (`analysis_source`) e o deslocamento também, o que responde "medido onde" na
Alt+3.

**Consequência.** O banco sobe para a versão 4 e o BPM/tom passa a ter duas procedências
declaradas; a reprodução continua medindo como sempre, e as duas se completam.

**Adendo (10/12) — o teto do modo focado, medido.** A primeira
versão abria `núcleos - 2` decodificadores (dez nesta máquina) e o autor mediu a passada
**mais lenta** que o modo de uma thread. O trabalho não é limitado por CPU: cada faixa custa
abrir arquivo, ler 20 s e rodar FFT; com dez leitores em paralelo o disco vira o gargalo e a
memória disponível (≈ 0,5 GB livres com 8 GB de cache) passa a disputar espaço. A medição seguinte, feita com o medidor do repositório
(`amplia-analysis-bench`, 200 faixas por rodada, duas repetições), corrigiu a conclusão: com a
máquina livre, **1 thread ≈ 328 faixas/min, 4 ≈ 382, 8 ≈ 469, 10 ≈ 483**. O paralelismo ajuda
até oito; acima disso o ganho some e sobra disputa de memória. O teto ficou em **oito**
(chegou a `std::clamp(núcleos - 2, 1, 8)`), o rótulo do modo passou a dizer quantas faixas
rodam em paralelo, e o contador ganhou **faixas/min**, para a comparação ser medida em vez de
sentida.

**Decisão final (10/12) — uma faixa por vez, sem modos.** O autor decidiu que a Avaliação rápida
roda **sempre com uma faixa** (um trabalhador puxando a fila), e que a escolha de modo sai da
tela: é o caminho mais estável e mais seguro, e o ganho do paralelismo medido no medidor
(328 → 470 faixas/min) não se pagou em uso real. O campo `threads` saiu do `BatchPlan`, o
`QThreadPool` fica com um trabalhador, o gancho `AMPLIA_BATCH_ANALYSIS_MODE` foi removido, e o
medidor `amplia-analysis-bench` continua aceitando um número de threads para quem quiser
repetir a comparação. `BatchAnalysis::stop()` também descarta a fila do pool (`QThreadPool::clear`),
para o Parar ser imediato e não segurar milhares de tarefas alocadas.

**Adendo (10/12) — fechar o app com a passada rodando trava; a causa é o pool.** O
`QThreadPool` é filho do `BatchAnalysis` e o destrutor dele espera as tarefas terminarem. Como
o trabalhador é um laço que só sai quando a fila acaba, fechar a janela ficava esperando a
biblioteca inteira (minutos). Agora o destrutor do `BatchAnalysis` marca `cancelled`, limpa a
fila e espera no máximo cinco segundos — o tempo da faixa que já estava sendo decodificada —,
e o diálogo chama `stop()` no próprio destrutor.

## D-157 — A faixa não medida tem motivo, e o motivo é dado

`analysis_state` (0 pendente, 1 medida, 2 não medida), `analysis_note` (chave neutra:
`curta`, `sem música`, `sem batida`, `sem tom`, `confiança baixa`) e `analysis_attempts`
passam a viver na tabela `tracks` (esquema 5). Três razões:

1. **Sem motivo não há o que comunicar.** O diálogo contava "não medidas" e o número morria
   ao fechar a janela; o Alt+3 mostrava dois travessões. Agora a Alt+3 diz "Não foi possível
   medir BPM e tom" com o motivo registrado e a lista de causas comuns, e o fim da passada
   traz a quebra por motivo.
2. **Repetir o impossível não é persistência, é desperdício.** Faixa que falhou duas vezes
   sai da passada normal (`coalesce(analysis_attempts, 0) < 2`); ela volta com a caixa
   "re-medir as de confiança baixa". Foi o que transformava 727 pendentes em trabalho de
   toda abertura.
3. **Chave, não frase.** O banco guarda `sem batida`, não a frase em português: a interface
   traduz, e a mesma chave serve para agrupar e para uma futura tela de "não medidas".

A medição continua sendo `analyzed = 1` com `state = 1` e `note` vazia. Faixa que falha tem
`bpm` zerado na mesma UPDATE, para nunca ficar com número velho ao lado de um motivo novo.

## D-158 — O treino aceita maior e menor; o trabalho duro exige menor

Com 6.924 faixas medidas, a matriz dos sete presets foi calculada de verdade pela primeira
vez: para cada preset, 200 escolhas sobre a biblioteca real, e a comparação das **20
primeiras** (o que se ouve) e das 50 seguintes. Resultado antes da mudança:

| par | top-20 | top-50 | total |
|---|---|---|---|
| Treino × Trabalho duro | **11 de 20** | 31 de 50 | 168 de 200 |
| Dia frio × Pra baixo | 1 de 20 | 13 de 50 | 88 de 200 |

Os dois primeiros eram a mesma estação com nomes diferentes — e o motivo estava no desenho:
os dois exigiam tom menor (0) e a diferença de agitação (90 × 80) não separa, porque o BPM
real se concentrava na mesma faixa. A separação passou a ser o **tom**:

- **Treino**: agitação 95, tom **indiferente** (50), estabilidade 70 (alvo largo), léxico de
  rock/metal/eletrônico/hip-hop/dance/pop. Academia aceita maior e menor.
- **Trabalho duro**: agitação 85, tom **menor** (0), estabilidade 35 (alvo estreito), léxico
  industrial/metal/hardcore/punk/heavy/thrash/nu metal.

O léxico do trabalho duro perdeu `alternative`/`alternativo`: com ele, o preset puxava o mesmo
rock do treino e a separação se perdia de novo (8 de 20 em comum, contra 2 sem ele). Depois:

| par | top-20 |
|---|---|
| Treino × Trabalho duro | **2 de 20** |

A matriz inteira das 20 primeiras ficou praticamente diagonal (o maior valor fora da diagonal
é 2). Distribuição de artistas por estação: 105 a 114 artistas em 200 faixas, o mais repetido
com 8 a 10 — a cota por artista está funcionando.

**Método**: o banco exportado em TSV (caminho, artista, álbum, gênero, ano, BPM, tom, pulos,
execuções, nota), o `radio.cpp` compilado fora do app e o `radioPick` chamado com `blend = 0`
(só clima). Fica no repo como receita, não como número: preset é dado, e o dado muda quando a
biblioteca muda. A primeira medição desta rodada comparou presets com `c_str()` de um vetor
temporário — ponteiro pendurado, número errado; o harness passou a guardar os presets numa
variável antes de medir.

### Adendo D-158 — Estrada, o oitavo preset, com o tom indiferente

O oitavo preset entrou por decisão do autor: "Estrada" — rock de rádio, indie, folk, country —
para uso em viagem, e preparando um eventual empacotamento móvel. A primeira medição dizia
que ele não se sobrepunha a nenhum dos sete, mas esse número veio do harness defeituoso
(ponteiro pendurado) e foi refeito.

| versão | faixas com BPM medido (de 200) | pior sobreposição nas 20 primeiras |
|---|---|---|
| tom 60 (quente), estabilidade 45 | **66** | — |
| tom 60, estabilidade 60 | 60 | 0 |
| tom 60, estabilidade 70 | 67 | 0 |
| **tom 50 (indiferente), estabilidade 60** | **197** | 1 |

O tom quente derrubava a cobertura: o rock medido da biblioteca mora no menor, então a maior
parte das escolhas vinha de faixas ainda não medidas (que entram neutras na conta). Com o tom
indiferente, 197 de 200 têm BPM medido, 115 artistas diferentes, o mais repetido com 7 — e a
matriz dos oito presets continua praticamente diagonal (maior valor fora dela: 2).

Receita final: agitação 60, tom 50, estabilidade 60, léxico rock/indie/alternative/folk/country.

## D-159 — A faixa que não mediu ganha endereço e motivo

O `analysis_state`/`analysis_note`/`analysis_attempts` (D-157) existiam para a interface poder
responder "por que esta faixa não tem BPM?" — e a resposta ficou num lugar só: **Opções ▸
Faixas não medidas…**, que lista as faixas agrupadas pelo motivo gravado, com a contagem em
cada grupo e o número de tentativas no tooltip. O motivo é chave neutra no banco (`curta`, `sem
música`, `sem batida`, `sem tom`, `confiança baixa`) e a tradução mora na interface, numa
tabela `QT_TRANSLATE_NOOP` — `translate()` com texto variável não entra no catálogo do lupdate,
foi o que deixou as frases em português na primeira passada.

A saída é **"Re-medir estas"**: zera `analysis_attempts` e `analysis_state`, devolvendo todas à
fila da próxima avaliação. Sem isso, a faixa que falhou duas vezes sairia de cena para sempre
sem que ninguém pudesse discordar do veredito da máquina.

Nada muda na tabela de 11 colunas: a lista é um diálogo próprio, abre no menu e fecha. A
contagem não aparece no rótulo do menu de propósito — seria uma varredura do banco a cada
abertura de menu; dentro do diálogo, que é aberto sob demanda, ela sai de graça.

## D-160 — A estação mora na fila, e a fila se mostra

O relato: "com a lista toda atualizada a rádio ficou mais agradável, porém as músicas que serão
tocadas não vão pra fila… o painel da fila estava aberto e vazio, tocando a partir do menu de
rádio local". A estação estava certa; o que faltava era o caminho até a fila. Três causas, três
consertos:

1. **O painel fechava sozinho.** `startHumorStation`/`startRadioStation` chamavam
   `queuePanel_->setVisible(true)`, mas o `refreshQueuePanel()` seguinte reaplicava a
   preferência salva (`ui/queueVisible`) e escondia a caixa no mesmo instante. Agora começar
   uma estação marca `queuePanelUserHidden_ = false` — abrir a fila é parte de começar a
   estação, não um efeito colateral.
2. **Tocar no nó não alimentava a fila.** Na Rádio local, "Tocar" chamava
   `playSelectionRequested`, que toca a linha escolhida e mais nada: a fila ficava vazia e a
   estação morria ali. Agora, nesse nó, "Tocar" começa a estação **a partir da linha** (ou da
   faixa tocando), igual ao que o Humor já fazia. O quarto botão, "Tocar estação dessa música",
   fica escondido nesse nó — dois botões com o mesmo efeito só confundem.
3. **A fila restaurada perdia a estação.** `stationRunning_`/`stationSeedPath_` viviam só na
   memória: depois de reabrir o app, a fila voltava com origem 2 e ninguém repunha quando ela
   esvaziava. Agora `saveSettings` grava `station/kind` (`radio`/`humor`) e `station/seed`, e
   `loadSettings` os devolve quando a fila restaurada tem entradas de estação.

O aviso pedido no divisor entrou junto: com a estação andando e a fila vazia, o cabeçalho passa
a dizer "Na fila (0) — a estação repõe as próximas quando esta lista terminar." — a informação
aparece onde o usuário está olhando, sem depender da Biblioteca aberta.

Escolher uma faixa na Biblioteca (`playFromLibrary`) desliga `stationRunning_`: a fila continua
valendo, mas o aviso "a estação repõe" deixaria de ser verdade.

### O que veio depois do primeiro corte

O teste do autor achou o defeito que importa: tocar a estação **acrescentava as faixas dela ao
fim da playlist**. A causa é antiga e não era da estação — `MainWindow::openPath` termina com
`if (index == kNone) index = playlist_->add(native)`, comportamento herdado de "abrir um arquivo
põe o arquivo na lista". Para a estação, isso é errado por princípio: a fila é o lugar do que
não é do usuário. `openPath` ganhou `addToPlaylist` (padrão `true`, para não mudar "Abrir"), e os
caminhos da estação e da fila passam `false`: tocar não muda a playlist de ninguém, e quando a
faixa não está nela o `current` vai para `kNone` em vez de ganhar uma linha.

O aviso do divisor também estava condicionado a fila vazia — com 17 faixas na frente ele sumia,
que é justo quando a dúvida aparece. Agora, com a estação andando, o cabeçalho diz "Na fila
(%1) — estação em andamento, as próximas são escolhidas por ela", e vazio diz que a estação
repõe.

E o par de botões ficou com papéis distintos, que era a dúvida: no nó da Rádio local, **Tocar**
começa a estação e toca; **Enfileirar** enche a fila com ela **sem tocar**. Fora do nó, os dois
seguem como sempre foram (tocar a seleção / pôr na fila).

**Adendo (11/12) — o último furo do guard era o gapless.** `MainWindow::applyGaplessTrackChange`
(`src/ui/main_window.cpp:2845`) procurava a faixa na playlist e, quando não achava, fazia
`playlist_->add(native)`: uma emenda gapless vinda da estação **acrescentava a faixa ao fim da
playlist**. Encontrado ao conferir a INI depois de um teste: duas entradas a mais (baseline
1391 → 1393), a última delas a faixa que estava tocando. Agora, quando o índice é `kNone`, o
current vai para `wamp::Playlist::kNone`, a lista é reconstruída sem seleção e nada é
acrescentado. As duas entradas de teste saíram da INI (1391).

## D-161 — O dataset sai por arquivo, e a herança entra com 70% da confiança

A F5 começou pelo lado que não depende de rede: **exportar** o que foi medido aqui e
**importar** o que outra pessoa mediu, os dois por arquivo escolhido a dedo. O formato é o de
`docs/COMPARTILHAMENTO.md` §3, agora implementado em `src/library/src/share.cpp` (puro: linha,
parser, sanidade, consenso) e nas duas pontas do banco (`TagCache::shareExport` /
`TagCache::shareImport`).

Decisões que o código fixa:

- **Só `analyzed = 1` sai.** Herança recebida não se re-exporta — senão o dataset vira telefone
  sem fio, e o mesmo número volta com cara de medição nova.
- **A chave é conferida dos dois lados.** Exportar recalcula `workKey` a partir do texto da
  faixa; importar recalcula a partir do que a linha diz e recusa quando não casa. Um arquivo
  adulterado não grava medição em outra obra.
- **A medição local nunca é sobrescrita**, e a herança entra como `analyzed = 2` com
  `confidence × 0,7` — ponto de partida, não resultado. Tocar a faixa mede e substitui.
- **Casamento exige duração.** Mesma chave e `|Δ| ≤ 3 s`; duas gravações da mesma obra com
  durações diferentes não se contaminam.
- **Consenso pela soma de `measurements`**, empate pela confiança média, novo empate pelo menor
  BPM — a mesma regra que o documento já fixava.
- **Escopo é escolha explícita**: a biblioteca inteira ou o artista que estiver filtrado na
  Biblioteca naquele momento (é o que o usuário está vendo; pedir para digitar de novo seria
  hostil).
- **Manual, sem rede.** Nada de download automático nesta versão: o app não ganha dependência
  de serviço para funcionar, e o formato é validado justamente por esse caminho.
Uma nota de escala que o teste pegou: o banco guarda `bpm_confidence` em **0–100** (é o número que a
interface mostra como “%”), e o arquivo usa **0–1**, como o formato define. A conversão acontece nas
duas pontas de `shareExport`/`shareImport` — sem ela, a exportação descartava tudo em silêncio por
"confiança fora da faixa".

E um segundo, que só apareceu no app e não no teste isolado: `std::stod` respeita `LC_NUMERIC`, e o
processo roda com locale de vírgula decimal (pt_BR). "0.5" lia como `0` e o parser recusava a
linha — todo arquivo importado sairia "ilegível" numa máquina em português. `parseDouble` passou a
usar `std::from_chars`, que é independente de locale, e o teste ganhou um caso que troca
`LC_NUMERIC` antes de ler.
O mesmo vale na escrita: `snprintf("%.3f")` também segue `LC_NUMERIC`, e a primeira exportação
saiu com vírgula ("115,"). `formatDecimal` passou a usar `std::to_chars`, e o teste confere que o
arquivo exportado não tem vírgula nem em pt_BR.
A importação foi revisada com olho de segurança, e o resultado está em
`docs/COMPARTILHAMENTO.md` §9: o arquivo não executa código, não escreve fora do banco, não
injeta SQL (tudo é `prepare` + `bind`), não apaga linha (o `UPDATE` da herança toca seis colunas)
e agora recusa arquivo acima de 32 MiB, com NUL (binário) ou com mais de 2 milhões de linhas —
antes disso, um arquivo escolhido a dedo podia ser um dispositivo ou um gigante e consumir memória
antes de qualquer validação. O teste ganhou linha "com cara de SQL": ela é dado, não código, e a
chave que não casa com o próprio texto é recusada.
Uma linha de comportamento que o teste da pré-visualização fechou: **reimportar o mesmo arquivo não herda
duas vezes**. Faixa com `analyzed = 2` (herdada) conta como “já medida aqui” na segunda passada, então a
prévia mostra zero a herdar e a importação não toca em nada. A alternativa — deixar um arquivo novo
sobrescrever a herança antiga — foi descartada porque transformaria a importação numa atualização
silenciosa do que o usuário já vê na biblioteca; se ele quiser o valor novo, re-mede a faixa.

## D-162 — Texto de fora não vira marcação

Tag de arquivo e nome de caminho são **dado**, não instrução: nenhum dos dois pode virar HTML na
tela. O Qt interpreta texto que *parece* marcação em `QLabel` e `QMessageBox` (detecção
automática), então um álbum chamado `<b>x</b>` saía em negrito e um `<img src="file:///…">` fazia
o Qt abrir um arquivo local só para desenhar. Não há script nesse caminho (`javascript` não roda) e
não há rede (`http` não é buscado), mas o desenho errado é gratuito de evitar: onde texto de fora
entra em rótulo — caminho no Alt+3, nome do disco no autotag, mensagem com nome de arquivo e o
aviso da revisão — o formato passou a ser `Qt::PlainText`. A regra vale para rótulo novo também:
se o texto não é literal de tradução, ele é texto puro.

Junto veio o teto de **200 mil obras** por arquivo importado: cada obra vira linha da
pré-visualização e decisão em memória, e um arquivo hostil de 32 MB com 200 mil obras gastaria
centenas de MB antes de o usuário ver qualquer coisa. Testado com 200.001 obras: a leitura recusa
antes do parse ("Arquivo com obras demais para ser um dataset de análises.").

## D-163 — A importação deixa recibo, e o desfazer não rebaixa o que foi medido aqui

Herdar BPM e tom é uma aposta emprestada: enquanto a faixa não toca, a Rádio local e o Humor
usam um valor de outra máquina. Se o arquivo estiver errado para o gosto de quem importou, a
única saída era remedir faixa por faixa. Agora cada importação **grava o recibo**: o cabeçalho
(`share_imports`: arquivo, data, quantas obras herdou) e, por faixa tocada, o estado **anterior**
(`share_import_items`: `analyzed`, `bpm`, `key_pc`, `key_major`, `bpm_confidence`,
`analysis_source`) junto do valor que a herança escreveu. É o esquema **6**; o registro roda
dentro da mesma transação da importação — ou entra inteiro, ou nada entra.

O desfazer é **condicional por faixa**, não cego: só devolve a faixa se ela ainda estiver como a
herança deixou (`analyzed = 2`, `analysis_source = 'shared'` e o mesmo BPM gravado). Se ela foi
medida aqui nesse meio-tempo — ou se outra importação passou por cima — o desfazer **preserva** a
medição daqui e conta a faixa como "já medida". Desfazer não é rebaixar trabalho local: o recibo
é do que a importação fez, não um botão de "volte no tempo" para o banco inteiro. Ação em
**Opções ▸ Desfazer importação de análises…**, desfazendo a mais recente (o recibo guarda a
anterior para quem quiser investigar a mão), com confirmação que diz o arquivo, a data e quantas
obras seriam devolvidas.

Decisões menores que vêm junto: a importação **não é atualização silenciosa** (reimportar o
mesmo arquivo não herda de novo, porque `analyzed = 2` já conta como "medida aqui" — D-161); o
desfazer apaga o recibo depois de usá-lo, para o botão não prometer duas vezes a mesma volta; e
o nome guardado é o **nome do arquivo**, não o caminho — caminho de outra máquina não é dado
desta biblioteca. Teste de núcleo em `tests/share_preview_test.cpp` cobre importar, ver o
recibo, desfazer (volta a `bpm = 0`, `key_pc = -1`, `bpm_confidence = 0`) e a segunda tentativa sem
efeito.

## D-164 — Um critério só para a avaliação de BPM e tom (11/12)

A pergunta do autor foi simples: **"ainda não foi alinhado o critério pra não reavaliar certas
faixas, certo?"**. Estava certo — as regras existiam espalhadas entre o lote e a reprodução, e
nem sempre concordavam. Agora é uma regra:

1. **Medida com confiança ≥ 40%** (piso de `analysis/minConfidence`) sai da avaliação para
   sempre. Só volta por pedido explícito: "Re-medir também as faixas com confiança baixa" na
   janela de avaliação, ou "Re-medir estas" em Opções ▸ Faixas não medidas.
2. **Duas tentativas, contadas em qualquer caminho.** Ao tocar, a tentativa conta uma vez por
   reprodução (o laço roda a cada 5 s; sem esse cuidado as duas vidas acabariam em dez
   segundos) e o motivo é gravado — antes a reprodução não contava nada e a faixa de introdução
   falada era sondada em toda play, sem aparecer na lista.
3. **A faixa que falhou duas vezes sai da passada automática** e passa a viver em Opções ▸
   Faixas não medidas, com o motivo (`curta`, `sem música`, `sem batida`, `sem tom`,
   `confiança baixa`, `manual`). É de lá que se dá outra chance.
4. **Uma medição boa não é desfeita por uma leitura ruim posterior**: se a faixa já está
   medida, `saveTrackAnalysis` sai antes de tentar de novo.
5. **Faixa de até 20 segundos** é curta para a janela de leitura; o lote a marca assim na
   primeira tentativa.
6. **"Não medir esta faixa"** (botão no Alt+3) grava `analysis_state = 3` e
   `analysis_note = 'manual'`, com `analysis_attempts` no mínimo 2: a faixa nunca entra na
   passada, nem com a re-medição ligada, e aparece na lista das não medidas com o motivo
   `manual`. A exclusão fica **fora** do `OR` de re-medição na consulta — dentro dele, a
   precedência do SQLite anularia o filtro.

O critério está escrito **na tela**: a janela de avaliação ganhou "Como funciona:" com os
quatro marcadores, e os painéis da Rádio local e do Humor trocaram o "i" de 18 px por um link
sublinhado **"Como a medição funciona"** — na prática o glifo pequeno passou despercebido
("pessimamente destacado", nas palavras do autor), e o link abre uma caixa com o que é medido,
para que serve, como medir a biblioteca inteira sem som (~25 min para 7.600 faixas) e o critério
completo, com o botão "Abrir a avaliação…".

## D-165 — A fila divide a altura com a playlist, e Alt+clique tira a faixa (11/12)

Com a estação enchendo a fila, o autor viu **"Na fila (19)"** com **nove** linhas na tela e
pediu três coisas de uma vez: rolar até todas, deixar de ter altura fixa e poder remover com
`Alt+clique` em vez de só pelo menu.

1. **Divisor vertical** entre a lista e a fila (`QSplitter`, `split_` em
   `src/ui/main_window.cpp`): as duas ficam com **cinco linhas visíveis como piso**
   (`rowHeight * 5`, com `rowHeight = max(18, fontMetrics().height() + 8)`) e a altura é
   escolhida arrastando. O teto de 96 px da fila (`queueList_->setMaximumHeight(96)`) saiu;
   a lista rola quando tem mais do que cabe. A escolha é persistida em
   `playlist/queueSplit` (dois inteiros, em `saveSettings`/`loadSettings`), e `splitterMoved`
   agenda o salvamento — sem isso a divisória voltava ao meio a cada abertura.
2. **`Alt+clique esquerdo` na playlist remove a faixa** (era enfileirar, herdado do JTFE do
   Winamp). Enfileirar passou a ser só pelo menu da linha, pelo `Alt+clique` na janela de
   busca e pelo arrasto até a fila. O menu diz o atalho: "Remover da playlist (Alt+clique
   esquerdo)"; o rótulo antigo "Enfileirar (Alt+clique esquerdo)" virou "Enfileirar".
3. Documentação acertada nos dois idiomas: `README.md` (§ "A playlist"/"The playlist" e
   "Ir para a faixa"), `help/ajuda-pt.md`, `help/ajuda-en.md` e a linha do `docs/ROADMAP.md`
   que anunciava o atalho.

## D-166 — `Alt+clique` mexe na fila, não na playlist (11/12)

No dia seguinte à D-165 o autor viu o resultado e voltou atrás: **"o alt+clique esta removendo
itens da playlist (acredito que foi o que eu pedi, mas foi erro meu) o correto deveria ser
remover da fila"**.

Regra final: `Alt+clique esquerdo` numa linha **enfileira** a faixa e, se ela **já está na
fila**, tira (`toggleQueue`). A playlist só perde linha por `Delete` ou pelo menu — um
modificador que apaga linhas sem confirmação, ao lado de outro que enfileira, era alto demais
para o mesmo gesto. O menu da linha volta a dizer "Enfileirar (Alt+clique esquerdo)" e
"Remover da playlist" sem atalho; `docs/ROADMAP.md` e as duas ajudas acompanham.

O divisor da fila (D-165) fica como está: altura arrastável, cinco linhas de piso e rolagem
para o resto.

## D-167 — O gutter da fila conta os itens da fila

O painel "Na fila" usa o mesmo `PlaylistDelegate` da playlist, mas o delegate guarda a
contagem de faixas para decidir quantos dígitos cabem no gutter do número — e a fila
passava a contagem da **playlist**. Com 9 itens o gutter ficava do tamanho de um dígito,
e o décimo era pintado como `0` (o número é desenhado alinhado à direita e cortado à
esquerda).

- A fila ganhou **delegate próprio** (`queueDelegate_`), alimentado com
  `pathQueue_.size()` em `refreshQueuePanel()` — a mesma regra da playlist, agora com a
  contagem certa. Conferido com a estação de 19 faixas: `10` a `19` aparecem inteiros.

## D-168 — Ganchos de teste com duas chaves, e nenhum na release

Os 63 ganchos de ambiente (`AMPLIA_OPEN_*`, `AMPLIA_TEST_*`, `AMPLIA_START_STATION`,
`AMPLIA_BATCH_*`, `AMPLIA_EXPORT_SHARE`, `AMPLIA_MARK_UNMEASURED`…) existiam em toda
build, esperando só a variável. Isso já custou caro duas vezes nesta bancada: música
tocada em volume alto por um gancho esquecido e um `AMPLIA_TEST_XWAYLAND_OFF` herdado
que trocou o backend sozinho.

Agora são **duas chaves**, e as duas precisam valer:

1. **Build com `-DAMPLIA_TEST_HOOKS=ON`** (`AMPLIA_TEST_HOOKS=1 ./scripts/build-flatpak.sh`).
   Desligado — o padrão — a macro `AMPLIA_TEST_HOOK(nome)` vira `false` no
   pré-processador: o corpo do gancho não é compilado e o nome da variável não entra no
   binário. A release não tem como obedecer a nenhum deles.
2. **`AMPLIA_TEST_TOKEN=<token>`**, com `token = primeiros 16 hex de sha256(commit completo)`.
   O build Flatpak não tem `.git` no sandbox, então o script calcula o token e o passa
   por `-DAMPLIA_TEST_TOKEN=…`; fora do sandbox o CMake calcula sozinho.

O token sozinho não liga gancho nenhum, e o gancho sozinho (script antigo, ambiente
herdado) também não — conferido nas três combinações com `AMPLIA_OPEN_HELP`.

- **Não é segurança**: quem tem o fonte e a build calcula o token em um comando
  (`git rev-parse HEAD | tr -d '\n' | sha256sum | cut -c1-16`). A fechadura serve para
  acidente, script velho e build publicada — não para atacante.
- A regra fica **comentada em `src/ui/test_hooks.h.in`**, de propósito fora do README, como
  o autor pediu: quem for revisar ou desenvolver em cima encontra a explicação no código
  e consegue reproduzir o token da build que está testando.
- Os 9 ganchos de diagnóstico (`AMPLIA_LANG`, `AMPLIA_*_LOG`, `AMPLIA_DEBUG_*`) ficam de
  fora: não tocam áudio, não alteram banco nem janela.

## D-169 — Os quatro pacotes Linux saem do mesmo AppDir, construído em Debian 12 com Qt 6.8.3

**Data:** 12/12/2026. **Contexto:** R2.1 pede AppImage, `.deb`, `.rpm` e portátil
`.tar.gz`, e a promessa da série R é "o mesmo Amplia em qualquer Linux".

- **A base é Debian 12, não Ubuntu 22.04.** O código usa a API de canais do FFmpeg 5
  (`ch_layout`, `AVChannelLayout`); o FFmpeg 4.4 do Ubuntu 22.04 não compila o
  `decoder_ffmpeg.cpp`. O Debian 12 traz FFmpeg 5.1, CMake 3.25 e glibc 2.36 (praticamente
  o alvo 2.35 do roadmap).
- **O Qt é o 6.8.3 do aqtinstall, não o do apt.** O Qt do Debian é antigo demais para o
  projeto; o do aqt é a mesma série LTS que o Flatpak usa e é a única peça fora do apt.
- **GCC 12 não tem `std::chrono::clock_cast`.** `src/core/src/file_info.cpp` ganhou um
  caminho alternativo por `#if` que só usa `clock_cast` quando a biblioteca oferece; o
  Debian 12 usa a conversão por `duration_cast`.
- **Um único AppDir para os quatro formatos.** `scripts/package-linux.sh` monta o AppDir
  com Qt, FFmpeg, TagLib, SQLite, systemd e PipeWire, e cada formato é só o envelope:
  AppImage (`linuxdeploy --output appimage`), `.tar.gz` (o AppDir com um wrapper),
  `.deb`/`.rpm` (o mesmo AppDir em `/opt/amplia` + wrapper em `/usr/bin/amplia`, via
  **nfpm**). Nada de dependência de Qt ou FFmpeg do sistema — o pacote é autossuficiente.
- **O que o linuxdeploy não pegou sozinho, e por quê:** os plugins de plataforma do Qt
  (o plugin-qt copiou só os `iconengines`), `libxcb-cursor`/`libxcb-icccm`/`libxcb-keysyms`
  (o linuxdeploy trata `libxcb-*` como biblioteca do sistema) e `libwayland-client`/
  `-cursor`/`-egl`. Copiar só o plugin e deixar a família xcb vir do sistema dava erro de
  **versão de símbolo** (`Qt_6.11 not found`) porque o `libQt6XcbQpa` do host era 6.11
  contra o Qt 6.8 empacotado. A regra que ficou: **todo `libQt6*.so.6` e toda a família
  xcb/wayland vêm do Qt/deb empacotado**, nunca do host.
- **Verificação:** o AppImage abre em Wayland e em XWayland e toca. Durante o teste, uma
  instância antiga (processo com o nome `AppRun`, que é o link do AppImage) continuou
  escutando o socket de instância única e as execuções seguintes saíam em silêncio com
  código 0 — o comportamento está certo, o "defeito" era a instância anterior viva.
  Fica a lição de teste: `ss -xlp | grep Amplia.instance` antes de concluir que o
  binário não abre.

## D-170 — Atualizações dentro do app: o app baixa e confere, quem troca é um ajudante

O pedido chegou em 13/12 (m26094): um botão que consulta a última release, baixa e **permite
instalar**, com aviso e confirmação — sem auto-executar nada. O desenho não existia no projeto;
o que havia era o bundle Flatpak a ser baixado à mão em cada versão.

**Decisões:**

1. **Consulta pela API pública** (`releases/latest`, sem autenticação; 60 consultas/hora por IP,
   sobra folga) e comparação **numérica** de versão — comparar `tag_name` como texto faria
   1.3.10 parecer anterior a 1.3.9.
2. **Integridade antes de instalar**: o release passa a publicar `SHA256SUMS`, e o app confere
   **tamanho e hash** do arquivo baixado. Isso protege contra download truncado ou adulterado em
   trânsito, não contra release comprometido no GitHub — para esse caso a assinatura (minisign)
   fica registrada como evolução, não como requisito desta rodada.
3. **O app não se substitui em execução**: encerra pelo caminho normal (salvando playlist, fila,
   volume e posição) e um **script ajudante** em `/tmp` espera o PID desaparecer (teto de 30 s),
   guarda o arquivo atual como `.bak-<versão>`, troca pelo novo, marca +x e reabre. A falha
   restaura o `.bak` e registra em `update.log`. Nada de `kill -9`: perder estado do usuário para
   ganhar dois segundos não se paga.
4. **Por formato, o caminho nativo de cada um** (decisão do autor, m26097):
   - **AppImage**: troca o próprio arquivo (é o único formato em que isso é correto), usando
     `APPIMAGE` como caminho de origem.
   - **.deb / .rpm**: o download vai para o **instalador gráfico** do sistema — `xdg-open` abre
     Software/Discover e o usuário vê o que instala. **Sem `pkexec`/`sudo` pelo app**: instalar
     comando de root a partir da própria aplicação é o tipo de conveniência que não vale o risco.
   - **.tar.gz**: revela o arquivo na pasta; substituir sozinho quebraria bibliotecas vizinhas.
   - **Flatpak**: não pode se substituir de dentro do sandbox; mostra `flatpak update`. Com
     Flathub ou repo próprio, o Flatpak atualiza em segundo plano e o botão só informa.
5. **"Depois" não perde o download**: arquivo e versão ficam em preferência
   (`update/pendingVersion|Path`) e a ação do menu vira "Instalar a atualização baixada (X.Y.Z)".
6. **Falha de rede nunca bloqueia**: sem resposta, a janela diz que não foi possível verificar e o
   app segue.

**Não entra nesta rodada:** assinatura minisign, canal beta, e download automático em segundo
plano. **Ordem (autor, m26097):** não é a próxima tarefa; vai junto de outra atualização
relevante. Especificação operacional no item 43 do `BACKLOG.md`, plano em **R2.1j**.

**Implementação no Windows (14/12/2026, commit `1705ef6`):** o instalador `.exe` baixado é
executado pelo ajudante depois do encerramento normal com `/VERYSILENT`; o portátil extrai o
zip sobre a pasta do exe preservando `data\`. `SHA256SUMS` já era gerado por
`build-windows.ps1` e agora também por `build-packages.sh`. Testados consulta/atualizado,
aviso pendente e confirmação; falta o download/instalação contra uma release real e validar
os ajudantes Linux.

## D-171 — Compartilhar gosto e pesos por PR agora, serviço de hospedagem depois

O autor perguntou onde guardar os dois tipos de contribuição da F6 — os **pesos** (preset de
humor com nome e autor, já desenhado na seção 6 do `COMPARTILHAMENTO.md`) e o **gosto** (resumo
agregado do que a biblioteca e o uso dizem) — e se o fórum do repositório ajudaria. Decidiu
(13/12): **PR por enquanto**, com a previsão de um serviço de hospedagem conforme a base crescer
e a ação se fizer necessária.

**Decisões:**

1. **PR de arquivo é o transporte**, num repo irmão `amplia-dados` (CC0-1.0, CI próprio). Diff
   revisável, validação antes do merge, URL estável e o PR como registro de consentimento.
2. **Issue/attachment não serve como transporte**: o upload de anexo só existe pela interface
   web, sem API documentada para comentário, e não há índice para o app ler. As **Discussions**
   ficam para conversa e vitrine — quando houver público (no anúncio da próxima versão, não
   antes).
3. **O app lê `index.json` gerado pela CI** (id, `sha256`, estatísticas) e baixa só o arquivo
   escolhido: uma consulta, sem esbarrar no limite de 60/hora da API anônima.
4. **Serviço previsto, não construído**: Worker + R2/D1 recebendo o mesmo arquivo, com validação
   e exportação noturna para o repositório, mantendo o dado público. O app aponta para uma **URL
   de diretório configurável**, para a troca não exigir release. Gatilho: revisão manual de PR
   virando gargalo, ou o envio em um clique sendo o que destrava a adesão.
5. **Anonimato por construção** no gosto: `id` aleatório, mês como único dado temporal, faixas
   grosseiras de BPM/pulo/horas, nada de artista, título, caminho ou máquina; texto completo
   mostrado antes do envio e aviso de que é público e permanente. Especificação em `gosto/v1`
   (seção 11 do `COMPARTILHAMENTO.md`).
6. **A F6 é a porta da 2.0** (autor, 13/12): pesos e gosto são o primeiro recurso que só vale a
   pena com gente suficiente usando — e que depende da distribuição (Windows, Flathub,
   atualizador) já estar pronta.

**Adendo (13/12) — nível 1 e nível 2 juntos, contagens em vez de datas.** O autor corrigiu o
desenho: o arquivo carrega **os dois níveis** (agregado e artistas), com artistas **ligados por
padrão** e o texto à vista; e, no lugar de datas de reprodução/pulo, apenas os **números**
(`total reproducoes`, `total pulos`, `total horas`). Título de faixa fica fora do v1. Contagens
exatas tornam cada arquivo mais único que baldes — risco aceito e registrado no aviso do
diálogo. O resumo vira `HumorPreset` derivado (seção 12 do `COMPARTILHAMENTO.md`), com o nível 2
como bônus de pontuação e sementes da Rádio local.

## D-172 — O port do Windows entra pela camada de plataforma, com andaime escrito e spike pendente

O Windows é o próximo degrau do alcance (D-171: a comunidade é o produto). Em vez de
começar pelo build e descobrir depois as dependências de sistema, a separação foi feita
**primeiro** — o mesmo commit deixa o Linux idêntico (AppImage, `.deb`, `.rpm` e Flatpak
compilam a mesma árvore) e escreve o caminho do Windows ao lado das costuras.

### O que virou costura

* **Áudio**: `IAudioOutput` (`src/core/include/wamp/audio_output.h`) é a interface de
  sempre. `makeDefaultAudioOutput()` (`src/core/src/audio_output_factory.cpp`) escolhe
  `makePipeWireOutput()` no Linux e `makeWASAPIOutput()` no Windows. O WASAPI
  (`src/core/src/wasapi_output.cpp`) usa **modo compartilhado** — em exclusivo, qualquer
  outro app tocando derruba o nosso, e o mixer do Windows já entrega o formato do
  dispositivo — com `AUDCLNT_STREAMFLAGS_EVENTCALLBACK`, buffer de **30 ms**, thread
  "Pro Audio" e silêncio explícito na pausa (senão o medidor congela em vez de cair).
  Fora do escopo, documentado: **troca de dispositivo padrão no meio da música** exige
  reabrir o stream; reiniciar o player resolve, e é o mesmo comportamento que o
  PipeWire tem hoje quando o sink some.
* **Controles de mídia**: `wamp::IMediaServer` (`src/platform/include/wamp/media_server.h`)
  com os `MediaHooks` que a interface já preenchia. `MprisServer` continua no Linux;
  `src/platform/src/smtc_server.cpp` implementa o **SMTC** por C++/WinRT
  (`ISystemMediaTransportControlsInterop::GetForWindow`), com `ButtonPressed` e
  `PlaybackPositionChangeRequested`. O SMTC nasceu no Windows 10 e é mais pobre que o
  MPRIS (sem seek contínuo, sem metadados livres) — o que importa está lá: barra de
  mídia, teclas multimídia e a tela de bloqueio.
* **Avisos do compilador**: `amplia_warnings()` no `CMakeLists.txt` troca
  `-Wall -Wextra` por `/W4 /permissive-` no MSVC, porque `-Wall` no MSVC é `/Wall` e
  avisa de cabeçalho de sistema.

### Dependências e instalador

* **Qt 6.8 binário pré-compilado** (instalador oficial ou aqt), não vcpkg: compilar o
  `qtbase` no vcpkg passa de uma hora e é onde builds de Windows morrem.
* **FFmpeg, TagLib, SQLite, cppwinrt por vcpkg** (`vcpkg.json` na raiz). O `CMakeLists.txt`
  cria aliases com os nomes do Linux (`PkgConfig::FFMPEG|TAGLIB|SQLITE3`) para os alvos
  de baixo não terem dois caminhos.
* **Inno Setup 6**, com `PrivilegesRequired=lowest` e instalação em
  `%LOCALAPPDATA%\Programs\Amplia` — **sem UAC**, e é essa escolha que deixa o
  atualizador (D-170) trocar arquivos sem elevação.
* **Assinatura de código fica para quando houver certificado**: sem ela o SmartScreen
  mostra "editor desconhecido" na primeira execução. O gancho (`AMPLIA_SIGN_CERT`) já
  está no script; o custo do certificado EV não foi autorizado.
* **O atualizador entra junto com o Windows** (D-170), não depois: sem ele, cada
  correção no `.exe` vira reinstalação manual na mão do usuário.

### O que está escrito e o que **não** está provado

Escrito: `media_server.h` + adaptador, `smtc_server.h/.cpp`, `wasapi_output.cpp`,
`audio_output_factory.cpp`, o `if(WIN32)` dos CMakes, o `.ico` (gerado do SVG por
ImageMagick), `amplia.manifest.in` (PerMonitorV2 e caminhos longos), `amplia.rc.in`
(versão vinda do `project(VERSION)`), `amplia.iss`, `vcpkg.json`, preset `windows` no
`CMakePresets.json`, `.github/workflows/windows.yml` e `scripts/build-windows.ps1`.

**Nada disso passou pelo MSVC.** O `.cpp` do SMTC e o do WASAPI têm o aviso no
cabeçalho e a razão é honesta: escrever sem compilar é o que dá para fazer sem
Windows na mão; o spike é quem valida. O roteiro completo — ambiente, ordem, erros
esperados, armadilhas (DLLs do vcpkg, `QT_PLUGIN_PATH`, caminho UNC do
`cassio_arquivos`) — está em **`docs/WINDOWS.md`**, escrito para ser retomado do
login no Windows sem depender desta conversa.

**Pronto quando:** `.\scripts\build-windows.ps1` gera `dist\Amplia-x.y.z-x86_64-setup.exe`,
o `.exe` toca a biblioteca do `cassio_arquivos` (mesmo banco, mesmos presets), o SMTC
mostra título e artista, e a VM limpa abre o app sem Qt instalado.

### Adendo (13/12/2026) — o spike aconteceu

A árvore compilou com MSVC, os dez testes do `ctest` passaram e o `.exe` tocou a
biblioteca do `cassio_arquivos`; o instalador e o portátil foram gerados e conferidos
(`setup.exe` 24,2 MB, portátil 31,5 MB, ambos no `SHA256SUMS`). O desenho não mudou; o
que o spike acrescentou foi a lista de armadilhas reais em `docs/WINDOWS.md` §8 — espaço
no caminho quebra o link do vcpkg, modo manifesto precisa de `-DVCPKG_INSTALLED_DIR`,
`/utf-8` no MSVC, `TagEditor` fechando o `FileRef` antes de reler, extensão preservada no
temporário, BOM UTF-8 nos `.ps1` e Inno Setup por usuário.

Naquele momento seguiam **abertos**: a taxa de amostragem (o `WasapiOutput` aceita a taxa
do mix e o motor é fixo em 48 kHz — recusar ou reamostrar), a alocação do buffer mono no
laço de render (pré-alocar em `start()`), a validação visual dos botões do SMTC numa
barra de mídia real, a CI Windows (a única execução, em `e895311`, falhou no *Configure*)
e a assinatura de código.

### Adendo (14/12/2026) — build final e o que ficou aberto

A build final local é o commit `537131e`: `ctest` 11/11, o `.exe` toca a biblioteca, os
artefatos de instalador e portátil são gerados e conferidos (tamanhos e SHA-256 em
`docs/WINDOWS.md` §8), o instalador instala/desinstala em silêncio e o portátil cria
`data\` ao lado do executável. A taxa de amostragem foi resolvida em 14/12 com o stream em
48 kHz float estéreo e `AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM`; o estado detalhado está em
`docs/WINDOWS.md` §4 e em `docs/ANDAMENTO.md`.

Seguem abertos: a publicação da release Windows (ainda não publicada), a validação visual
do SMTC numa barra de mídia real, a CI Windows em runner real, o
auto-update contra uma release real, a VM limpa, o DPI/multimonitor físico, a troca de
dispositivo de áudio em tempo real (o backend atual não trata — reiniciar o player
resolve) e o buffer mono de `scratch` (pré-alocar em `start()`; hoje o motor é sempre
estéreo). A assinatura de código foi descartada por decisão do autor (m06862).

### Adendo (14/12/2026) — a 1.3.2 publicada com o Windows

O autor decidiu (m39692) que o port do Windows sai **como 1.3.2 mesmo**, sem subir número: até
ali ninguém tinha baixado os pacotes Linux, então republicar não é perda. A tag `v1.3.2` foi
movida para o HEAD (que já tinha o port e a documentação alinhada) e a release v1.3.2 foi
atualizada no lugar: além dos cinco pacotes Linux recompilados da mesma árvore, trazem o
instalador (`Amplia-1.3.2-x86_64-setup.exe`), o portátil (`Amplia-1.3.2-x86_64-portable.zip`)
e o `SHA256SUMS` que o atualizador confere (D-170). A milestone #6 virou "1.3.2 — a varredura
completa, os pacotes Linux e o Windows" e ganhou descrição; continua fechada.

O port do Windows é contado em **38 commits** (instância Windows, a partir de `8c74617`); o
commit `8f2d42d` (documentação sincronizada, da instância Linux) ficou no meio da série e não
entra na numeração do port.

Seguem abertos com a publicação: a validação visual do SMTC numa barra de mídia real, a CI
Windows em runner real, o auto-update contra uma release real (agora o release tem os assets e
o `SHA256SUMS`), a VM limpa, o DPI/multimonitor físico, a troca de dispositivo de áudio em
tempo real e o buffer mono de `scratch`. A assinatura de código segue descartada (m06862).

## D-173 — Os controladores do `MainWindow` são classes simples com um `MainWindow*`, não `QObject`

O item 13 da dívida técnica pedia tirar de `src/ui/main_window.cpp` (7.315 linhas e 186
definições) os papéis de playlist, fila e biblioteca. A escolha foi usar classes simples, sem `QObject`
e sem sinais próprios: as três classes são C++ comuns com `MainWindow* w_` passado no construtor,
estado e métodos movidos, e acesso aos membros do resto via `friend`. O `MainWindow` fica
com os `std::unique_ptr<QueueController>`, `std::unique_ptr<LibraryController>` e
`std::unique_ptr<PlaylistController>`, criados no construtor depois de `engine_`.

Motivo: manter `tr()` e o contexto de tradução `MainWindow` intacto (nos controladores o
código usa `MainWindow::tr(...)`; o `lupdate` continua reconhecendo o contexto `MainWindow` e
não criou contexto novo), evitar `QObject` com Q_OBJECT em headers que precisam de
`MainWindow` completo, e permitir mover os métodos com o mínimo de reescrita mecânica. Sinais
que antes ligavam direto a slots do `MainWindow` passaram a lambdas capturando `[this]` do
controlador, com contexto `w_`.

O que ficou onde: `queue_controller.h/.cpp` (fila, origens, painel), `library_controller.h/.cpp`
(janela da Biblioteca, varredura, estações e humores, `QueueEntry` e `wamp::LibraryEntry`),
`playlist_controller.h/.cpp` (lista, ordens, arrasto, painel); `main_window.cpp` (janela,
menus, atalhos, abertura de arquivos e liga os três); `main_window_playback.cpp`,
`main_window_settings.cpp`, `main_window_events.cpp`, `main_window_theme.cpp`,
`main_window_tray.cpp`, `main_window_tools.cpp` e `main_window_visual.cpp`; helpers em
`main_window_helpers.h/.cpp` (`namespace wamp::ui::detail`) e includes comuns em
`main_window_common.h`. Números após o corte: `main_window.cpp` 1.788 linhas, header 442;
controladores 571/188/1.004; `ctest` 11/11 verde no SDK Flatpak; `lupdate` com 890 strings e o
contexto `MainWindow` preservado. Sem mudança de comportamento.

## D-174 — A 1.3.3 sai só no Linux; o Windows fica na 1.3.2

Pedido do autor (m28987): "podemos empacotar em todas as versões linux e realizar o release
1.3.3? / só deixar indicado que versão windows não foi coberta, por hora". A versão subiu para
**1.3.3** porque a árvore tem mudanças desde a 1.3.2 (itens 8–12 da auditoria, princípio 10 em
`docs/PRINCIPIOS.md` e os controladores extraídos do `MainWindow`, D-173), mas o release trouxe
**só os cinco pacotes Linux** (`.flatpak`, `.AppImage`, `.deb`, `.rpm`, `.tar.gz`) e o
`SHA256SUMS` — o instalador e o portátil do Windows **não foram refeitos nem publicados** nesta
versão. Windows permanece na 1.3.2, coerente com o item 10 dos princípios (o build do Windows
entra em janela, não a cada mudança). Os arquivos de build do Windows (`scripts/*.ps1`,
`packaging/windows/amplia.manifest.in`, `amplia.iss`) foram atualizados para 1.3.3 no repositório,
para a próxima build; o release só não os inclui. Nada de Android foi registrado nesta rodada
(segue em espera interna); o plano foi registrado à parte em 15/12, em `docs/ANDROID.md` (D-175).

## D-175 — O plano do Android fica registrado, em espera interna

Pedido do autor (m29109): "vamos documentar o plano do android, com base no que combinamos".
Em 14/12 a avaliação do Android tinha sido deixada em espera interna (m28413: "Certo, vamos
deixar isso em espera interna") e nada entrou em documentação, backlog ou roadmap. Em 15/12 o
plano ficou escrito em **`docs/ANDROID.md`**, como documento interno — não é compromisso
público nem vitrine, e a implementação não começou.

O que o plano consolida, vindo das conversas de 14–15/12:

- **Não é um pacote a mais, mas não exige interface nova** (validação de 15/12): o app em Qt
  Widgets compila para Android — a documentação do Qt para Android suporta Widgets ("for
  traditional desktop-style widgets, if needed") e o guia da KDE só recomenda não linkar Widgets
  pelo tamanho do APK. A interface (22.669 das 33.476 linhas de `src/`, ~67%) é **reaproveitada**
  com um modo Android (`#ifdef Q_OS_ANDROID`): `QMenuBar` → menu hambúrguer/flutuante, toque no
  lugar de hover/mouse, casca desktop fora, ajustes de tamanho e retrato. O que é código novo de
  verdade é a **camada de plataforma** (áudio, `MediaSession`, arquivos/permissões,
  empacotamento); QML fica como opção de UX futura, não requisito técnico. As bibliotecas sem
  interface somam 9.772 linhas (~29%): `core`, `library` e parte de `scrobble` são aproveitáveis
  (com as costuras `IAudioOutput` e `IMediaServer` já existentes); `tags` é o editor e fica fora.
- **Interface acordada** (m28351): a mesma do player atual combinado (display + playlist + fila,
  a mesma composição da janela principal, com o layout adaptado ao retrato e ao toque) com
  **paginação na Biblioteca** (`LIMIT`/`OFFSET`), em vez de carregar as 7.651 faixas de uma vez.
  A casca desktop (barra própria, menus, bandeja, atalhos, geometria, atualizador) desaparece.
- **Escopo** (m28363): o celular **só toca** — sem medição de BPM/tom, sem edição/busca de tags,
  sem lote de análise e sem escrita de arquivo; curadoria fica no desktop. As tags viajam nos
  arquivos; as medições vêm do TSV `# amplia analises norm/v1` (`share.h`, C++ puro) exportado
  pelo desktop. O desktop já exporta a biblioteca inteira ou um artista
  (`exportSharedAnalyses`); no celular a importação é repetível e entra como herança
  (`analyzed = 2`, origem `shared`, D-161).
- **Estações/humor ficam** (m28369): motor C++ puro de `src/library` (`radio.cpp`/`radio.h`),
  oito presets de fábrica (incluindo "Estrada", D-158 adendo); no celular BPM/tom vêm do TSV e o
  histórico de pulos/execuções e presets ficam no SQLite local, sem nuvem e sem telemetria.
- **Plataforma**: SAF/MediaStore, AAudio + foco de áudio, serviço em primeiro plano +
  `MediaSession` no lugar de MPRIS/SMTC, APK/AAB + Play Store (US$ 25), Qt para Android (Widgets
  com modo Android; QML opcional) e cross-compile de FFmpeg/TagLib/SQLite; licença
  GPL-3.0-or-later (D-079).
- **Estimativa**: a da avaliação de 15/12 (não medida) era MVP 2–4 semanas depois de fechada a UI
  em QML e paridade 2–4 meses; com o reaproveitamento de Widgets (15/12), o MVP passa a depender
  da camada de plataforma e das adaptações de toque e precisa ser refeito após um protótipo em
  aparelho real. Recomendação: não agora; retomada só por pedido do autor.
- **Vitrine** (15/12, m29388): a pedido do autor, a menção "(Android em planejamento!)" saiu do
  `summary` do metainfo; a vitrine pública passou a dizer "truly multiplatform desktop audio
  player" / "verdadeiramente multiplataforma para desktop", sem citar o Android. O plano Android
  continua apenas nos documentos internos (`docs/ANDROID.md`, esta D-175 e a seção "em espera
  interna" do ROADMAP), sem promessa pública.

## D-176 — A assinatura dos releases fica mapeada com a opção 1 (Sigstore/cosign keyless)

Em 15/12 o autor perguntou se o minisign servia para assinar o projeto (m29099), depois pediu
alternativas gratuitas mais robustas (m29103) e, por fim, decidiu: "vamos deixar a opção 1
mapeada internamente" (m29109). A opção 1 é o **Sigstore/cosign no modo keyless**, registrado
sem implementação:

- **Assinatura**: `cosign sign-blob` nos arquivos do release (ou no `SHA256SUMS`); o certificado é
  efêmero, emitido pela **Fulcio**, e a assinatura entra no log de transparência **Rekor** — não
  há chave privada de longa duração para vazar. A verificação usa bundle + trust root
  (`cosign verify-blob`), e o cosign v3 permite verificação offline.
- **Identidade**: no modo keyless a identidade é o OIDC; o encaixe natural é o **GitHub Actions**,
  quando a build for para o CI (R2.1h). Em repositório público, as **artifact attestations** do
  GitHub são gratuitas e provam como/onde foi compilado (`gh attestation verify`) — complementam,
  mas não substituem a assinatura dos arquivos enquanto a build é local.
- **Minisign** continua como a alternativa leve (assinatura Ed25519 de `SHA256SUMS`, chave pública
  no repositório); o autor não o descartou, só pediu para mapear a opção 1.
- **Limite conhecido**: nem Sigstore nem minisign resolvem o SmartScreen/Authenticode do Windows.
  Para isso a única alternativa gratuita levantada foi a **SignPath Foundation** (projeto OSS
  integral, mantido, build do repositório público via GitHub Actions, sujeito às condições dela),
  que também depende do CI.
- **Nada implementado**: nenhum release assinado, nenhum arquivo de build alterado. O caminho fica
  no ROADMAP, em R2.1k, sem data.

## D-177 — Delete muda de escopo, Biblioteca enfileira tags e rebuild preserva rolagem

Em 17/12 o autor reportou o Delete da fila que apagava a playlist (m29437), arquivos `.m3u`
que não abrem pelo Explorer no Windows (m29646), faixas adicionadas pela Biblioteca sem tags
e o arrasto da playlist voltando ao topo. Depois de uma rodada só de registro, pediu para
corrigir os três pontos possíveis aqui e mapear o do Windows (m29953), fazer primeiro só o
código e testar localmente (m29963, m29976). O que ficou decidido:

- **Delete**: a ação do menu perdeu o atalho (`src/ui/main_window.cpp:1158`), e a tecla passa
  a valer só com foco real na playlist (`src/ui/main_window_events.cpp:234`) ou na fila
  (filtro `:6-13`). Sem foco, `MainWindow::keyPressEvent`
  (`src/ui/main_window_events.cpp:265-286`) mostra um aviso único com "Não mostrar
  novamente", salvo em `ui/deleteHintDismissed` (`src/ui/main_window_settings.cpp:112,474`),
  ignorando campos de texto e valendo apenas com a janela principal ativa. O visual indica a
  área em foco: borda de 2 px na cor de destaque, traço discreto na outra
  (`src/ui/theme.cpp:427-431`), e o delegate não pinta a seleção na lista sem foco
  (`src/ui/playlist_delegate.cpp`), preservando o estado da seleção.
- **Tags da Biblioteca**: `PlaylistController::appendToPlaylist`
  (`src/ui/playlist_controller.cpp:460`) passou a repetir o final de `addPaths`: `missesFor`,
  `scanner_->enqueueAll`, `metadataTotal_`, `updateMetadataStatus`, `playlistDirty_`,
  `rebuildPlaylist`, `updateNextUp`, `refresh` e `startReading`. Antes a linha entrava sem
  metadados e ficava com o nome do arquivo até uma releitura forçada.
- **Rolagem/seleção**: `PlaylistController::rebuildPlaylist`
  (`src/ui/playlist_controller.cpp:312`) guarda as barras vertical/horizontal e os caminhos
  selecionados, restaura a seleção por caminho e o current com
  `QItemSelectionModel::NoUpdate`, e devolve as barras na hora e num `QTimer::singleShot(0)`;
  `movePlaylistRows` deixou de chamar `setCurrentRow`. O rebuild extra agendado pelo drop em
  `src/ui/main_window_events.cpp:142-149` permanece, agora sem perder o estado.
- **Windows**: o conserto de `.m3u`/`.m3u8` ficou mapeado em `docs/WINDOWS.md` §4 item 21
  (associação no `.iss` e `std::filesystem::path`/`QFile` em `playlist_file.cpp`), para ser
  executado no ambiente Windows; nada de código Windows foi alterado nesta rodada.
- **CIFS**: a falha de gravar tags em `//192.168.3.4/Music` foi diagnosticada como permissão
  do servidor (a subpasta recusa escrita mesmo com `access(W_OK)` verdadeiro) e ficou no
  BACKLOG item 53; o autor vai testar no servidor (m29953).
- **Validação**: build no SDK Flatpak (`dev-build`) EXIT=0 e `ctest` 11/11 em 17/12. Sem
  release, tag ou push nesta rodada; itens 49–53 em `docs/BACKLOG.md`.

## D-178 — Atalhos seguem a área em foco; play em Idle começa pela fila

Em 17/12 o autor reportou que o Alt+3 ignorava fila e Biblioteca (m30534/m30582) e
pediu uma refatoração da família de atalhos em vez de correção item a item (m30585/m30616);
depois autorizou trabalhar no item 54 e nos atalhos, com só build local de teste e sem
builds multiplataforma (m30623). O que ficou decidido:

- **Play em Idle**: `MainWindow::togglePlayPause()` (`src/ui/main_window_playback.cpp:684-691`)
  agora pausa só quando o motor está `Playing`; nos demais estados chama `startPlayback()`.
  `startPlayback()` (`:693-702`) tenta `engine_->play()` e, se o motor continuar `Idle` (sem
  faixa carregada depois de `stop()` ou antes do primeiro play), chama
  `startPlaybackFromIdle()` (`:704-720`): a fila vem primeiro (`playNext()`), depois a
  playlist (faixa atual, ou `shuffledNextIndex`/`nextIndex`) por `playIndex()`. Botão,
  atalho, bandeja e taskbar passam por esse mesmo caminho
  (`src/ui/main_window.cpp:69,877,1516`). A ordem fila-primeiro é a mesma de `playNext()` e
  `updateNextUp()`.
- **Escopo dos atalhos**: a causa era o laço que registrava na janela todas as ações dos
  menus de rodapé da playlist (`src/ui/main_window.cpp:1201-1207`, removido), somado ao
  `Qt::WindowShortcut` padrão com que eram criadas. As ações só da playlist passaram para o
  lambda `listShortcut` (`src/ui/main_window.cpp:1152-1160`): `QAction` com parent na própria
  `list_` e `Qt::WidgetWithChildrenShortcut`, adicionada à lista e ao menu. Valem: selecionar
  tudo/nada, inverter seleção, manter só a seleção, limpar playlist, ordenar por título/nome/
  caminho, inverter lista, embaralhar e remover arquivos inexistentes. "Remover selecionada"
  continua sem atalho; Delete é tratado pelos filtros de foco da playlist e da fila.
- **Atalhos globais que permanecem**: Jump to File (`,`) e File Info (`Alt+3`) seguem ações da
  janela (`src/ui/main_window.cpp:1179-1191`), porque o Jump vale da janela toda e o Alt+3
  escolhe a faixa pela área em foco.
- **Fila**: ganhou `ShortcutOverride` para Up/Down/PageUp/PageDown/Home/End
  (`src/ui/main_window_events.cpp:26-43`), para a navegação da fila não trocar volume/seek
  pelos atalhos globais; Space continua global (tocar/pausar) e Delete/Backspace seguem no
  filtro da fila.
- **Biblioteca e Alt+3**: o menu da Biblioteca perdeu o atalho Delete da ação (o Delete já é
  tratado no `eventFilter` da tabela, `src/ui/library_window.cpp:1507-1512`), removendo a
  duplicidade de escopo; o conflito de `Ctrl+Shift+R` com "Embaralhar lista" deixou de
  existir. `LibraryWindow::selectedTagInfoPath()` (`:1190-1206`) devolve a primeira linha
  selecionada (ou a linha atual). `MainWindow::openFileInfo()`
  (`src/ui/main_window_tools.cpp:108-140`) resolve nesta ordem: Biblioteca ativa/contendo o
  foco → fila com foco e `currentRow()` válido em `pathQueue_` → playlist (como antes). A
  tabela da Biblioteca também trata Alt+3 como fallback (`:1490-1500`), emitindo
  `tagInfoRequested`.
- **Sem strings novas**: as ações mantêm os mesmos textos e não houve chamada nova a `tr()`;
  o catálogo `i18n/amplia_en.ts` não precisou ser regerado.
- **Limites**: só build local no SDK Flatpak (`dev-build`) e `ctest`; nenhuma build
  multiplataforma, release, tag ou push. Os itens 52 (M3U/M3U8 no Windows) e 53 (CIFS)
  continuam fora desta rodada.

Validação: build local EXIT=0 e `ctest` 11/11 em 17/12; itens 54–56 em
`docs/BACKLOG.md`.

## D-179 — "Limpar fila" encerra a estação; setas ficam com a lista em foco

Pedido do autor (m31020): corrigir a navegação por setas que só atuava na playlist (fora
dela o volume mudava) e ter um botão "Limpar fila".

- **Setas**: os atalhos globais de volume/seek continuam com `Qt::WindowShortcut`
  (`src/ui/main_window.cpp:620-637`), porque são o mapa de teclas do F5. A navegação
  acontece quando a lista sob o foco aceita o `ShortcutOverride`: a fila já tinha isso
  (`src/ui/main_window_events.cpp:26-43`), a playlist passou a cobrir também a `viewport`
  (`:231-262`), e os tratadores de `KeyPress` correspondentes agora também escutam a
  `viewport` (não só o widget da lista). Fora dessas listas, as setas continuam no volume; a D-181 estendeu o critério à Biblioteca (ML).
- **Limpar fila**: botão no rodapé do painel (`src/ui/main_window.cpp:1236-1240`), ao lado
  de "Enfileirar"/"Fila", desabilitado com fila vazia
  (`src/ui/queue_controller.cpp:123`). `QueueController::clearQueue()` (`:61-71`) limpa
  `pathQueue_`, encerra a estação local (`stationRunning_ = false`), atualiza o cabeçalho e
  o `updateNextUp`, e mostra "Fila limpa"; a playlist e a faixa em reprodução não são
  tocadas. Mantém a fila vazia mesmo com estação de humor/estação normal em andamento.
- **Rádio (item 57)**: nesta decisão a lógica de reposição continuava a mesma; a D-180
  passou a excluir as faixas já escolhidas na sessão, e limpar a fila também limpa esse
  histórico (`src/ui/queue_controller.cpp:68`).
- **Limpeza de arquivos**: autorizada na mesma mensagem; removidos a cópia duplicada
  `/run/media/system/Cassio_Arquivos/winamp`, `Winamp Flatpack/.git` e
  `Winamp Flatpack/.flatpak-builder`, mantendo `Src` e o repositório `wamp`; liberou ~826 MB
  (59 GB livres no volume).
- **Sem build**: o autor não autorizou build nesta rodada (m31029); compilação e `ctest`
  ficam pendentes. Nenhum commit, push, tag ou release.

## D-180 — Rádio sem repetir faixas na mesma sessão

Pedido do autor (m31114): corrigir a repetição da estação local depois de cerca de 1h30.
Emenda a D-179: a lógica de reposição deixou de ser a mesma.

- **Histórico da sessão**: `LibraryController::stationPlayed_`
  (`src/ui/library_controller.h:120`) guarda os caminhos já escolhidos pela estação;
  `startRadioStation` e `startHumorStation` limpam e preenchem o conjunto com as 20
  escolhas, inclusive a faixa que abre no play (`src/ui/library_controller.cpp:738-739,
  985-986`).
- **Reposição**: `maybeReplenishStation()` (`:929-970`) tira `fresh` primeiro sem o
  histórico da sessão; se não sobrar faixa inédita (ou nenhuma inédita passar no corte de pontuação), libera a repetição (limpa o histórico)
  mas mantém fora o que está na fila ou tocando agora; cada escolha nova é registrada
  (`:960`). A estação de humor usa o mesmo caminho.
- **Fim da estação**: `playFromLibrary()` (`:1022`) e `QueueController::clearQueue()`
  (`src/ui/queue_controller.cpp:68`) limpam o histórico. Ao restaurar a fila,
  `MainWindow::loadSettings()` (`src/ui/main_window_settings.cpp:441-443`) repõe no
  histórico as entradas de origem 2 que ficaram enfileiradas, para a primeira reposição
  não repetir o que acabou de tocar.
- **Escopo e validação**: só a estação local/humor; a playlist e a faixa em reprodução não
  mudam. Build local no SDK Flatpak, `ctest` 11/11 verdes e atualização do Flatpak local
  para teste em 17/12 (commit `491405f6d1001ca51c075a5c5769705e55651ce686d382d93602d4f59fb01139`);
  sem build multiplataforma, release, tag ou push nesta rodada. Validação de escuta pelo
  autor pendente.

## D-181 — Setas na Biblioteca (ML) e foco inicial na tabela

Relato do autor (m31269): "na ML as setas seguem não funcionando, na fila esta correto!".
Emenda a D-179: o critério de foco das setas passou a incluir a Biblioteca.

- **Causa**: a Biblioteca é uma janela `Qt::Tool` (`src/ui/library_window.cpp:279`) e seu
  `eventFilter` não tratava `ShortcutOverride`; os atalhos de seta da janela principal
  (`Qt::WindowShortcut`, `src/ui/main_window.cpp:620-638`) continuavam interceptando as
  teclas quando a Biblioteca estava ativa. Além disso, `LibraryController::openLibrary()`
  mostrava a janela sem dar foco à tabela (`src/ui/library_controller.cpp:163-165`), então
  o foco inicial podia ficar na árvore de visões ou na busca.
- **Correção**: `LibraryWindow::eventFilter` agora, quando o evento vem de `table_` ou de
  `table_->viewport()` (`fromTable`), aceita `ShortcutOverride` para
  Up/Down/PageUp/PageDown/Home/End/Left/Right sem modificadores e para Ctrl+A
  (`src/ui/library_window.cpp:1494-1518`); o tratamento de `KeyPress` (Alt+3, Ctrl+A e
  Delete) também passou a valer para a `viewport` (`:1520`). Foi criado
  `LibraryWindow::focusTable()` (`src/ui/library_window.h:69`,
  `src/ui/library_window.cpp:1190-1192`), chamado por `LibraryController::openLibrary()`
  depois de `show()/raise()/activateWindow()` (`src/ui/library_controller.cpp:163-166`).
  Playlist e fila permanecem com o tratamento de D-178/D-179.
- **Validação**: build local no SDK Flatpak com `BUILD_EXIT=0`, `ctest` 11/11 verdes e
  Flatpak local reinstalado para teste (commit `f2934ace3047e57c77a9935159e8add43928efa3d0986bbeba659594f5a1e9ed`) em 17/12; não há strings novas,
  nem build multiplataforma, release, tag ou push. Validação visual pelo autor pendente.

## D-182 — Faixa atual fora da playlist sobrevive à sessão (rádio/fila)

Relato do autor (m31380): "a música que estou ouvindo na rádio não é a mesma que começa na
próxima sessão..." e "pode ser a próxima, no início seguinte, quando faltarem menos de 15s
pra faixa terminar". Emenda a D-029 (faixa da playlist restaurada em pausa, sem posição): a
faixa atual fora da playlist agora também é lembrada.

- **Causa**: `loadSettings` restaurava `playlist/items`/`playlist/current` e
  `queue/items`, mas a faixa tocando fora da playlist (rádio local/fila) não está em
  nenhum dos dois; na sessão seguinte o motor abria sem faixa e o Play em `Idle` começava
  pela próxima da fila. A posição não é guardada (D-029): a faixa volta em pausa do início.
- **Correção**: `saveSettings` (`src/ui/main_window_settings.cpp:674-693`) grava
  `playback/current` só quando a faixa atual não é a `playlist/current`, e somente se a
  duração for desconhecida (`<= 0`) ou restarem 15 s ou mais (`duration - position >=
  15000`); com menos de 15 s a chave é removida e a sessão seguinte pode começar pela
  próxima. `loadSettings` (`:447-456`) lê a chave e chama `openPath(currentPath, false,
  false)` (em pausa, sem entrar na playlist), quando ainda não há faixa carregada; com a
  estação ativa, insere o caminho em `stationPlayed_` para a primeira reposição não
  escolher a mesma faixa. Playlist/fila restauradas continuam tendo prioridade quando o
  caminho atual da playlist é carregado antes.
- **Validação**: build local no SDK Flatpak (`BUILD_EXIT=0`), `ctest` 11/11 verdes e
  Flatpak local reinstalado para teste (commit
  `517565524e7f868b0fe1ccd38fa6c2508609152d379f821c2ab85f732cad9b73`) em 17/12; sem
  strings novas, sem build multiplataforma, release, tag ou push. Validação de escuta pelo
  autor pendente.

## D-183 — Atalhos clássicos do Winamp e marcadores

Pedido do autor (m31732): "vamos fazer até função nova / quando finalizar, atualize o conteudo da ajuda sobre tudo que for relevante". A escolha segue D-071/D-074: aproximar o teclado do Winamp sem copiar teclas sem função; onde a função faltava, ela foi criada.

- **Escopo**: atalhos clássicos de baixo custo e a primeira função nova que conversa com eles, os marcadores (`Ctrl+Alt+B`/`Ctrl+Alt+I`/`Alt+I`). O teclado do equalizador e a busca na playlist (F3) ficam para depois; AOT, vídeo, skins e hotkeys globais ficam fora (D-112/D-043/F7).
- **Atalhos novos**: `Ctrl+J` abre "Ir para o tempo…" e aceita `mm:ss`, `h:mm:ss` ou segundos (`MainWindow::jumpToTime`, `src/ui/main_window_bookmarks.cpp`); `1`…`9` e `0` saltam a 10%…100% da faixa (`jumpToPercent`); `J` e `Num .` são aliases de Jump to File (`,`), agora em `jumpAction->setShortcuts` (`src/ui/main_window.cpp`); `Ctrl+Z` e `Ctrl+B` vão ao início/fim da lista (`PlaylistController::selectFirst/selectLast`, `src/ui/playlist_controller.cpp`), abrindo a playlist se necessário; `Alt+↑`/`Alt+↓` movem a seleção na playlist (`moveSelectedRows`, `src/ui/main_window_events.cpp`); `Ctrl+F` abre a pasta da faixa selecionada (`openSelectedFolder`) e `Ctrl+V` repete o "parar depois" de `Shift+R`.
- **Escolha de escopo dos atalhos**: `Ctrl+Z`/`Ctrl+B` são de janela (funcionam com a playlist fechada e a abrem); `Alt+↑/↓` são tratados no `KeyPress` da playlist (`src/ui/main_window_events.cpp`); `Ctrl+F` e `Alt+I` ficam presos à lista (`listShortcut`, `Qt::WidgetWithChildrenShortcut`), para não interferirem na fila, na Biblioteca nem no Ctrl+F do diálogo de tags (`src/ui/file_info_dialog.cpp:256-257`). Os dígitos e `Ctrl+J` são de janela; não há campo de texto na janela principal que os receba.
- **Marcadores**: `Bookmark { path, title, positionMs }` em `src/ui/bookmarks.h/.cpp`; persistência em `amplia.ini`, chave JSON `bookmarks/items` (mesma INI de preferências/janela/playlist/fila, sem migração de banco). `Ctrl+Alt+B` marca o ponto atual da faixa tocando; `Ctrl+Alt+I` abre `BookmarkDialog` (`src/ui/bookmark_dialog.h/.cpp`), com "Ir para" (duplo clique/Enter) e "Remover" (`Delete`); `Alt+I` e o menu de contexto marcam a seleção da playlist no início da faixa; o salto usa `openPath(path, true, false)` e depois `seek` (`MainWindow::jumpToBookmark`, `src/ui/main_window_bookmarks.cpp`). O `bookmarks_` é carregado em `loadSettings` (`src/ui/main_window_settings.cpp:81`).
- **Ajuda e traduções**: `help/ajuda-pt.md` e `help/ajuda-en.md` ganharam a seção "Marcadores"/"Bookmarks", todas as teclas novas e a correção `Alt+setas` no lugar do antigo `Ctrl+setas`; a lista de onde os dados moram agora cita marcadores. `i18n/amplia_en.ts` recebeu os textos novos nos contextos `MainWindow` e `wamp::ui::BookmarkDialog`.
- **Validação**: implementação feita no código em 17/12; sem build nesta rodada porque o autor não pediu (AGENTS: build/tag/release só com pedido). Não houve commit, push, tag, release nem build multiplataforma. Validação visual e de execução pelo autor pendente.

## D-184 — Linha da faixa atual no topo da fila

Ideia validada pelo autor (m32074, m32093): a faixa que começa a tocar deve continuar visível na caixa da fila até terminar; como a caixa é separada, isso vira uma linha própria de representação, sem mexer no conteúdo da fila. Fechamento do autor (m32112): "uma linha acima, com o mesmo fundo e mesmo espaçamento, para que ela pareça fazer parte da fila"; o `Alt+clique` não atua nela — "vamos remover o atalho" — e só a leitura de metadados é permitida, "mas nada além".

- **Escopo**: a linha `queueCurrent_` fica acima de `queueList_`, dentro do mesmo `QFrame#queueBox` (`src/ui/main_window.cpp:1057-1103`), para parecer um bloco só com a fila. É um `QListWidget` com um item `Qt::ItemIsEnabled`, sem seleção (`NoSelection`), `ClickFocus`, sem moldura de rolagem, arrasto, edição, menu de contexto ou drop. O delegate desenha `▶` no gutter via `kNowPlayingRole` (`src/ui/playlist_delegate.h:20`, `src/ui/playlist_delegate.cpp:63-69`).
- **Comportamento**: `QueueController::refreshNowPlaying()` (`src/ui/queue_controller.cpp:131`), chamado por `MainWindow::refresh()` a cada tique (`src/ui/main_window_playback.cpp:876`), mostra a linha quando o motor está em `Playing`/`Paused` com `track.path` não vazio; mostra `artista — título` (ou o nome do arquivo) e a duração do motor. Em `Idle`, `Error`, parada ou fim sem próxima, a linha é escondida; a pausa a mantém; uma restauração em pausa também a mostra. Um cache evita reconstruir a cada tique.
- **Fora da fila**: a linha não entra em `pathQueue_`, no cabeçalho "Na fila (N)", no `nextTrackIndex()`/gapless, na reposição da rádio, em "Limpar fila" nem na persistência (`queue/items`/sessão). O cabeçalho e o contador continuam refletindo só as próximas faixas.
- **Interação e foco**: clicar na linha dá foco a ela; `QApplication::focusChanged` chama `QueueController::updateFocusStyle()` (`src/ui/queue_controller.cpp:191`), que troca a borda de 2 px do contêiner para a cor de destaque. `Alt+3` cai em `MainWindow::openFileInfo()` e resolve para o path atual quando `queueCurrent_` está focada (`src/ui/main_window_tools.cpp:131-138`). Não há Alt+clique, arrastar, selecionar, reordenar nem menu de contexto na linha; Alt+clique nas linhas reais da fila continua removendo. Up/Down/Page/Home/End e Delete/Backspace são interceptados (`src/ui/main_window_events.cpp:53-76`) para não dispararem volume, seek ou remoção.
- **Visual**: `src/ui/theme.cpp:431-436` põe fundo e borda 2 px no `QFrame#queueBox` (idle e `[focused="true"]` accent) e deixa `#queueList`/`#queueCurrent` sem borda e com fundo transparente. O delegate usa `fontMetrics().height()+6`, a mesma altura da linha fixa.
- **Ajuda**: `help/ajuda-pt.md:59-63` e `help/ajuda-en.md:60-64` descrevem a linha com ▶, a ausência de contagem e a única ação (`Alt+3`).
- **Validação**: build local no SDK Flatpak (`BUILD_EXIT=0`, `ctest` 11/11), Flatpak local reinstalado para teste (commit `6fd990b77eb80dc69821f553c3d8ce29eeda304d9904cb74482903c4101fc4b2`), bundle `.flatpak` importado em repositório temporário (commit `9a0d350340d92210255b1193c11b914d000d05c5071dbd37c1c24d1d43f1a298`) e pacotes Linux refeitos em `dist/` com `SHA256SUMS` em 17/12. Sem strings novas, sem commit do item 62, tag ou release; validação visual pelo autor pendente.

## D-185 — Rádio local lembra o que já tocou e o gapless conta a reprodução

Relato do autor (m33074, m33091, m33322, m33340): a rádio repetia a sequência depois de algum tempo; a fila carregada, incluindo a faixa atual, batia exatamente com a sequência que aparecia no Last.fm. O autor confirmou (m33149) que estava ouvindo pela rádio da faixa e (m33121) que a lista era do scrobble, fonte externa.

- **Causa**: `stationPlayed_` só existia em memória. `MainWindow::loadSettings` (`src/ui/main_window_settings.cpp:443-444`) o reconstruía apenas a partir das entradas de fila com origem 2 e da faixa atual (`:467-469`); o que já tinha tocado e saído da fila se perdia ao fechar. Além disso, `applyGaplessTrackChange` (`src/ui/main_window_playback.cpp:104`) não chamava `armPlaycount`, então o gapless não atualizava `playcount`/`lastplay`; `stationMix` usa `recentPlays(5)` como histórico e `radioPick`/`pickWith` escolhem de forma determinística por pontuação. Sem o histórico completo, a reposição reecontrava os mesmos candidatos e remontava a sequência.
- **Correção**: `loadSettings` lê `station/played` (JSON array) e junta os caminhos a `stationPlayed_` (`src/ui/main_window_settings.cpp:449-458`); `saveSettings` grava o conjunto completo enquanto a estação está ativa (`:683-685`) e remove a chave quando não está (`:688`, `:694`). `applyGaplessTrackChange` chama `armPlaycount(track.path)` depois de `beginScrobble(track)` (`src/ui/main_window_playback.cpp:141`). `scheduleSettingsSave()` é chamado depois da reposição da estação (`src/ui/library_controller.cpp:965`), nas aberturas de estação (`:1011`, `:1027`) e em `QueueController::clearQueue()` (`src/ui/queue_controller.cpp:70`); a fila clara também encerra a estação e limpa o histórico.
- **Limitação**: o histórico anterior que não está mais na fila nem em `station/played` é irrecuperável. Uma fila carregada antes da atualização termina a sequência antiga; para validar, iniciar uma estação nova. O histórico passa a valer entre sessões a partir dela.
- **Validação**: build no SDK Flatpak, `ctest` 11/11; Flatpak local 1.4.0 reinstalado (commit `d8f418c6f7552b97f7d3ef219bce18dd05e223042faed85834a03ff7003bccce`), bundle importado em repositório temporário (commit `d36ba79ef0ccc8a78bb2283e52778499b08dfdb2512c7722b6604d2eb39d89df`); cinco pacotes Linux 1.4.0 em `dist/` com `SHA256SUMS`. Sem strings novas. Validação de escuta pelo autor pendente.

## D-186 — Release 1.4.0 com atalhos, marcadores, fila, rádio e cinco pacotes Linux

Pedido do autor (m33406): "compile e empacote, em seguida faça o commit e publique o changelog". O projeto não tem `CHANGELOG.md`: o changelog público é o corpo da GitHub Release; a versão escolhida pelo autor no questionário foi **1.4.0** (a 1.3.3 era a última publicada). Mantida a regra de que uma fase concluída sai com os formatos de empacotamento disponíveis: cinco pacotes Linux, Windows fica na 1.3.2 (sem build Windows).

- **Escopo**: itens 49–61 (correções de foco/sessão e uso, atalhos clássicos e marcadores), 62 (faixa atual na fila) e 63 (histórico da rádio e `armPlaycount` no gapless) — detalhados em D-183, D-184 e D-185.
- **Versão**: 1.4.0 aplicada em `CMakeLists.txt:2`, `vcpkg.json`, `packaging/windows/amplia.iss`, `scripts/verify-windows-build.ps1` e `packaging/io.github.cassiofiorin.Amplia.metainfo.xml` (bloco de notas 1.4.0). O README (Estado, tabela de versões, instalação, Windows e R2.1), `docs/ROADMAP.md`, `docs/WINDOWS.md` e o exemplo `app` de `docs/COMPARTILHAMENTO.md` foram atualizados para 1.4.0, preservando o histórico da 1.3.3 e da 1.3.2.
- **Pacotes e validação**: build local no SDK Flatpak (`BUILD_EXIT=0`, `ctest` 11/11), Flatpak local 1.4.0 commit `d8f418c6...`, bundle `dist/Amplia-1.4.0-x86_64.flatpak` importado com sucesso (commit `d36ba79...`), e os quatro formatos Linux gerados por `scripts/build-packages.sh all` no Podman, todos em `dist/` com `SHA256SUMS` de cinco entradas. Sem strings novas.
- **Publicação**: commit de tudo no `main` com push, tag anotada `v1.4.0`, e release no GitHub com o corpo bilíngue (changelog) e os cinco arquivos + `SHA256SUMS`; release URL `https://github.com/cassiofiorin/Amplia/releases/tag/v1.4.0`. Os dois rascunhos de Flathub continuam fora do repositório. Windows segue na 1.3.2 (D-174).
- **Adendo (17/12, republicação)**: o workflow `build` falhou no job `Traduções (0 pendentes)` em `d001182` e em `aa6d2ef`: o `lupdate` acusou 1 texto novo (`&Marcadores` em `src/ui/main_window.cpp:1501`, menu da janela principal) e 1 entrada obsoleta (`Marcadores`). O catálogo `i18n/amplia_en.ts` ainda tinha `Marcadores` sem o `&`; o `lrelease` passava (924 finished, 0 unfinished). O catálogo foi corrigido para `&amp;Marcadores`/`&amp;Bookmarks`; o `lupdate` passou a 924 existentes e 0 novos. A versão continua **1.4.0**: os cinco pacotes foram recompilados, o `SHA256SUMS` refeito e os assets reenviados à mesma release, com a tag `v1.4.0` movida para o commit da correção; sem bump de versão e sem build Windows.
