# Estado do projeto

Documento de acompanhamento — existe para você não precisar perguntar em que fase estamos.
Atualizado em **15/12/2026, 13:30** (versão **1.3.3** publicada só no Linux: os cinco
pacotes e o `SHA256SUMS`; a versão do Windows **não foi coberta por ora** e o Windows segue na
**1.3.2**; o código traz os controladores do `MainWindow` extraídos, a janela dividida em
arquivos e o princípio 10 dos `PRINCIPIOS.md`).

## Onde estamos agora

| | |
|---|---|
| **Fase** | F0–F4C e **F5 fechadas**; fase **R** (revisão/alcance) aberta — R2.1 em andamento |
| **Em execução** | **Nada em andamento** — a **1.3.3** foi publicada em 15/12 com os cinco pacotes Linux (Windows não coberto; segue na 1.3.2), e o autor foi avisado. Aguardando o autor. Validações externas que ainda faltam estão em `docs/WINDOWS.md` §4: botões do SMTC numa barra real, CI Windows em runner real, auto-update contra release real, troca de dispositivo de áudio em tempo real, DPI real/multimonitor/VM limpa; assinatura descartada por custo (sem certificado). |
| **Feito nesta rodada (13–14/12)** | port do Windows validado (D-172 e adendo); ambiente e build num script só (`scripts/setup-windows.ps1`, `build-windows.ps1`, `verify-windows-build.ps1`); documentação sincronizada com o código: namespace `wamp`, `libwamp` no diagrama, §8 do `ARCHITECTURE` com o SMTC, `metainfo`, R2.1i e `WINDOWS.md`; chrome próprio nas janelas auxiliares (Biblioteca/playlist externa com maximizar, diálogos só fechar); atualizações dentro do app (D-170, BACKLOG 43, R2.1j) com consulta à API do GitHub, `SHA256SUMS`, confirmação e ajudante de instalação no Windows; `build-packages.sh` passou a gerar `SHA256SUMS`; geometria persistente e encaixe magnético da Biblioteca/playlist externa (BACKLOG 44, commit `b3d790c`); correções do Equalizador e da taskbar (BACKLOG 45, commits `268fc54` e `48fdaea`); correções de robustez da revisão do Windows (BACKLOG 46, commits `6e50a8b` e `486058e`); ajustes de DPI/taskbar/ajudante/CI/assinatura e revisão do código Windows (BACKLOG 47, commits `33a92ab` e `6f8f611`); instância única/servidor local e entrega dos dados (BACKLOG 48, commits `b5b9b8a` e `537131e`); **publicação da 1.3.2 atualizada em 14/12**: push dos 39 commits, tag `v1.3.2` movida para o HEAD, release com os cinco Linux (recompilados) + `setup.exe` + `portable.zip` + `SHA256SUMS`, milestone #6 renomeada e descrita |
| **Feito em 15/12** | itens 8–12 da auditoria (manifesto Windows gerado da versão, rótulos, tagline, `docs/PRINCIPIOS.md`); **publicação da 1.3.3 (15/12) só no Linux**: os cinco pacotes Linux recompilados da árvore atual + `SHA256SUMS`, tag `v1.3.3` e milestone #7; **a versão do Windows não foi coberta por ora** (segue na 1.3.2); dívida técnica do `MainWindow` quitada (D-173): `PlaylistController`, `QueueController` e `LibraryController` extraídos para classes próprias (não-`QObject`, com `MainWindow*`), o restante dividido em `main_window_*.cpp`, helpers em `main_window_helpers.h/.cpp` e includes comuns em `main_window_common.h`; `main_window.cpp` caiu de 7.315 para 1.788 linhas, controladores com 571/188/1.004 linhas, `ctest` 11/11 verde (build no SDK Flatpak) e `lupdate` mantendo o contexto `MainWindow`; item 10 em `docs/PRINCIPIOS.md` (o Windows entra em janela, não a cada mudança); plano do Android registrado em `docs/ANDROID.md` (espera interna, D-175; validado em 15/12: interface reaproveitada em Qt Widgets com modo Android, o código novo é a camada de plataforma; QML só como opção de UX); assinatura dos releases mapeada com Sigstore/cosign keyless (D-176, R2.1k) — nada implementado; **vitrine pública ajustada (m29388)**: o `summary` do metainfo passou a dizer "verdadeiramente multiplataforma para desktop", sem citar o Android — o plano Android fica só nos documentos internos (`docs/ANDROID.md`, D-175, ROADMAP) |
| **Feito na 1.3.2** | os quatro pacotes Linux saem do mesmo AppDir, com Qt, FFmpeg, TagLib, SQLite, systemd e PipeWire dentro: AppImage, `.deb` e `.rpm` (nfpm) e portátil `.tar.gz`; base Debian 12 pelo FFmpeg 5 e pela glibc 2.36; shim de `clock_cast` para GCC 12; `docs/EMPACOTAMENTO.md` com os sintomas já vistos |
| **Feito na 1.3.1** | a fila divide a altura com a playlist num divisor arrastável, com cinco linhas visíveis de piso e a rolagem para o resto (D-165); `Alt+clique` na playlist enfileira e, de novo, tira da fila (D-166); critério único da avaliação (D-164): duas tentativas contadas no lote e ao tocar, estado 3 "não medir" com botão no Alt+3, motivo na lista das não medidas, e o critério escrito na janela de avaliação; o "i" virou link "Como a medição funciona" com caixa explicativa; botão "Avaliar BPM e tom" no rodapé da Biblioteca enquanto faltar medir (item 40); "i" ao lado da contagem na Rádio local e no Humor, com o texto encurtado e a explicação no tooltip (item 41); degradê de nível no espectro como no medidor (37.1); rodapé da Biblioteca separando medidas e herdadas; gapless não acrescenta faixa da estação à playlist (adendo da D-160); `Alt+clique` numa linha da fila tira a faixa |
| **Feito na 1.3.0** | estação não altera a playlist e o aviso do divisor aparece sempre (D-160); F5: TSV `norm/v1` por escopo, herança `analyzed = 2` + origem `shared`, consenso, duração ±3 s, nunca sobrescreve medição local (D-161); pré-visualização com resumo e "mostrar todas"; desfazer exato com recibo por faixa (D-163); texto de fora entra como `PlainText` e teto de 200 mil obras (D-162); README e ajuda com a função |
| **Esperando decisão sua** | trocar ou não o espaço de nomes `wamp`→`amplia`; Flathub é manual, você faz |
| **Na fila** | Ordem de 12/12 (fase R): R2.1 restante (h = CI publicar os cinco assets; e/f/g; AUR; 22.04), depois **F10** conversão, **F11** plugins, **F12** skins e **F13** perfis (condicional à adesão); busca de tags em pausa |

## O que está publicado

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
