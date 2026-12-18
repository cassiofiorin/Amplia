# Windows: o que já está pronto, o que falta e por onde recomeçar

Este documento existe para o port do Amplia para Windows poder ser retomado em
**outra máquina** (a do trabalho, com o `cassio_arquivos` mapeado) sem depender de
nada que só esteja na cabeça de quem escreveu o código. Ele conta o estado do port,
as armadilhas que custaram tempo e o roteiro para recompilar.

Estado em **14/12/2026**: o port **compila, roda, empacota e está publicado**. O MSVC compila
a árvore, os onze testes do `ctest` passam, o `.exe` toca a mesma biblioteca, o instalador
(`Amplia-<versão>-x86_64-setup.exe`) instala e desinstala em silêncio e o portátil cria
`data\` ao lado do executável. A build final é o commit `537131e` (setup e portátil com
hashes na seção 8); a release **v1.3.2** publicada em 14/12 traz o instalador, o portátil e o
`SHA256SUMS` no GitHub, ao lado dos cinco pacotes Linux. **As 1.3.3 (15/12) e 1.4.0 (17/12)
não foram cobertas no Windows** — saíram só com os cinco pacotes Linux (D-174, D-186), e o
Windows segue na 1.3.2; a próxima janela de build do Windows é a que a decisão D-174
descrever. O que resta está na seção 4:
validação externa (CI em runner real, auto-update contra release real, VM limpa,
DPI/multimonitor físico e SMTC em barra real) e duas pendências conhecidas do WASAPI (troca
de dispositivo em tempo real e buffer mono pré-alocado). Cada erro que apareceu no caminho —
com a causa — está na seção 8. A build Linux (Flatpak, `.deb`, `.rpm`, AppImage) continua
sendo a de referência e compila a mesma árvore.

O port do Windows são **38 commits** feitos na instância Windows, a partir de `8c74617`. O
commit `8f2d42d` (documentação sincronizada, da instância Linux) ficou no meio da série e
**não entra na numeração do port**.

## 1. O que foi feito no código

### Motor de áudio (a dependência dura)

| Linux | Windows |
| --- | --- |
| PipeWire (`src/core/src/pipewire_output.cpp`) | WASAPI (`src/core/src/wasapi_output.cpp`) |

O contrato é o mesmo desde sempre: `wamp::IAudioOutput` (`src/core/include/wamp/audio_output.h`)
com `start(PullFn, sampleRate, channels)`, `stop()`, `setPaused(bool)`, `sampleRate()`,
`channels()`. O player puxa amostras por callback; quem entrega o buffer não sabe em
que sistema está.

`WasapiOutput` usa **modo compartilhado** (exclusivo ficaria melhor, mas quebra quando
outro app está tocando), `AUDCLNT_STREAMFLAGS_EVENTCALLBACK`, buffer de 30 ms,
`AvSetMmThreadCharacteristics(L"Pro Audio")` e escreve **silêncio** quando pausado (é o
que faz o medidor cair a zero em vez de congelar). O stream é aberto no formato do
motor (float32, 48 kHz, estéreo) com `AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM` e
`SRC_DEFAULT_QUALITY`; o Windows converte para o mix do dispositivo. Antes a saída
abria na taxa do mix e, num dispositivo a 44,1 kHz, o som saía desafinado e deslocava
as bandas do EQ.

`src/core/src/audio_output_factory.cpp` escolhe no configure: `makeWASAPIOutput()`
no Windows, `makePipeWireOutput()` no resto. `src/core/src/player_engine.cpp:301`
chama `makeDefaultAudioOutput()`.

### Controles de mídia / SMTC

| Linux | Windows |
| --- | --- |
| MPRIS por D-Bus (`src/platform/src/mpris_server.cpp`) | SMTC por WinRT (`src/platform/src/smtc_server.cpp`) |

`src/platform/include/wamp/media_server.h` define `wamp::MediaHooks` (os 25 ganchos
que a interface preenche: play/pause/next/previous/seek/stop, volume, posição, metadados)
e `wamp::IMediaServer`. `MprisServer` e o SMTC implementam a mesma interface;
`src/platform/src/media_server.cpp` escolhe na compilação.

O SMTC apareceu no Windows 10. É mais simples que MPRIS (não tem `Seeked` contínuo nem
metadados arbitrários) e o que importa está lá: barra de mídia da tecla de volume,
teclas multimídia, tela de bloqueio e agora o painel de reprodução do Windows 11.

### O resto é portável

* **Qt Widgets + Network** — mesma versão 6.8 nos dois.
* **Interface**: código de janela, tema, playlist, biblioteca, diálogos. Nada de X11.
* **Biblioteca**: SQLite (`tag_cache.cpp`) + TagLib (`src/tags`) + FFmpeg (decodificação).
* **Bandeja**: `QSystemTrayIcon` já era (`src/ui/main_window.cpp:3099`).
* **Um único arquivo com includes POSIX** no código todo: `src/tags/src/tag_editor.cpp`
  (29.420 linhas em `src/`, 1 arquivo com `#include <unistd.h>`/`<sys/...>`). É o
  primeiro lugar onde o MSVC vai reclamar.

## 2. Ambiente (fazer uma vez na máquina Windows)

O jeito curto é um script só, idempotente (pula o que já está instalado):

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\setup-windows.ps1
```

Ele instala via `winget`: **Visual Studio 2022 Build Tools** com o workload de C++
(não o IDE inteiro), **CMake**, **Git**, **Inno Setup 6** e **Python 3.12**; clona e
prepara o **vcpkg** em `C:\vcpkg` (gravando `VCPKG_ROOT` no usuário); instala o
**aqtinstall** e baixa o **Qt 6.8.3 msvc2022_64** em `C:\Qt`. No fim imprime o que
faltou, se faltou.

O equivalente manual, para quem preferir ver cada passo:

```powershell
winget install --id Microsoft.VisualStudio.2022.BuildTools --override "--quiet --wait --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"
winget install Kitware.CMake
winget install Git.Git
winget install JRSoftware.InnoSetup
winget install Python.Python.3.12
git clone --depth 1 https://github.com/microsoft/vcpkg C:\vcpkg
C:\vcpkg\bootstrap-vcpkg.bat -disableMetrics
$env:VCPKG_ROOT = "C:\vcpkg"
py -m pip install --upgrade aqtinstall
py -m aqt install-qt windows desktop 6.8.3 win64_msvc2022_64 -O C:\Qt
```

Tempo aproximado: **20–40 min** (o Qt é o maior download, ~1,5 GB; o vcpkg baixa o
resto durante o primeiro build). Espaço: ~6 GB. Precisa de rede; nada pede conta.

Depois, na pasta do repositório:

```powershell
$env:CMAKE_PREFIX_PATH = "C:\Qt\6.8.3\msvc2022_64"
$env:VCPKG_ROOT = "C:\vcpkg"
.\scripts\build-windows.ps1
```

O script faz tudo: `vcpkg install` (ffmpeg/taglib/sqlite3/cppwinrt), configure, build,
`windeployqt` (copia plugins `platforms\`, `imageformats\`, `styles\` e as DLLs do Qt),
cópia das DLLs do vcpkg, `iscc` (gera `dist\Amplia-<versão>-x86_64-setup.exe`), o zip
portátil `dist\Amplia-<versão>-x86_64-portable.zip` (o `portable.txt` dentro do zip manda
INI, biblioteca e cache para uma pasta `data\` ao lado do exe) e o `SHA256SUMS` no mesmo
formato do build Linux.

## 3. Decisões já tomadas (para não decidir de novo)

### D-172 — como as dependências entram

* **Qt: binário pré-compilado** do instalador oficial / aqt. Compilar `qtbase` pelo
  vcpkg leva mais de uma hora e é onde builds de Windows costumam morrer.
* **FFmpeg, TagLib, SQLite, cppwinrt: vcpkg** (`vcpkg.json` na raiz; baseline
  recomendado: fixe `builtin-baseline` quando o spike passar).
* **CMake**: `if(WIN32)` busca `FFMPEG CONFIG`, `TagLib CONFIG`, `SQLite3` e cria
  aliases com os mesmos nomes do Linux (`PkgConfig::FFMPEG`, `PkgConfig::TAGLIB`,
  `PkgConfig::SQLITE3`) para o resto do build não saber a diferença. O `pkg-config`
  continua valendo só no Linux.
* **Instalador: Inno Setup 6** (`packaging/windows/amplia.iss`), **instalação por
  usuário** (`PrivilegesRequired=lowest`, `{autopf}` cai em
  `%LOCALAPPDATA%\Programs\Amplia`). Sem UAC — e é isso que permite o atualizador
  trocar os arquivos sozinho depois (D-170).
* **Assinatura de código: fora do escopo** por decisão do autor (m06862): o custo de
  uma CA confiável não se justifica para um projeto sem financiamento. O release sai
  sem assinatura e o SmartScreen mostra "editor desconhecido" na primeira execução;
  o gancho `AMPLIA_SIGN_CERT` continua em `scripts/build-windows.ps1` para uso futuro.
* **Atualizador: junto com o Windows**, não depois (D-170). No `.exe` do Inno o
  caminho é baixar o instalador novo, rodar com `/SILENT` e esperar o app sair.
* **Portátil sem instalador**: o mesmo staging do instalador vira zip com um marcador
  `portable.txt`; `wamp::paths` (src/ui/paths.cpp) desvia INI, banco, capas e cache para
  `data\` ao lado do exe. Sem ProgID no registro e sem UAC — dá para rodar de pendrive.
  O instalador continua sendo o caminho com associação de arquivos.
* **Letras de unidade / caminhos**: usar `std::filesystem` sempre (já é o padrão do
  código); nada de caminho com `/` montado à mão.

### O que o Windows não vai ter nesta versão (1.3.2)

* **Scrobbling do Last.fm** — já é opcional no Linux (desligado por padrão) e não
  bloqueia o port; `src/scrobble` usa Qt Network, então provavelmente compila.
* **Integração com o gerenciador de arquivos (Dolphin/Nautilus)** — não existe.
* **Empacotamento em loja** (Microsoft Store/MSIX) — decidir depois do usuário real.

## 4. O que falta (checklist do spike)

O que foi provado no spike e nas builds de 14/12 está marcado; o que resta é validação
externa, pendência conhecida do WASAPI ou decisão futura.

1. [x] **Compilar `src/core` com MSVC** — feito. Precisou de `/utf-8` no MSVC (literais
   acentuados), do `TagEditor` fechando o `FileRef` antes de reler e de manter a extensão
   do arquivo temporário (seção 8).
2. [x] **FFmpeg no vcpkg**: resolvido com os aliases que o CMake já aceitava
   (`FFMPEG::avcodec` e companhia) e com `-DVCPKG_INSTALLED_DIR` apontando para a raiz.
3. [x] **TagLib**: `TagLib::tag` no vcpkg; o `tag_c` não foi necessário.
4. [~] **Ligar o WASAPI**: toca e o som sai. A taxa de amostragem foi resolvida em
   14/12 (stream em 48 kHz float estéreo com `AUTOCONVERTPCM`). Falta testar a **troca de
   dispositivo padrão** no meio da música (o backend atual não trata — reiniciar o player
   resolve) e pré-alocar o buffer mono de `scratch` em `start()` (hoje o motor é sempre
   estéreo, então o ramo não é usado).
5. [~] **SMTC**: compila e publica o estado; falta ver os botões numa barra de mídia real e
   o título/artista corretos.
6. [~] **windeployqt**: o portátil abre com o Qt ao lado; falta abrir numa máquina **sem** Qt
   instalado (VM limpa). Faltando
   `platforms\qwindows.dll` o erro é "could not find or load the Qt platform plugin".
   (Foi exatamente o erro que o AppImage do Linux deu quando o `AppRun` não exportava
   `QT_PLUGIN_PATH`; ver D-169.)
7. [x] **Inno Setup**: instala e desinstala em silêncio (`/VERYSILENT`) sem deixar pasta;
   falta conferir a atualização por cima de uma instalação anterior e a sobrevivência de
   `%APPDATA%\Amplia` quando o instalador for reexecutado.
8. [ ] **Caminhos com acento/emoji** na biblioteca e nome de arquivo longo (>260).
9. [ ] **DPI 150%/200%**: o manifesto já pede PerMonitorV2; conferir fontes e ícones.
10. [ ] **FFmpeg com caminho UNC** (`\\servidor\pasta`): o `cassio_arquivos` pode estar
    assim. `std::filesystem` resolve; o decoder abre por caminho também.
11. [x] **Rodar `ctest`** — os onze testes passam no Windows.
12. [~] **CI do GitHub** (`.github/workflows/windows.yml`): a única execução, em `e895311`,
    **falhou no Configure**; os consertos vieram depois e não foram empurrados. Empurrar e
    reexecutar antes de marcar o job de testes como obrigatório.
13. [x] **Portátil**: descompactar `Amplia-<versão>-x86_64-portable.zip` numa pasta
    qualquer, rodar `amplia.exe` e conferir que `data\amplia.ini` e `data\library.db`
    nascem ao lado (nada em `%APPDATA%`); mover a pasta e conferir que continua funcionando.
    Falta só o caso de a pasta não permitir gravar.
14. [~] **Chrome próprio nas janelas auxiliares** — Biblioteca, playlist externa e diálogos
    usam `window_chrome.cpp`, com título próprio e botões; Biblioteca e playlist têm
    maximizar (sem minimizar, decisão do autor) e diálogos só fechar. Testado com Biblioteca
    e Ajuda e com a playlist externa na restauração de geometria; falta conferir os demais
    diálogos.
15. [~] **Atualizações dentro do app** — implementado no Windows (D-170, BACKLOG 43):
    consulta a release, mostra aviso no rodapé e "Instalar atualização X.Y.Z" quando há
    pendência, confirma o encerramento e instala o setup ou extrai o zip por um ajudante.
    Testados "já está atualizado", aviso pendente e confirmação; falta baixar/instalar contra
    um release real (desde 14/12 a v1.3.2 publica o `SHA256SUMS` e os assets) e validar os
    ajudantes Linux.
16. [x] **Geometria persistente e encaixe magnético (Windows)** — a janela principal, a
    Biblioteca (ML) e a playlist externa salvam e restauram posição e tamanho em
    `window/rect`, `window/libraryRect` e `window/playlistRect` (RECT nativo da janela).
    A Biblioteca e a playlist externa encaixam nas bordas da tela e nas bordas da janela
    principal e das outras janelas do Amplia, com folga de 12 px, movendo só a janela
    arrastada; a principal continua com o arrasto e o Aero Snap nativos. Testado com o app
    portátil de teste na principal, na Biblioteca e na playlist externa.
17. [x] **Equalizador, ícone e miniatura da taskbar (Windows)** — commits `268fc54` e
    `48fdaea`. O
    Equalizador voltava com borda branca ao reabrir porque o HWND recriado pelo Qt trazia
    de volta `WS_CAPTION`; `ensureResizeFrame` agora tira a legenda e o filtro de chrome
    reaplica o estilo no `Show`. O logo passou a vir do ícone embutido no executável quando
    o tema não existe. O título da janela rola na taskbar (enquanto toca ou está pausado,
    acima de 24 caracteres), e a barra própria mostra o nome completo. A miniatura ganhou
    os botões Anterior/Reproduzir-Pausar/Próxima (`ITaskbarList3::ThumbBarAddButtons`).
    Testados visualmente o Equalizador fechado/reaberto, o logo, o título rolante e os
    botões: o preview abre ao passar o mouse no **ícone** do botão da taskbar (não no
    rótulo) e os três botões aparecem. A capa do álbum na miniatura foi tentada com
    `SetThumbnailClip`, que retornou S_OK mas não teve efeito na taskbar Windows 11 deste
    ambiente; conforme decisão do autor (m03349), a capa não foi implementada.
18. [x] **Correções de robustez da revisão do Windows** — commits `6e50a8b` e `486058e`. A
    área cliente maximizada sem moldura passou a descontar a borda invisível no
    `WM_NCCALCSIZE` (DPI incluído) somente quando o Windows estende a janela além da área
    de trabalho; a janela principal, com `WS_POPUP`, já maximiza na área exata (testado:
    cliente 2560x1032 em 2560x1032). O primeiro ajuste incondicional de `6e50a8b` criava uma
    faixa morta de 8 px na principal e foi restringido em `486058e`. O hit-test de borda usa
    `GetCursorPos`. A taskbar chama `HrInit` e só recria
    os ícones ausentes. O remux distingue erro de leitura de EOF, troca o arquivo com
    `MoveFileExW` e confere também albumartist, gênero, comentário, compositor, publisher,
    disco e BPM. Playlists `.b4s/.wpl`/`.pls` usam parsers numéricos seguros e fazem
    round-trip de `file:///C:/...` e UNC no Windows. O auto-update guarda SHA-256/tamanho
    da pendência, revalida antes de instalar, limpa a versão obsoleta e o ajudante Windows
    faz backup completo do portátil (ou do exe), restaura/reabre em falha e usa
    `/VERYSILENT`. A instância única aceita `--playlist`/`--preferences`, restaura a janela
    minimizada e separa o buffer por conexão; os argumentos passam por
    `QCoreApplication::arguments()`. A geometria salva é validada contra os monitores
    atuais; `window/width` não é salvo maximizado, a playlist não salva tamanho
    maximizada/minimizada e `library/reopen|visible` são salvos mesmo com a principal
    maximizada. WASAPI inicializa e libera o COM na thread de render; callbacks do SMTC
    são devolvidos à thread do Qt e invalidados no `stop()`. Validação: `ctest` 11/11,
    `lrelease` 890/0 unfinished, `verify-windows-build.ps1` sem falhas, upgrade de `97b23bf`
    para `486058e` em `%TEMP%` preservando INI e os 14 arquivos da biblioteca,
    instalação/desinstalação e portátil. A Biblioteca auxiliar não foi aberta no teste visual
    automatizado; o condicional cobre os dois casos. Auto-update real, SMTC em barra real,
    CI Windows, DPI/multimonitor e assinatura continuam pendentes.
19. [x] **Layout compacto em DPI, taskbar fixa e robustez do ajudante** — commits `33a92ab`
    e `6f8f611`. A geometria nativa do Windows passou a ser salva em pixels lógicos (DIP),
    com `window/rectVersion`, `window/playlistRectVersion` e `window/libraryRectVersion` = 2;
    os retângulos legados em físicos são convertidos pelo DPR da tela (ou pela razão
    retângulo/tamanho salvo). A largura/altura da Biblioteca também é salva em lógico. O
    layout central usa vão de 8 px e, no Windows, o compacto natural soma o chrome, o mínimo
    do layout central e a barra de status: antes o `QMainWindow::sizeHint` sem a barra deixava
    274 px e o transporte encostava no display. A altura do painel da lista integrada também
    é limitada à área útil do monitor. Testado: janela 514x283 a 100%, 771x425 a 150% e, em
    cópia da INI do autor, 612x1030 (painel 747), acima da taskbar. O botão da taskbar usa 40
    U+00A0 no título nativo (o Qt acrescenta o nome do app) para ficar no tamanho máximo fixo
    em idle/playing; a barra própria continua sem o preenchimento. No ajudante: BOM UTF-8 no
    `.ps1`, pendência preservada até a versão nova rodar, rollback só em falha de instalação,
    limpeza de `.bak-*` no sucesso, `Get-ChildItem -LiteralPath` e log de falha mantido depois
    da restauração. Testes E2E: sucesso com zip falso (log `update 9.9.9 installed`, sem
    `.bak`) e falha com zip inválido (app reabre, `.bak` permanece e `update.log` registra
    `failed: ...`). CI: gate de `ctest`, `-DVCPKG_INSTALLED_DIR`, zip portátil no artefato e
    paths de PR. Assinatura: `signtool` é procurado nos Windows Kits, com checagem de erro,
    timestamp opcional e assinatura também do setup; segue sem certificado para teste. A
    taskbar recria `ITaskbarList3` no `TaskbarButtonCreated` e libera o COM; o SMTC limpa a
    miniatura quando a faixa não tem capa; `executableDir` aceita caminhos acima de
    `MAX_PATH`. Validação final: `ctest` 11/11, `verify-windows-build.ps1` sem falhas e build
    oficial com o setup 25.392.366 bytes
    (`266bbe274d93a1e0917ce0d8d21c1c0ecc1c1a68307b91b83e302eafd03c1b3c`) e portátil
    33.096.059 bytes
    (`fce0657bebd6296eac0aa7dd3b900819b37ba632bedb970a943f5dc70541c327`).
    **Ainda não validado**: download/instalação contra uma release real (a v1.3.2 de 14/12 já
    publica os assets Windows e o `SHA256SUMS`; falta exercitar o download de fato), CI
    Windows remota, DPI real/multimonitor e o comportamento da taskbar em outros
    temas/configurações. A assinatura foi descartada por decisão do autor (m06862); o release
    sai sem ela.

20. [x] **Instância única e servidor local no Windows** — commits `b5b9b8a` e `537131e`. A corrida entre
    duas aberturas foi fechada com mutex nomeado (`Local\io.github.cassiofiorin.Amplia.instance`)
    e `listen` antes de criar/mostrar a janela; o `QLocalServer` recebeu
    `QLocalServer::UserAccessOption` e um `UniqueMutexHandle` fecha o handle no fim. O Windows
    cria named pipes com `PIPE_UNLIMITED_INSTANCES`, então o mutex é o que realmente garante
    uma instância; a segunda tenta `--preferences`/`--playlist` e sai. Validação: 5 rodadas
    simultâneas resultaram em 1 processo; uma segunda com `--preferences` deixou a principal
    com “Preferências - Amplia”; `ctest` 11/11; `verify-windows-build.ps1` 0 falhas. Artefatos
    do commit `b5b9b8a`: setup 25.391.629 bytes
    (`525b1e127a8f20fdf5dd4c590eaf836edd27d3226f0804055899cc08b8271889`) e portátil
    33.096.410 bytes
    (`86604aa795781c65b19a473b52dc2b823b3f3b4404be9933c53f21daad392992`).
    O commit `537131e` (14/12) passou a conferir a entrega dos dados na instância única:
    `probe.write(payload)` precisa escrever o payload inteiro, `waitForBytesWritten(300)`
    só roda quando há bytes pendentes e `bytesToWrite()` precisa estar zerado antes de
    desconectar; em falha a sonda devolve false (no Windows, depois das 10 tentativas, sai
    com erro em vez de 0). O payload vazio continua só trazendo a janela existente.
    Validação do `537131e`: `ctest` 11/11 e `verify-windows-build.ps1` 0 falhas. Artefatos
    finais do commit `537131e`: setup 25.384.938 bytes
    (`6e0513c57a4f3e4d8469aa8ae7a638f3f9ac6c585e09baaa0cd628ddb7705767`) e portátil
    33.096.468 bytes
    (`02a3abd595a907784544cc089c613eeb629583d2bd50db7ac0ab2f3bcbd9911d`).
    **Pendente**: release Windows publicada, auto-update real, CI Windows, DPI/multimonitor
    físico/VM limpa e SMTC em barra real; assinatura descartada.

21. [ ] **Abrir `.m3u`/`.m3u8` pelo Explorer e caminhos com acento.** Mapeado em 17/12
    (m29953) para execução no Windows; no Linux as playlists abrem normalmente. Dois pontos:
    - **Associação**: o instalador registra `Amplia.AudioFile` e `OpenWithProgids` só para
      `.mp3 .flac .m4a .ogg .opus .wav .wma` (`packaging/windows/amplia.iss:71-80`).
      Acrescentar `.m3u` e `.m3u8` ao `OpenWithProgids` (e, se for o caso, um ProgID próprio
      de playlist) com o verbo `open` apontando para
      `"{app}\{#MyAppExeName}" "%1"` (`:73`), e testar numa instalação limpa.
    - **Caminhos acentuados**: `src/core/src/playlist_file.cpp` abre os arquivos por
      `std::ifstream`/`std::ofstream` sobre `std::string` UTF-8 (`readWhole` `:194-195`,
      `saveM3u` `:276-278` e os outros três `std::ofstream` em `:294/:318/:341`); no MSVC
      isso vira a code page ANSI. Trocar por `std::filesystem::path`/`QFile` (o
      `std::filesystem::path` já é usado em `resolveEntry`, `:184`) ao abrir, salvar e
      resolver caminhos. O `main.cpp:97` já usa `QCoreApplication::arguments()` para os
      argumentos de linha de comando.
    - **Teste**: associar na instalação limpa, duplo clique no Explorer numa playlist com
      `ç`/`ã` no caminho, "Abrir playlist…" pelo app, salvar e reabrir, e conferir também
      `file:///C:/...` e caminho UNC; rodar `ctest` 11/11 e `verify-windows-build.ps1`.

## 5. Armadilhas já conhecidas

* **`QT_PLUGIN_PATH`**: no Linux o AppImage exigiu `AppRun` exportando o caminho dos
  plugins (D-169). No Windows o `windeployqt` põe tudo ao lado do `.exe`, mas se o app
  for movido sem os subdiretórios, o erro é o mesmo "platform plugin".
* **DLLs do vcpkg**: o script copia `installed\x64-windows\bin\*.dll`; em modo Debug
  o vcpkg instala em `debug\bin` — usar RelWithDebInfo no spike.
* **Antivírus/SmartScreen** na primeira execução do `.exe` não assinado; é esperado.
* **`std::filesystem` com `wchar_t`**: use `std::filesystem::path` (não `std::string`)
  ao abrir arquivos; caminho com acento em `std::string` depende de code page.
* **O `cassio_arquivos` mapeado**: se a letra da unidade mudar entre sessões, a
  biblioteca guarda caminho absoluto e as faixas viram "missing". O app já tem
  `removeMissingFiles` e o banco tem `path` como chave — no spike, testar mover a
  pasta de lugar e ver o que acontece (é o mesmo problema do HD externo no Linux).

## 6. Onde mexer primeiro no código

| Arquivo | O que fazer |
| --- | --- |
| `src/tags/src/tag_editor.cpp` | includes POSIX → `std::filesystem` |
| `src/core/src/wasapi_output.cpp` | primeiro build; conferir formato do mix |
| `src/platform/src/smtc_server.cpp` | primeiro build; `GetForWindow` precisa do HWND |
| `src/ui/main_window.cpp:385` | `makeMediaServer(..., winId())` já está condicionado |
| `CMakeLists.txt` | `if(WIN32)` com os alvos do vcpkg |
| `packaging/windows/` | `.ico`, `.manifest.in`, `.rc.in`, `.iss` |
| `scripts/build-windows.ps1` | executado em 13/12: gera instalador, portátil e `SHA256SUMS` |

## 7. Como retomar (recompilar e publicar)

A cópia de trabalho no Windows **não é** o repositório do disco compartilhado: ela vive
em `J:\Amplia\amplia-win`, fora de caminho com espaço (ver seção 8, primeiro achado).
O repositório canônico é este. Sem GitHub naquelas máquinas, o transporte é um bundle:

```bash
# na máquina Linux, dentro do repositório
git bundle create /run/media/system/Cassio_Arquivos/Amplia/amplia.bundle main
```

```powershell
# no Windows, na cópia de trabalho
git pull /run/media/system/Cassio_Arquivos/Amplia/amplia.bundle main
```

O bundle leva o histórico inteiro num arquivo único e o `pull` falha em vez de aplicar
pela metade se houver conflito. Alternativa mais limpa: transformar a cópia em
`git worktree` do repositório, para não existirem dois estados.

Depois, na cópia de trabalho:

```powershell
.\scripts\setup-windows.ps1     # só na primeira vez (ou depois de trocar de máquina)
.\scripts\build-windows.ps1     # compila, roda ctest e empacota
.\scripts\verify-windows-build.ps1
```

Se o `vcpkg install` demorar, `-SkipVcpkg` reaproveita o que já foi instalado. O
`build-windows.ps1` gera `dist\Amplia-<versão>-x86_64-setup.exe`,
`dist\Amplia-<versão>-x86_64-portable.zip` e `dist\SHA256SUMS`.

O dado mais valioso de cada rodada é o **log do build**: guarde o bloco completo do erro
(arquivo:linha + mensagem) e a causa em `docs/WINDOWS.md` (seção 8) ou no
`ANDAMENTO.md`, para o próximo passo não recomeçar do zero.
## 8. Achados do spike Windows (2026-12-13)

* **Espaço no caminho quebra o link do vcpkg.** Compilar um clone em
  `...\Winamp Flatpack\wamp` faz o link do `ffmpeg` falhar com
  `LNK1181: não foi possível abrir o arquivo de entrada 'Flatpack\...\lib.obj'`:
  o port monta `-libpath:` sem aspas e o espaço corta o argumento. Contorno:
  `git clone --local` para um caminho sem espaços (`J:\Amplia\amplia-win`) e
  compilar lá. Um clone em `C:\Amplia` resolve igual.
* **Modo manifesto:** `vcpkg install --x-manifest-root=.` instala em
  `vcpkg_installed/` do projeto. Sem apontar o CMake para essa pasta, o toolchain
  instala de novo em `build/windows/vcpkg_installed` e o ffmpeg compila duas
  vezes; `scripts/build-windows.ps1` agora passa
  `-DVCPKG_INSTALLED_DIR=<raiz>/vcpkg_installed`.
* **C++/WinRT:** o port exporta o alvo `Microsoft::CppWinRT` (não `cppwinrt`) e o
  SMTC precisa de `windowsapp.lib` (`RoGetActivationFactory`); os dois estão
  ligados em `src/platform/CMakeLists.txt`.
* **winget elevado** recusa pacotes de escopo de usuário (`-1978335107`): o CMake
  entrou pelo MSI oficial (`msiexec /qn ALLUSERS=1 ADD_CMAKE_TO_PATH=System`).
  `Git.Git` e `Python.Python.3.12` deram `-1978335189` por já estarem instalados.
* **Inno Setup por usuário** fica em
  `%LOCALAPPDATA%\Programs\Inno Setup 6\ISCC.exe`; o setup e o build procuram lá
  antes de Program Files.
* **PowerShell 5.1:** `.ps1` com acento precisa de BOM UTF-8; sem ele o parser lê
  como CP1252 e quebra em cima de travessão/aspas tipográficas. O BOM vale para
  `.ps1`, `.iss` e qualquer arquivo com não-ASCII lido por essas ferramentas.
* **Artefatos conferidos em 13/12/2026:** `scripts/build-windows.ps1` gera
  `dist\Amplia-1.3.2-x86_64-setup.exe` (24,2 MB) e
  `dist\Amplia-1.3.2-x86_64-portable.zip` (31,5 MB), mais `dist\SHA256SUMS`. O
  instalador instala e desinstala em silêncio (`/VERYSILENT`) sem deixar pasta, e
  o portátil abre com o `data\` criado ao lado do exe.
  Em 14/12/2026 os artefatos finais do commit `b3d790c` têm:
  instalador com 25.353.450 bytes (`30f810f9259fb1b7592b8d9528d7b367ddca079515c963fa7b2b32c4a1b28ab7`)
  e portátil com 33.055.239 bytes (`8c6c0eb3d9d6cb13539bc9ece9284d82dd071da734011f7a18daaef8aa59f3d7`);
  os dez testes passam e o `verify-windows-build.ps1 -Root ...` termina sem falhas.
  Em 14/12/2026, os artefatos finais do commit `486058e` (que inclui `6e50a8b`) têm:
  instalador com 25.386.676 bytes
  (`2deffee8f6e6741e20de0d3be4557b24645ce5e2238614fa3b44963ce1b995c6`) e portátil com
  33.092.880 bytes (`5dd2a7974246e7e5aef5532dc713b672042e13ec401676cdfee6d26605f81287`);
  os onze testes passam, o `verify-windows-build.ps1 -Root ...` termina sem falhas e o
  upgrade de `97b23bf` para `486058e` em `%TEMP%` preservou o INI e os 14 arquivos da
  biblioteca.
  Em 14/12/2026, os artefatos finais dos commits `33a92ab` e `6f8f611` têm:
  instalador com 25.392.366 bytes
  (`266bbe274d93a1e0917ce0d8d21c1c0ecc1c1a68307b91b83e302eafd03c1b3c`) e portátil com
  33.096.059 bytes (`fce0657bebd6296eac0aa7dd3b900819b37ba632bedb970a943f5dc70541c327`);
  `ctest` 11/11, `verify-windows-build.ps1` sem falhas e `AMPLIA_GIT` do build em `6f8f611`.
  (`build-windows.ps1` agora tolera o aviso de stderr do windeployqt no PowerShell 5.1;
  o verificador precisa de `-Root` quando chamado por `powershell -File`.)
  Em 14/12/2026, os artefatos finais do commit `b5b9b8a` têm:
  instalador com 25.391.629 bytes
  (`525b1e127a8f20fdf5dd4c590eaf836edd27d3226f0804055899cc08b8271889`) e portátil com
  33.096.410 bytes (`86604aa795781c65b19a473b52dc2b823b3f3b4404be9933c53f21daad392992`);
  `ctest` 11/11, `verify-windows-build.ps1` sem falhas e `AMPLIA_GIT` do build em `b5b9b8a`.
  Em 14/12/2026, os artefatos finais do commit `537131e` têm:
  instalador com 25.384.938 bytes
  (`6e0513c57a4f3e4d8469aa8ae7a638f3f9ac6c585e09baaa0cd628ddb7705767`) e portátil com
  33.096.468 bytes (`02a3abd595a907784544cc089c613eeb629583d2bd50db7ac0ab2f3bcbd9911d`);
  `ctest` 11/11, `verify-windows-build.ps1` sem falhas e `AMPLIA_GIT` do build em `537131e`.
* **Geometria no frameless e encaixe das auxiliares:** no Windows o
  `saveGeometry`/`restoreGeometry` da janela sem moldura deslocava a posição em ~31 px na
  reabertura (a moldura nativa de redimensionamento entrava na conta). A gravação e a
  restauração passaram a usar `GetWindowRect`/`SetWindowPos` (`window/rect`,
  `window/playlistRect`, `window/libraryRect`), preparando o chrome auxiliar antes de aplicar
  o retângulo. `WM_MOVING` não chega ao filtro nativo quando o arrasto é feito por
  `startSystemMove`; por isso a Biblioteca e a playlist externa usam arrasto manual com
  `GetCursorPos`/`GetWindowRect`/`SetWindowPos`, encaixe de 12 px nas bordas do monitor e das
  janelas do Amplia, sem mover o grupo. A janela principal mantém o arrasto e o Aero Snap
  nativos.
* **Chrome recriado e taskbar (14/12, commits `268fc54` e `48fdaea`):** o Equalizador e as outras
  auxiliares ainda carregavam `WS_CAPTION`; quando o Qt recriava o HWND ao reexibir (por
  exemplo depois de `setWindowFlag(Qt::Tool)`), a moldura branca voltava. `WS_CAPTION` agora
  sai em `ensureResizeFrame` e o filtro de `Show` reaplica o estilo e reposiciona a `TitleBar`.
  No Windows `QIcon::fromTheme` não acha o nome do app; o ícone do executável embutido é o
  fallback. O título da taskbar é atualizado a cada ~400 ms a partir de `updateWindowTitle`,
  com o nome completo guardado na property `ampliaStaticTitle` para a barra própria. Os
  botões de mídia usam `ITaskbarList3` (`THB_ICON|THB_TOOLTIP|THB_FLAGS`) e o `WM_COMMAND`
  com `THBN_CLICKED`. O botão da taskbar só existe depois do primeiro `Show`: a adição
  precisa ser refeita quando chega a mensagem `TaskbarButtonCreated`
  (`RegisterWindowMessageW("TaskbarButtonCreated")`), com `forceAdd`, porque
  `ThumbBarAddButtons`/`ThumbBarUpdateButtons` antes disso retornam S_OK sem efeito. A capa
  na miniatura via `SetThumbnailClip` retorna S_OK, mas não recorta o preview nesta taskbar
  Windows 11; foi retirada do código (decisão do autor, m03349). O preview de miniatura
  abre com o ponteiro no ícone do app, não no texto do botão.
* **Moldura maximizada e robustez (14/12, commits `6e50a8b` e `486058e`):** com
  `WS_THICKFRAME`, o Windows pode estender a janela maximizada cerca de 8 px além da área de
  trabalho; `WM_NCCALCSIZE` devolvendo 0 deixava a barra e o conteúdo cortados.
  `adjustFramelessMaximizedClient` desconta a borda (`GetSystemMetricsForDpi`, com fallback)
  somente quando o retângulo proposto excede `rcWork` do monitor. A janela principal, com
  `WS_POPUP`+`WS_THICKFRAME`, já maximiza em `0,0 2560x1032`, então o desconto incondicional
  inicial de `6e50a8b` abria uma faixa morta de 8 px e foi restringido em `486058e` (cliente
  final 2560x1032). O hit-test de borda passou a usar `GetCursorPos`. `ITaskbarList3` exige
  `HrInit`, e
  `std::rename` não substitui arquivo existente no Windows: o remux agora usa `MoveFileExW`.
  Playlists gravam/leem `file:///C:/...` e UNC; parsers numéricos não lançam. A pendência de
  update guarda SHA-256/tamanho e é limpa quando a versão instalada já é a nova; o ajudante
  restaura e reabre em falha. A instância única sem arquivos levanta a janela existente e
  aceita as flags de playlist/preferências; argumentos Unicode passam por
  `QCoreApplication::arguments`.
* **DPI, vão vertical e taskbar fixa (14/12, commits `33a92ab` e `6f8f611`):** guardar o
  `GetWindowRect` físico e reaplicá-lo no Qt lógico misturava pixels ao reabrir em outro DPI.
  Os retângulos agora são gravados em DIP com versão 2 e os antigos são convertidos pelo DPR
  da tela. Antes de mostrar, o `QMainWindow::sizeHint` não somava a barra de status; o
  compacto natural passou a somar chrome + mínimo do layout central + status (274 → 283 px
  em 100%, vão de 8 px no topo, entre display/transporte e embaixo). A taskbar Windows 11
  dimensiona o botão pelo título; 40 U+00A0 no título nativo fazem o botão ficar no máximo
  fixo sem aparecer na barra própria (`ampliaStaticTitle` continua sem padding). O modo
  `integrada` encolhe o painel para o rodapé não ficar escondido atrás da taskbar.
* **Literais acentuados no MSVC:** sem `/utf-8` o compilador lê o fonte como CP1252 e os
  testes de normalização textual falham (apóstrofo tipográfico, travessão vira hífen).
  O `CMakeLists.txt` agora passa `/utf-8` em `if(MSVC)`.
* **TagLib com o arquivo aberto:** `TagEditor::write` mantinha o `FileRef` vivo durante a
  releitura de conferência; no Linux o segundo `open` funciona, no Windows dá "formato
  não reconhecido". O `ref` agora fecha antes da releitura. O temporário da gravação
  segura também mantém a extensão do original (`copia.wamp-tmp.mp3`), porque o TagLib
  decide o formato pelo sufixo do nome.
* **DLL do TagLib no vcpkg:** o pacote entrega `tag.dll`/`tag_c.dll` (não
  `taglib*.dll`); `scripts/verify-windows-build.ps1` passou a conferir esses nomes.
* **`ctest` no Windows:** os testes que usam Qt/rede precisam de
  `C:\Qt\6.8.3\msvc2022_64\bin` e `vcpkg_installed\x64-windows\bin` no `PATH`; sem
  isso `musicbrainz_parse` e `tag_journal` saem com `0xc0000135` (DLL não encontrada).
* **Build script com saída mesclada:** em PowerShell 5.1 com
  `$ErrorActionPreference='Stop'`, `*>&1` transforma o aviso do `windeployqt` em erro
  e interrompe o build; rode sem mesclar o stderr (ou use `Start-Transcript`).
* **Suíte de testes no Windows:** `tests/tag_fixed_at_test.cpp` e
  `tests/share_preview_test.cpp` removem banco/áudio com `error_code` depois de fechar
  o `TagCache` (arquivo travado não sai no Windows); `tests/work_key_test.cpp` só
  contava falha dos checks anteriores ao "tudo ok"; `tools/smoke.cpp` precisa de um MP3
  real como entrada (WAV renomeado falha nas checagens de TagLib) e o bloco de
  playlists POSIX é pulado por `#ifndef _WIN32`.


## 9. Versão portátil (sem instalação)

O zip `Amplia-<versão>-x86_64-portable.zip` é o mesmo staging do instalador com um
`portable.txt` na raiz. Nada vai para `Program Files` nem para o registro: os dados
ficam ao lado do executável.

* `data\amplia.ini`: preferências.
* `data\library.db`: biblioteca, tags, filas.
* `data\cache\`: capas e miniaturas.
* Sem `portable.txt`, o app usa `%APPDATA%\cassiofiorin\Amplia` como sempre.
* **Testes automatizados não são portáteis por acidente:** um executável fora do zip
  portátil usa de fato `%LOCALAPPDATA%\Amplia\amplia.ini` e
  `%APPDATA%\cassiofiorin\Amplia`, inclusive volume, biblioteca e playlist. Em qualquer
  pasta de teste, copie também o `portable.txt` (ou exporte `AMPLIA_PORTABLE=1`); sem isso
  o teste mexe nos dados reais do usuário.
* `AMPLIA_PORTABLE=1` força o modo sem o arquivo (útil para testar).
* Se a pasta do exe não permitir gravar, o app cai no `%APPDATA%` em vez de ficar
  sem onde salvar.
