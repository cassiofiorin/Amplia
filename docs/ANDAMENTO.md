# Estado do projeto

Documento de acompanhamento — existe para você não precisar perguntar em que fase estamos.
Atualizado em **14/12/2026, 18:42** (versão **1.3.2** publicada; port do Windows compilando,
rodando, empacotando e pronto para publicação — build final `537131e`, hashes em
`docs/WINDOWS.md` —, com chrome próprio, atualizações dentro do app, persistência de
geometria/encaixe das janelas auxiliares, correções do Equalizador/taskbar, correções de
robustez da revisão do Windows, ajustes de DPI/taskbar e instância única, ainda sem release
Windows publicada).

## Onde estamos agora

| | |
|---|---|
| **Fase** | F0–F4C e **F5 fechadas**; fase **R** (revisão/alcance) aberta — R2.1 em andamento |
| **Em execução** | **R2.1i Windows**: compila com MSVC, os onze testes passam, o `.exe` toca a biblioteca do `cassio_arquivos` e o instalador e o portátil são gerados. Em 14/12 foram corrigidos o redimensionamento da janela sem moldura, o layout compacto, o seek arrastado e a taxa do WASAPI; depois vieram o chrome próprio em todas as janelas auxiliares (a ML só maximiza), o feedback do `QMenuBar`, o auto-update (D-170) com aviso pendente no rodapé e a persistência nativa de posição/tamanho com encaixe magnético da Biblioteca e da playlist externa. No commit `268fc54` entraram a moldura do Equalizador ao reabrir, o ícone na taskbar, o título rolante e os botões de mídia na miniatura; o commit `48fdaea` refaz a adição dos botões no `TaskbarButtonCreated` e retira a capa da miniatura, pois `SetThumbnailClip` retorna S_OK sem efeito nesta taskbar Windows 11 (decisão do autor, m03349). No commit `6e50a8b` entraram as correções de robustez da revisão do Windows (moldura maximizada/hit-test, taskbar, remux, playlists, auto-update, instância única/argumentos, geometria e WASAPI/SMTC); o complemento `486058e` restringe o desconto da borda maximizada a quando o Windows estende a janela além da área de trabalho (na principal, cliente final 2560x1032 em 2560x1032); o upgrade de `97b23bf` para `486058e` foi ensaiado em `%TEMP%` preservando INI e biblioteca. Nos commits `33a92ab` e `6f8f611` entraram a geometria lógica com versão (DPI), o vão vertical de 8 px e o compacto natural de 283 px, o limite do painel integrado à área útil, a largura fixa do botão da taskbar (40 U+00A0), o ajudante com BOM/pendência/rollback/limpeza/log preservado, o gate de `ctest` e o zip portátil no CI, o gancho de assinatura via `signtool` (release sem certificado por decisão do autor) e a recriação do `ITaskbarList3`; no commit `b5b9b8a` a corrida da instância única foi fechada com mutex + `listen` antes de mostrar e `QLocalServer::UserAccessOption`, validado com duas instâncias simultâneas (1 processo) e `--preferences`. No commit `537131e` a instância única passou a conferir a entrega dos dados (write completo, `waitForBytesWritten` só com bytes pendentes e `bytesToWrite()` zerado antes de desconectar). A build final do `537131e` tem setup 25.384.938 bytes (`6e0513c57a4f3e4d8469aa8ae7a638f3f9ac6c585e09baaa0cd628ddb7705767`) e portátil 33.096.468 bytes (`02a3abd595a907784544cc089c613eeb629583d2bd50db7ac0ab2f3bcbd9911d`); `ctest` 11/11, `verify-windows-build.ps1` sem falhas, sucesso/falha do ajudante em portátil e `612x1030` com a INI do autor em cópia. Falta: validar download/instalação contra uma release real (a v1.3.2 não tem asset Windows), botões do SMTC numa barra real, CI Windows (a única execução falhou no *Configure*), troca de dispositivo de áudio em tempo real, DPI real/multimonitor/VM limpa; assinatura descartada por custo (sem certificado). Ver `docs/WINDOWS.md` |
| **Feito nesta rodada (13–14/12)** | port do Windows validado (D-172 e adendo); ambiente e build num script só (`scripts/setup-windows.ps1`, `build-windows.ps1`, `verify-windows-build.ps1`); documentação sincronizada com o código: namespace `wamp`, `libwamp` no diagrama, §8 do `ARCHITECTURE` com o SMTC, `metainfo`, R2.1i e `WINDOWS.md`; chrome próprio nas janelas auxiliares (Biblioteca/playlist externa com maximizar, diálogos só fechar); atualizações dentro do app (D-170, BACKLOG 43, R2.1j) com consulta à API do GitHub, `SHA256SUMS`, confirmação e ajudante de instalação no Windows; `build-packages.sh` passou a gerar `SHA256SUMS`; geometria persistente e encaixe magnético da Biblioteca/playlist externa (BACKLOG 44, commit `b3d790c`); correções do Equalizador e da taskbar (BACKLOG 45, commits `268fc54` e `48fdaea`); correções de robustez da revisão do Windows (BACKLOG 46, commits `6e50a8b` e `486058e`); ajustes de DPI/taskbar/ajudante/CI/assinatura e revisão do código Windows (BACKLOG 47, commits `33a92ab` e `6f8f611`); instância única/servidor local e entrega dos dados (BACKLOG 48, commits `b5b9b8a` e `537131e`) |
| **Feito na 1.3.2** | os quatro pacotes Linux saem do mesmo AppDir, com Qt, FFmpeg, TagLib, SQLite, systemd e PipeWire dentro: AppImage, `.deb` e `.rpm` (nfpm) e portátil `.tar.gz`; base Debian 12 pelo FFmpeg 5 e pela glibc 2.36; shim de `clock_cast` para GCC 12; `docs/EMPACOTAMENTO.md` com os sintomas já vistos |
| **Feito na 1.3.1** | a fila divide a altura com a playlist num divisor arrastável, com cinco linhas visíveis de piso e a rolagem para o resto (D-165); `Alt+clique` na playlist enfileira e, de novo, tira da fila (D-166); critério único da avaliação (D-164): duas tentativas contadas no lote e ao tocar, estado 3 "não medir" com botão no Alt+3, motivo na lista das não medidas, e o critério escrito na janela de avaliação; o "i" virou link "Como a medição funciona" com caixa explicativa; botão "Avaliar BPM e tom" no rodapé da Biblioteca enquanto faltar medir (item 40); "i" ao lado da contagem na Rádio local e no Humor, com o texto encurtado e a explicação no tooltip (item 41); degradê de nível no espectro como no medidor (37.1); rodapé da Biblioteca separando medidas e herdadas; gapless não acrescenta faixa da estação à playlist (adendo da D-160); `Alt+clique` numa linha da fila tira a faixa |
| **Feito na 1.3.0** | estação não altera a playlist e o aviso do divisor aparece sempre (D-160); F5: TSV `norm/v1` por escopo, herança `analyzed = 2` + origem `shared`, consenso, duração ±3 s, nunca sobrescreve medição local (D-161); pré-visualização com resumo e "mostrar todas"; desfazer exato com recibo por faixa (D-163); texto de fora entra como `PlainText` e teto de 200 mil obras (D-162); README e ajuda com a função |
| **Esperando decisão sua** | publicar a build do Windows (e quando); trocar ou não o espaço de nomes `wamp`→`amplia`; Flathub é manual, você faz |
| **Na fila** | Ordem de 12/12 (fase R): R2.1 restante (h = CI publicar os cinco assets; e/f/g; AUR; 22.04), depois **F10** conversão, **F11** plugins, **F12** skins e **F13** perfis (condicional à adesão); busca de tags em pausa |

## O que está publicado

`v1.3.2` → https://github.com/cassiofiorin/Amplia/releases/tag/v1.3.2 (milestone #6 fechada,
CI verde) — cinco formatos: `.flatpak`, `.AppImage`, `.deb`, `.rpm` e `.tar.gz`, todos com
Qt, FFmpeg e TagLib dentro (D-169). Antes dela, `v1.3.1`, `v1.3.0`, `v1.2.0` e `v1.1.1` têm
release e asset; as releases até a 1.3.1 levam os ganchos de teste compilados, a 1.3.2 não.

**Fora das releases**: o port do Windows (38 commits locais a partir de `8c74617`, build final
`537131e`, ainda sem push), incluindo o chrome próprio e as atualizações dentro do app — nada
disso está no GitHub.

Entregue desde a 1.0.0: autotag por texto (MusicBrainz), lote de 250 com fila persistida, revisão
página por página com consenso, busca do disco inteiro (opt-in), diário com desfazer, escrita por
remuxagem (`.m4a` incluído), hífen normalizado, carimbo de tag escrita pelo app, capa de álbum
(cache, 18 px na lista, painel por largura), dormir, anúncio honesto do scrobbling, grade de
controles e janela que não corta botão.

## O que vem depois, na ordem acordada

1. **R2.1 restante** — publicação do Windows (com o instalador refeito), CI que assina e
   publica os cinco assets (R2.1h), AUR, Ubuntu 22.04; Flathub é manual, você faz.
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
