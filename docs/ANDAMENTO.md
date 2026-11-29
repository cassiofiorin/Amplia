# Estado do projeto

Documento de acompanhamento — existe para você não precisar perguntar em que fase estamos.
Atualizado em **29/11/2026, 01:28** (commit-base `f8c6a40`).

## Onde estamos agora

| | |
|---|---|
| **Fase** | F4 fechada, **1.1.0 publicada**. Nenhuma fase aberta. |
| **Em execução** | **acúmulo de usabilidade** — você usa e reporta, eu anoto; correções em lote quando o ritmo cair |
| **Na fila do próximo lote** | `ac02ab3` dedupe ao adicionar · item 30 marcar a faixa tocando (Biblioteca + Ir para a faixa) · item 31 remover faixas repetidas |
| **Gatilho do lote** | **22 itens acumulados** — o mesmo tamanho do lote anterior, que levou 1 h 46 — **ou antes, se você pedir** (hoje: **3 de 22**) |
| **Esperando decisão sua** | nada bloqueando |
| **Próxima fase** | **F4B — Conversão de formatos** (não iniciada) |

## O que está publicado

`v1.1.1` → https://github.com/cassiofiorin/Amplia/releases/tag/v1.1.1 (milestone #3 fechada, CI verde) —
correção crítica: a fila do painel passou a ser consumida pelo playback (D-155).
**No `main`, ainda sem release:** `ac02ab3` — "Adicionar à playlist" não cria mais linha
repetida (entra na próxima build, por decisão sua).

Entregue desde a 1.0.0: autotag por texto (MusicBrainz), lote de 250 com fila persistida, revisão
página por página com consenso, busca do disco inteiro (opt-in), diário com desfazer, escrita por
remuxagem (`.m4a` incluído), hífen normalizado, carimbo de tag escrita pelo app, capa de álbum
(cache, 18 px na lista, painel por largura), dormir, anúncio honesto do scrobbling, grade de
controles e janela que não corta botão.

## O que vem depois, na ordem acordada

1. **Rodada de uso da 1.1.0** (sua) — impressões viram issues.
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
