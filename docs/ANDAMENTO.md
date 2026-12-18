# Estado do projeto

Documento de acompanhamento — existe para você não precisar perguntar em que fase estamos.
Atualizado em **17/12/2026, 22:05** (versão **1.4.0** publicada só no Linux e republicada
em 17/12 após a correção do catálogo de traduções: os cinco pacotes e o `SHA256SUMS`; a versão
do Windows **não foi coberta por ora** e o Windows segue na **1.3.2**; o código traz os atalhos
clássicos, os marcadores, a faixa atual na fila e a Rádio local com histórico entre sessões).

## Onde estamos agora

| | |
|---|---|
| **Fase** | F0–F4C e **F5 fechadas**; fase **R** (revisão/alcance) aberta — R2.1 em andamento |
| **Em execução** | **Nada em andamento** — itens 49–51, 54–62 e 63 (D-185) aplicados, buildados e publicados na **1.4.0** (D-186); inclui as setas na Biblioteca (D-181), a faixa atual fora da playlist na sessão (D-182), os atalhos clássicos e marcadores (D-183), a linha da faixa atual na fila (D-184) e a Rádio local que lembra o histórico (D-185). Build local no SDK Flatpak (`BUILD_EXIT=0`, `ctest` 11/11), Flatpak local reinstalado e bundle validado na republicação, e cinco pacotes Linux reenviados em `dist/` com `SHA256SUMS`. Pedidos em aberto: item 52 (M3U/M3U8 no Windows) mapeado em `docs/WINDOWS.md` §4 item 21, item 53 (falha de tag em pasta CIFS) aguardando teste do autor no servidor. Validações externas que ainda faltam estão em `docs/WINDOWS.md` §4: botões do SMTC numa barra real, CI Windows em runner real, auto-update contra release real, troca de dispositivo de áudio em tempo real, DPI real/multimonitor/VM limpa; assinatura descartada por custo (sem certificado). Validação de escuta da rádio e visual da fila pelo autor pendente. |
| **Feito nesta rodada (13–14/12)** | port do Windows validado (D-172 e adendo); ambiente e build num script só (`scripts/setup-windows.ps1`, `build-windows.ps1`, `verify-windows-build.ps1`); documentação sincronizada com o código: namespace `wamp`, `libwamp` no diagrama, §8 do `ARCHITECTURE` com o SMTC, `metainfo`, R2.1i e `WINDOWS.md`; chrome próprio nas janelas auxiliares (Biblioteca/playlist externa com maximizar, diálogos só fechar); atualizações dentro do app (D-170, BACKLOG 43, R2.1j) com consulta à API do GitHub, `SHA256SUMS`, confirmação e ajudante de instalação no Windows; `build-packages.sh` passou a gerar `SHA256SUMS`; geometria persistente e encaixe magnético da Biblioteca/playlist externa (BACKLOG 44, commit `b3d790c`); correções do Equalizador e da taskbar (BACKLOG 45, commits `268fc54` e `48fdaea`); correções de robustez da revisão do Windows (BACKLOG 46, commits `6e50a8b` e `486058e`); ajustes de DPI/taskbar/ajudante/CI/assinatura e revisão do código Windows (BACKLOG 47, commits `33a92ab` e `6f8f611`); instância única/servidor local e entrega dos dados (BACKLOG 48, commits `b5b9b8a` e `537131e`); **publicação da 1.3.2 atualizada em 14/12**: push dos 39 commits, tag `v1.3.2` movida para o HEAD, release com os cinco Linux (recompilados) + `setup.exe` + `portable.zip` + `SHA256SUMS`, milestone #6 renomeada e descrita |
| **Feito em 15/12** | itens 8–12 da auditoria (manifesto Windows gerado da versão, rótulos, tagline, `docs/PRINCIPIOS.md`); **publicação da 1.3.3 (15/12) só no Linux**: os cinco pacotes Linux recompilados da árvore atual + `SHA256SUMS`, tag `v1.3.3` e milestone #7; **a versão do Windows não foi coberta por ora** (segue na 1.3.2); dívida técnica do `MainWindow` quitada (D-173): `PlaylistController`, `QueueController` e `LibraryController` extraídos para classes próprias (não-`QObject`, com `MainWindow*`), o restante dividido em `main_window_*.cpp`, helpers em `main_window_helpers.h/.cpp` e includes comuns em `main_window_common.h`; `main_window.cpp` caiu de 7.315 para 1.788 linhas, controladores com 571/188/1.004 linhas, `ctest` 11/11 verde (build no SDK Flatpak) e `lupdate` mantendo o contexto `MainWindow`; item 10 em `docs/PRINCIPIOS.md` (o Windows entra em janela, não a cada mudança); plano do Android registrado em `docs/ANDROID.md` (espera interna, D-175; validado em 15/12: interface reaproveitada em Qt Widgets com modo Android, o código novo é a camada de plataforma; QML só como opção de UX); assinatura dos releases mapeada com Sigstore/cosign keyless (D-176, R2.1k) — nada implementado; **vitrine pública ajustada (m29388)**: o `summary` do metainfo passou a dizer "verdadeiramente multiplataforma para desktop", sem citar o Android — o plano Android fica só nos documentos internos (`docs/ANDROID.md`, D-175, ROADMAP) |
| **Feito em 17/12** | itens 49–51 e 54–60 do `docs/BACKLOG.md` (D-177, D-178): Delete só com foco real na playlist/fila, aviso único com "Não mostrar novamente" e borda de 2 px + seleção não pintada fora de foco; "Adicionar à playlist" da Biblioteca passa a enfileirar as tags que faltam; `rebuildPlaylist` preserva rolagem e seleção (arrastar/reordenar não volta mais ao topo); play em estado `Idle` começa pela fila e, vazia, pela playlist; atalhos só da playlist ficam presos à lista (sem disparar na fila/Biblioteca), a fila ganhou navegação pelo `ShortcutOverride`, a Biblioteca perdeu o Delete duplicado e o `Alt+3` resolve Biblioteca/fila/playlist. Item 52 (M3U/M3U8 no Windows) mapeado em `docs/WINDOWS.md` §4 item 21; item 53 (gravação de tag em CIFS) diagnosticado como permissão do servidor. Build local no SDK Flatpak e `ctest` 11/11 verdes; **itens 49–51 e 54–61 commitados e empurrados em `d001182` em 17/12** (os rascunhos de Flathub ficaram de fora do commit). **Itens 58–59:** setas cobrem lista e viewport da playlist/fila e o botão "Limpar fila" esvazia a fila e encerra a estação local (D-179); strings novas no catálogo `i18n/amplia_en.ts`; **item 57 (D-180):** a rádio local e a de humor guardam as faixas escolhidas na sessão e só liberam repetição depois de esgotar as inéditas (ou quando nenhuma inédita passa no corte de pontuação); `playFromLibrary` e "Limpar fila" limpam o histórico, e a fila restaurada é reinjetada no histórico; build local no SDK Flatpak e `ctest` 11/11 verdes, Flatpak local reinstalado para teste (commit `491405f6...`); limpeza dos arquivos legados do Winamp (cópia duplicada, `.git` e `.flatpak-builder`; ~826 MB liberados, 59 GB livres no volume); **setas na Biblioteca (D-181):** `LibraryWindow` ganhou `ShortcutOverride` na tabela/viewport e foco inicial na tabela, com novo build local e `ctest` 11/11 verdes; Flatpak local reinstalado para teste (commit `f2934ace3047e57c77a9935159e8add43928efa3d0986bbeba659594f5a1e9ed`); **item 60 (D-182):** a faixa atual fora da playlist (rádio/fila) passa a ser gravada em `playback/current` e volta em pausa na sessão seguinte — perto do fim (menos de 15 s) ou quando é a atual da playlist a chave não é gravada, e a sessão seguinte pode começar pela próxima; a faixa restaurada da rádio entra em `stationPlayed_`; build local no SDK Flatpak e `ctest` 11/11 verdes, Flatpak local reinstalado para teste (commit `517565524e7f868b0fe1ccd38fa6c2508609152d379f821c2ab85f732cad9b73`); **item 61 (D-183):** atalhos clássicos (`Ctrl+J`, `1`…`0`, `J`/`Num .`, `Ctrl+Z`/`Ctrl+B`, `Alt+setas`, `Ctrl+F`, `Ctrl+V`), marcadores (`Ctrl+Alt+B`, `Ctrl+Alt+I`, `Alt+I`), nova seção na Ajuda PT/EN e catálogo `i18n/amplia_en.ts`; **sem build na rodada do 61** (não pedido); o build do item 62 em 17/12 compilou o 61 e passou `ctest` 11/11. **item 62 (D-184):** a faixa atual em reprodução/pausa aparece numa linha própria com ▶ no topo do bloco da fila (`QFrame#queueBox`), fora de `pathQueue_`; clicar dá foco e `Alt+3` mostra os metadados; some em `Idle`/`Erro`; sem strings novas; build local no SDK Flatpak (`BUILD_EXIT=0`, `ctest` 11/11), Flatpak local reinstalado (commit `6fd990…`), bundle `.flatpak` gerado e os cinco pacotes Linux refeitos em `dist/` + `SHA256SUMS`; validação visual pelo autor pendente. |
| **Feito em 17/12 (release 1.4.0)** | **Publicação da 1.4.0 (D-186, 17/12)**: itens 49–63 no `main` — atalhos clássicos e marcadores (D-183), faixa atual na fila (D-184) e Rádio local com histórico persistido + `armPlaycount` no gapless (D-185); correções de foco/sessão/uso dos itens 49–60. Versão 1.4.0 em `CMakeLists.txt`, `vcpkg.json`, `amplia.iss`, `verify-windows-build.ps1` e metainfo; README, `ROADMAP.md`, `WINDOWS.md` e `COMPARTILHAMENTO.md` atualizados. Build local no SDK Flatpak (`BUILD_EXIT=0`, `ctest` 11/11), Flatpak local e bundle recompilados na republicação e cinco pacotes reenviados em `dist/` com `SHA256SUMS`; catálogo corrigido (`&Marcadores`/`&Bookmarks`); tag `v1.4.0` movida e release com corpo bilíngue (changelog) e assets reenviados; sem build Windows (segue 1.3.2). |
| **Feito na 1.3.2** | os quatro pacotes Linux saem do mesmo AppDir, com Qt, FFmpeg, TagLib, SQLite, systemd e PipeWire dentro: AppImage, `.deb` e `.rpm` (nfpm) e portátil `.tar.gz`; base Debian 12 pelo FFmpeg 5 e pela glibc 2.36; shim de `clock_cast` para GCC 12; `docs/EMPACOTAMENTO.md` com os sintomas já vistos |
| **Feito na 1.3.1** | a fila divide a altura com a playlist num divisor arrastável, com cinco linhas visíveis de piso e a rolagem para o resto (D-165); `Alt+clique` na playlist enfileira e, de novo, tira da fila (D-166); critério único da avaliação (D-164): duas tentativas contadas no lote e ao tocar, estado 3 "não medir" com botão no Alt+3, motivo na lista das não medidas, e o critério escrito na janela de avaliação; o "i" virou link "Como a medição funciona" com caixa explicativa; botão "Avaliar BPM e tom" no rodapé da Biblioteca enquanto faltar medir (item 40); "i" ao lado da contagem na Rádio local e no Humor, com o texto encurtado e a explicação no tooltip (item 41); degradê de nível no espectro como no medidor (37.1); rodapé da Biblioteca separando medidas e herdadas; gapless não acrescenta faixa da estação à playlist (adendo da D-160); `Alt+clique` numa linha da fila tira a faixa |
| **Feito na 1.3.0** | estação não altera a playlist e o aviso do divisor aparece sempre (D-160); F5: TSV `norm/v1` por escopo, herança `analyzed = 2` + origem `shared`, consenso, duração ±3 s, nunca sobrescreve medição local (D-161); pré-visualização com resumo e "mostrar todas"; desfazer exato com recibo por faixa (D-163); texto de fora entra como `PlainText` e teto de 200 mil obras (D-162); README e ajuda com a função |
| **Esperando decisão sua** | trocar ou não o espaço de nomes `wamp`→`amplia`; Flathub é manual, você faz |
| **Na fila** | Ordem de 12/12 (fase R): R2.1 restante (h = CI publicar os cinco assets; e/f/g; AUR; 22.04), depois **F10** conversão, **F11** plugins, **F12** skins e **F13** perfis (condicional à adesão); busca de tags em pausa |

## O que está publicado

`v1.4.0` → https://github.com/cassiofiorin/Amplia/releases/tag/v1.4.0 — os cinco formatos Linux
(`.flatpak`, `.AppImage`, `.deb`, `.rpm` e `.tar.gz`) e o `SHA256SUMS`; atalhos clássicos,
marcadores, faixa atual na fila e Rádio local com histórico entre sessões (D-183–D-185).
**A versão do Windows não foi coberta** (D-174, D-186), e o Windows continua na 1.3.2. O corpo
da release é o changelog público (o projeto não tem `CHANGELOG.md`). Republicada em 17/12 para
corrigir a tradução inglesa do menu Marcadores: catálogo, cinco pacotes, `SHA256SUMS`, tag e
assets foram reenviados.

`v1.3.3` → https://github.com/cassiofiorin/Amplia/releases/tag/v1.3.3 (milestone #7 fechada,
CI verde) — os cinco formatos Linux (`.flatpak`, `.AppImage`, `.deb`, `.rpm` e `.tar.gz`) e o
`SHA256SUMS`; **a versão do Windows não foi coberta nesta release** (D-174), e o Windows
continua na 1.3.2.

`v1.3.2` → https://github.com/cassiofiorin/Amplia/releases/tag/v1.3.2 (milestone #6 fechada,
CI verde) — os cinco formatos Linux (`.flatpak`, `.AppImage`, `.deb`, `.rpm` e `.tar.gz`), o
instalador e o portátil do **Windows**, todos com Qt, FFmpeg e TagLib dentro (D-169, D-172), e
o `SHA256SUMS` que o atualizador confere. Antes dela, `v1.3.1`, `v1.3.0`, `v1.2.0` e `v1.1.1`
têm release e asset; as releases até a 1.3.1 levam os ganchos de teste compilados, a 1.3.2 não.

**Contagem do port do Windows**: foram **38 commits**, feitos na instância Windows a partir de
`8c74617`. O commit `8f2d42d` (documentação sincronizada, da instância Linux) ficou no meio da
série e **não entra na numeração do port** — por isso `main` tem 39 commits desde `8c74617`
enquanto o texto do port fala em 38.

Entregue desde a 1.0.0: autotag por texto (MusicBrainz), lote de 250 com fila persistida, revisão
página por página com consenso, busca do disco inteiro (opt-in), diário com desfazer, escrita por
remuxagem (`.m4a` incluído), hífen normalizado, carimbo de tag escrita pelo app, capa de álbum
(cache, 18 px na lista, painel por largura), dormir, anúncio honesto do scrobbling, grade de
controles e janela que não corta botão.

## O que vem depois, na ordem acordada

1. **R2.1 restante** — CI que gera uma release só com os cinco assets Linux e o Windows
   (R2.1h), AUR, importar dados do Flatpak, Ubuntu 22.04; Flathub é manual, você faz.
2. **F10 — Conversão de formatos** — 8–16 h estimadas, curto 3–4 h.
3. **F11 — plugins `.so`** e **F12 — skins `.wsz`** (fim da fila, comunidade pode assumir).
4. **F13 — perfis compartilhados** (condicional à adesão; porta da 2.0).
5. Itens de QoL que sobrarem do seu uso (`docs/BACKLOG.md`).

Mapa completo, com escopo e critério de cada fase: `docs/ROADMAP.md`.

## Fronteiras de decisão (para você não ser surpreendido)

| eu faço sem perguntar | eu paro e pergunto |
|---|---|
| implementar item já aprovado, com testes e commits | mudar comportamento que você já definiu |
| documentar decisão em `DECISIONS.md` e item em `BACKLOG.md` | subir versão, publicar release ou apagar arquivos seus |
| corrigir defeito que quebra build ou teste | reordenar fases ou cortar escopo |
| compilar durante uma fase autorizada | testar com áudio audível ou mexer na sua playlist |

## Regra de manutenção

Eu atualizo este arquivo **no começo e no fim de cada bloco de trabalho** e abro cada resposta com
uma linha de posição no formato `fase · item · pendência sua`. Se a linha e este documento
divergirem, o documento vale — e é sinal de que eu esqueci de atualizar.

- Esquema 5: motivo da faixa não medida (`analysis_state`/`analysis_note`/`analysis_attempts`), teto de duas tentativas, aviso na Alt+3 e resumo por motivo no fim da passada (D-157).

- Presets do Humor recalibrados com as 6.924 faixas medidas: Treino × Trabalho duro de 11/20 para 2/20 em comum (D-158).
- Oitavo preset "Estrada" medido e incluído (D-158, adendo) e a lista "Faixas não medidas…" em Opções, agrupada por motivo com "re-medir estas" (D-159).
- A estação passou a morar na fila de verdade: painel abre ao começar, Tocar no nó da Rádio local inicia a estação, estado (tipo+semente) persiste com a fila e há aviso no divisor quando a fila está vazia (D-160).
- F5 começou pelo arquivo, sem rede: Opções ▸ Exportar análises… / Importar análises… (D-161). Exporta só o que foi medido aqui, importa como prior com 70% da confiança e nunca sobrescreve medição local.
