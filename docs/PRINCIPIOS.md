# Princípios

Este é o documento único dos princípios que guiam o Amplia. As decisões específicas,
com contexto e consequência, ficam em [`DECISIONS.md`](DECISIONS.md); aqui está a
postura que vale por trás delas.

## 1. Independente, e reimplementado do zero

- O Amplia é um projeto independente: não tem vínculo com a Nullsoft, a Winamp ou a
  Llama Group, e não distribui código nem artefatos da marca.
- O comportamento do Winamp é a **especificação**; o código é escrito do zero e nenhum
  arquivo do fonte original entra no repositório (D-007).
- A origem do código é declarada no README: ele foi escrito em parceria com um agente de
  IA; as decisões de projeto, o escopo, os testes de aceitação e o README são do autor.
  Quem reconhecer um trecho de origem externa abre uma issue. O registro da construção
  está em [`NOTAS-DE-SESSAO.md`](NOTAS-DE-SESSAO.md).

## 2. Local primeiro, sem conta e sem telemetria

- Biblioteca, fila, playlist e preferências vivem na máquina de quem usa; o projeto não
  tem servidor.
- Sem telemetria e sem conta obrigatória. A rede só entra quando o usuário pede
  (verificar atualizações, buscar tags no MusicBrainz) ou configura um serviço
  (Last.fm, ListenBrainz); falha de rede nunca bloqueia o player (D-170).

## 3. Os arquivos são do usuário

- O app não move, renomeia nem apaga arquivo de música; remover da biblioteca é remover
  do índice, não do disco.
- Escrita de tag pede revisão e desfazer; importação de análises tem pré-visualização,
  teto e recibo de desfazer (D-161, D-162, D-163).
- Texto de fora (tag, nome de arquivo, nome de caminho) é exibido como **dado**, nunca
  como marcação (D-162).
- Ganchos de teste não são compilados na release (D-168).

## 4. Atualizar com aviso e prova

- O app consulta a release pública, baixa o pacote e exige o `SHA256SUMS`, conferindo
  tamanho e SHA-256 (D-170).
- Nunca se substitui em execução: encerra pelo caminho normal, e um ajudante espera o
  processo sair, guarda o arquivo atual como `.bak-<versão>`, troca pelo novo e restaura
  o backup em falha.
- Sem `pkexec`/`sudo` pelo app: `.deb` e `.rpm` abrem o instalador gráfico do sistema;
  AppImage troca a si próprio; `.tar.gz` é revelado na pasta; Flatpak mostra
  `flatpak update`.

## 5. Sem privilégio

- O app funciona com as permissões de quem usa: instalador do Windows por usuário (sem
  UAC), Flatpak em sandbox, instância única restrita ao usuário.
- Nada de elevação para funcionar ou para atualizar.

## 6. Código aberto, com origem declarada

- Licença GPL-3.0-or-later, com licença comercial sob consulta (D-079): derivado
  distribuído continua aberto.
- Origem do código e papel da IA declarados no README (ver 1); o registro de como o
  projeto foi construído está em [`NOTAS-DE-SESSAO.md`](NOTAS-DE-SESSAO.md).

## 7. Provar antes de prometer

- Uma fase só começa quando a anterior toca de ponta a ponta e tem critério de pronto.
- Testes de unidade e CI (compilação, testes e **0 textos pendentes de tradução**) rodam
  a cada push.
- Quando algo ainda não foi validado (um runner, uma VM limpa), a documentação diz que
  falta, em vez de dizer que funciona (D-172).

## 8. Todos os formatos, todas as plataformas

- Cada fase concluída publica todos os formatos disponíveis (D-130), com checksums nos
  arquivos publicados.
- O núcleo (motor, biblioteca, tags, scrobbling) não depende da interface; Linux e
  Windows compartilham as mesmas peças (PipeWire/MPRIS e WASAPI/SMTC).

## 9. Em português e inglês

- O português é o idioma-fonte e o inglês é completo; toda string nasce em `tr()` e o CI
  falha se um texto novo ficar fora do `.ts`.

## 10. O Windows entra em janela, não a cada mudança

- No Windows só entram correções maiores, bugs críticos reportados e o lançamento de
  funcionalidades novas. O resto se acumula e espera.
- O Windows é hoje a plataforma mais cara de manter (compilador, Qt empacotado,
  instalador, validação manual). Deixar as mudanças acumularem com documentação e
  instruções de build prontas deixa cada entrada mais barata e segura.
- Quem usa o Windows recebe a release que traz novidades, não uma build a cada correção
  pequena.

---

# Principles (English)

This is the single document of the principles that guide Amplia. The specific decisions,
with context and consequence, live in [`DECISIONS.md`](DECISIONS.md); this is the stance
behind them.

## 1. Independent, and reimplemented from scratch

- Amplia is an independent project: it has no relationship with Nullsoft, Winamp or the
  Llama Group, and it distributes neither code nor brand artifacts.
- Winamp behavior is the **specification**; the code is written from scratch and no file
  from the original source enters this repository (D-007).
- The origin of the code is declared in the README: it was written with an AI agent; the
  project decisions, the scope, the acceptance tests and the README are the author's.
  Anyone who recognizes an externally sourced excerpt opens an issue. The record of how
  the project was built is in [`NOTAS-DE-SESSAO.md`](NOTAS-DE-SESSAO.md).

## 2. Local first, no account and no telemetry

- Library, queue, playlist and preferences live on the user's machine; the project has
  no server.
- No telemetry and no required account. Network access only happens when the user asks
  (check for updates, look up tags on MusicBrainz) or configures a service (Last.fm,
  ListenBrainz); a network failure never blocks the player (D-170).

## 3. The files belong to the user

- The app never moves, renames or deletes a music file; removing from the library
  removes it from the index, not from disk.
- Tag writing asks for review and can be undone; analysis import has a preview, a cap
  and an undo receipt (D-161, D-162, D-163).
- Outside text (tag, file name, path name) is displayed as **data**, never as markup
  (D-162).
- Test hooks are not compiled into the release (D-168).

## 4. Update with notice and proof

- The app checks the public release, downloads the package and requires `SHA256SUMS`,
  checking size and SHA-256 (D-170).
- It never replaces itself while running: it exits through the normal path, and a helper
  waits for the process to end, keeps the current file as `.bak-<version>`, swaps in the
  new one and restores the backup on failure.
- No `pkexec`/`sudo` from the app: `.deb` and `.rpm` open the system's graphical
  installer; the AppImage replaces itself; `.tar.gz` is revealed in its folder; Flatpak
  shows `flatpak update`.

## 5. No privilege

- The app works with the user's permissions: per-user Windows installer (no UAC), Flatpak
  sandbox, single-instance server restricted to the user.
- No elevation to run or to update.

## 6. Open code, with declared origin

- GPL-3.0-or-later, with a commercial license on request (D-079): a distributed derivative
  stays open.
- Code origin and the AI's role are declared in the README (see 1); the record of how the
  project was built is in [`NOTAS-DE-SESSAO.md`](NOTAS-DE-SESSAO.md).

## 7. Prove before promising

- A phase only starts when the previous one works end to end and has a verifiable
  done criterion.
- Unit tests and CI (build, tests and **0 pending translation texts**) run on every push.
- When something has not been validated yet (a runner, a clean VM), the documentation says
  so instead of saying it works (D-172).

## 8. Every format, every platform

- Each completed phase publishes every available format (D-130), with checksums in the
  published files.
- The core (engine, library, tags, scrobbling) does not depend on the UI; Linux and
  Windows share the same pieces (PipeWire/MPRIS and WASAPI/SMTC).

## 9. In Portuguese and English

- Portuguese is the source language and English is complete; every string starts in
  `tr()` and CI fails if a new text is missing from the `.ts`.

## 10. Windows ships in batches, not on every change

- Windows only gets major fixes, critical reported bugs, and the release of new
  features. Everything else accumulates and waits.
- Windows is today the most expensive platform to maintain (compiler, bundled Qt,
  installer, manual validation). Letting changes accumulate with documentation and build
  instructions ready makes each entry cheaper and safer.
- Windows users get the release that brings features, not a build for every minor fix.
