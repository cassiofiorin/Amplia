# Estado do projeto

Documento de acompanhamento — existe para você não precisar perguntar em que fase estamos.
Atualizado em **10/12/2026, 15:20** (commit-base `67b3130`).

## Onde estamos agora

| | |
|---|---|
| **Fase** | F4 fechada, **1.1.1 publicada**. Nenhuma fase aberta. |
| **Em execução** | **lote de usabilidade de 10/12** — itens 30 a 38 compilados e testados, prontos para versão |
| **Na fila do próximo lote** | item **36.1** (trecho medido no Alt+3) · item **37.1** (gradiente do espectro) |
| **Gatilho do lote** | fechado por pedido seu em 10/12: "vamos trabalhar com esses 9 itens agora" |
| **Esperando decisão sua** | **cortar versão e publicar** o lote (1.2.0 ou outro número) — nada bloqueando o uso local |
| **Próxima fase** | **F4B — Conversão de formatos** (não iniciada) |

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
