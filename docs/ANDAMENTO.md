# Estado do projeto

Documento de acompanhamento — existe para você não precisar perguntar em que fase estamos.
Atualizado em **13/12/2026, 19:20** (versão **1.3.2** publicada; ambiente do Windows instalado e primeiro build rodando).

## Onde estamos agora

| | |
|---|---|
| **Fase** | F4 fechada; **F5 fechada nesta versão** — exportar, pré-visualizar, importar e desfazer; F5 restante (repositório público) fora do escopo da 1.3.0 |
| **Em execução** | **R2.1i Windows**: ambiente instalado (VS 2022 Build Tools, Qt 6.8.3, vcpkg, CMake 3.31.8, Git 2.56.1, Inno 6.7.3 por usuário) e **primeiro build rodando** num clone sem espaços (`J:\Amplia\amplia-win`); correções commitadas (`vcpkg_installed`, `Microsoft::CppWinRT`+`windowsapp` no SMTC, miniatura do SMTC, `scripts/verify-windows-build.ps1`); validação pendente. Ver `docs/WINDOWS.md` seção 8 |
| **Feito nesta rodada (13/12)** | port do Windows: costuras separadas sem tocar no Linux, decisão e checklist em **D-172** e `docs/WINDOWS.md`; ambiente Windows instalado e primeiro build disparado; script de verificação do build/instalador; miniatura no SMTC; docs sem o nome antigo (89 ocorrências, 0 links quebrados); nenhum comportamento de Linux mudou |
| **Feito na 1.3.2** | os quatro pacotes Linux saem do mesmo AppDir, com Qt, FFmpeg, TagLib, SQLite, systemd e PipeWire dentro: AppImage, `.deb` e `.rpm` (nfpm) e portátil `.tar.gz`; base Debian 12 pelo FFmpeg 5 e pela glibc 2.36; shim de `clock_cast` para GCC 12; `docs/EMPACOTAMENTO.md` com os sintomas já vistos |
| **Feito na 1.3.1** | a fila divide a altura com a playlist num divisor arrastável, com cinco linhas visíveis de piso e a rolagem para o resto (D-165); `Alt+clique` na playlist enfileira e, de novo, tira da fila (D-166); critério único da avaliação (D-164): duas tentativas contadas no lote e ao tocar, estado 3 "não medir" com botão no Alt+3, motivo na lista das não medidas, e o critério escrito na janela de avaliação; o "i" virou link "Como a medição funciona" com caixa explicativa; botão "Avaliar BPM e tom" no rodapé da Biblioteca enquanto faltar medir (item 40); "i" ao lado da contagem na Rádio local e no Humor, com o texto encurtado e a explicação no tooltip (item 41); degradê de nível no espectro como no medidor (37.1); rodapé da Biblioteca separando medidas e herdadas; gapless não acrescenta faixa da estação à playlist (adendo da D-160); `Alt+clique` numa linha da fila tira a faixa |
| **Feito na 1.3.0** | estação não altera a playlist e o aviso do divisor aparece sempre (D-160); F5: TSV `norm/v1` por escopo, herança `analyzed = 2` + origem `shared`, consenso, duração ±3 s, nunca sobrescreve medição local (D-161); pré-visualização com resumo e "mostrar todas"; desfazer exato com recibo por faixa (D-163); texto de fora entra como `PlainText` e teto de 200 mil obras (D-162); README e ajuda com a função |
| **Esperando decisão sua** | nada nesta versão: autorizada a publicação como marco |
| **Na fila** | Ordem redefinida em 11/12: (1) QoL curto (40, 41, 37.1) + F5 resto; (2) **F7a–d + F7g** (formatos de instalação e importar dados do Flatpak); (3) F7h/F7f (release única, Flathub); (4) **F7i Windows**; (5) F4B conversão; (6) F6 perfis, condicional à adesão |

## O que está publicado

`v1.1.1` → https://github.com/cassiofiorin/Amplia/releases/tag/v1.1.1 (milestone #3 fechada, CI verde) —
correção crítica: a fila do painel passou a ser consumida pelo playback (D-155).
**No `main`, ainda sem release:** `ac02ab3` (dedupe ao adicionar) e o lote de usabilidade de
10/12 — itens 30 (marca da faixa tocando), 31 (remover repetidas), 32 (relevo dos botões),
33 (ordem da estação na prévia), 34 (grade da busca/filtros), 35 (texto do progresso),
36 (análise só grava quando parece música), 37 (RMS por nível) e 39 (PT-BR).

Entregue desde a 1.0.0: autotag por texto (MusicBrainz), lote de 250 com fila persistida, revisão
página por página com consenso, busca do disco inteiro (opt-in), diário com desfazer, escrita por
remuxagem (`.m4a` incluído), hífen normalizado, carimbo de tag escrita pelo app, capa de álbum
(cache, 18 px na lista, painel por largura), dormir, anúncio honesto do scrobbling, grade de
controles e janela que não corta botão.

## O que vem depois, na ordem acordada

1. **Fechar o lote de 10/12** — build autorizada, teste de ponta a ponta, catálogo de
   traduções e versão nova (a definir com você).
2. **F4B — Conversão de formatos** — 8–16 h estimadas, curto 3–4 h.
3. Itens de QoL que sobrarem do seu uso (`docs/BACKLOG.md`).
4. **F5/F6 — colaborativas** (análises e perfis, conforme `docs/COMPARTILHAMENTO.md`).
5. **F8 — empacotamento** (Linux primeiro, Windows dentro da fase como `F8i`).
6. **F9 — skins `.wsz`** e **F10 — plugins** (fim da fila, comunidade pode assumir).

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
