# Empacotamento Linux (R2.1)

Este documento é o "como repetir" do empacotamento. Ele existe porque o primeiro
AppImage funcionou só depois de três correções de biblioteca, e cada uma tem uma
sintoma que vale reconhecer.

## O que sai

| Formato | Arquivo | Como roda |
|---|---|---|
| AppImage | `Amplia-<versão>-x86_64.AppImage` | `chmod +x` e executar; carrega Qt, FFmpeg, TagLib, SQLite, systemd e PipeWire de dentro |
| pacote Debian | `Amplia-<versão>-x86_64.deb` | `apt install ./Amplia-...deb`; instala em `/opt/amplia` + `/usr/bin/amplia` |
| pacote RPM | `Amplia-<versão>-x86_64.rpm` | `dnf install ./Amplia-...rpm`; mesmos caminhos do `.deb` |
| portátil | `Amplia-<versão>-x86_64.tar.gz` | extrair e rodar `AppRun` |

Nenhum dos quatro depende do Qt do sistema. A única dependência é a glibc do alvo
(2.36 ou mais nova, o que cobre Debian 12, Ubuntu 23.04+ e Fedora 37+).

## Como construir

No host: **podman** (ou docker) e rede na primeira execução.

```sh
scripts/build-packages.sh appimage   # um formato
scripts/build-packages.sh all        # os quatro, em sequência
```

A imagem `amplia-package:debian12-qt68` é construída uma vez a partir de
`packaging/docker/Dockerfile.package` (Debian 12 + Qt 6.8.3 do aqt + nfpm + linuxdeploy)
e reutilizada. O resultado vai para `dist/`.

Cada execução recompila o projeto dentro do contêiner: o binário precisa nascer contra
a glibc 2.36 e o Qt empacotado, não contra o host. Isso custa alguns minutos por formato;
para os quatro de uma vez, o mesmo AppDir é reaproveitado dentro da execução `all`.

## Sintomas e causas já conhecidas

- `qt.qpa.plugin: Could not find the Qt platform plugin "xcb"` — o plugin-qt do
  linuxdeploy não copiou `platforms/`. `copy_qt_plugins` em `scripts/package-linux.sh`
  copia xcb e wayland à mão.
- `From 6.5.0, xcb-cursor0 or libxcb-cursor0 is needed` — a família `libxcb-*` não entrou
  no pacote; o script copia `libxcb-cursor`, `-icccm`, `-keysyms`, `-render-util`,
  `-xinerama`, `-xkb` e `libxkbcommon-x11` do Debian.
- `version 'Qt_6.11' not found` ao abrir plataforma — `libQt6XcbQpa`/`libQt6WaylandClient`
  vieram do sistema em vez do Qt empacotado. O script copia **todo** `libQt6*.so.6` do
  `$QT_ROOT/lib`.
- `Could not find dependency: libwayland-cursor.so.0` no meio da build — a imagem de
  empacotamento não tem as bibliotecas de runtime do Wayland instaladas; elas estão no
  `Dockerfile.package`.
- O AppImage abre e sai na hora, com código 0, sem janela — **não é otimização**: há uma
  instância viva escutando o socket de instância única (`ss -xlp | grep Amplia.instance`).
  O processo pode aparecer com o nome `AppRun`, porque o AppRun do AppImage é um link
  para o binário. Encerre-a e repita.

## O que ainda falta nesta série

- **R2.1h**: a tag `vX.Y.Z` gera e publica os cinco pacotes Linux e os dois do Windows de
  uma vez, com o `SHA256SUMS`; hoje a publicação é manual (o `build.yml` só compila e
  testa, o `windows.yml` sobe o instalador como artefato).
- **R2.1g**: migração dos dados do Flatpak (importar biblioteca, medições e ajustes).
- **Teste do AppImage**: um teste automatizado que abra o AppImage num `Xvfb` e confirme a
  janela — hoje a conferência é manual e o falso positivo da instância única já custou tempo.

## Windows

O que sai do `scripts/build-windows.ps1` (a partir de 1.3.2, ver `docs/WINDOWS.md`):

| Formato | Arquivo | Como roda |
|---|---|---|
| instalador | `dist\Amplia-<versão>-x86_64-setup.exe` | instala por usuário (`%LOCALAPPDATA%\Programs\Amplia`), sem UAC |
| portátil | `dist\Amplia-<versão>-x86_64-portable.zip` | extrair e executar `amplia.exe`; dados em `data\` ao lado |
| hashes | `dist\SHA256SUMS` | `Get-FileHash` de cada artefato |

O instalador sai do Inno Setup (`packaging\windows\amplia.iss`) e o portátil é o
mesmo staging + `portable.txt`. Não há instalador para 32 bits: o app é x64 só.
