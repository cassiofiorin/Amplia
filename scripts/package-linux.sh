#!/usr/bin/env bash
# Empacotamento Linux — roda DENTRO do contêiner (packaging/docker/Dockerfile.package).
#
# Uso: package-linux.sh [appimage|deb|rpm|tarball]
# Saída: /out/Amplia-<versão>-x86_64.<ext>
#
# Quem chama é scripts/build-packages.sh, que monta o contêiner com /src (fonte, leitura)
# e /out (saída). Todos os formatos saem do mesmo AppDir já com Qt, FFmpeg, TagLib,
# SQLite, systemd e PipeWire empacotados — o que muda é só o envelope.
set -euo pipefail

MODE="${1:-appimage}"
SRC=/src
OUT=/out
BUILD=/tmp/build
APPDIR=/tmp/AppDir
WORK=/tmp/package-tools

fail() { echo "ERRO: $*" >&2; exit 1; }

version() {
  sed -n 's/^project(Amplia VERSION \([0-9.]*\).*/\1/p' "$SRC/CMakeLists.txt" | head -1
}

VERSION="$(version)"
[ -n "$VERSION" ] || fail "não achei a versão no CMakeLists.txt"
echo "== Amplia $VERSION — modo $MODE"

configure_and_build() {
  echo "== configure + build"
  cmake -S "$SRC" -B "$BUILD" -G Ninja \
    -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    -DAMPLIA_BUILD_TESTS=OFF
  cmake --build "$BUILD" -j"$(nproc)"
}

install_appdir() {
  echo "== instalação no AppDir"
  rm -rf "$APPDIR"
  DESTDIR="$APPDIR" cmake --install "$BUILD" --prefix /usr
  # O metainfo do AppStream não entra pelo CMake (ver comentário em src/ui/CMakeLists.txt);
  # no AppDir ele é copiado aqui, que é onde linuxdeploy/appimagetool o procuram.
  install -Dm644 "$SRC/packaging/io.github.cassiofiorin.Amplia.metainfo.xml" \
    "$APPDIR/usr/share/metainfo/io.github.cassiofiorin.Amplia.metainfo.xml"
}

tools() {
  mkdir -p "$WORK"
  cd "$WORK"
  if [ ! -x linuxdeploy ]; then
    echo "== baixando linuxdeploy e plugins"
    curl -fsSL -o linuxdeploy \
      https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-x86_64.AppImage
    curl -fsSL -o linuxdeploy-plugin-qt \
      https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/continuous/linuxdeploy-plugin-qt-x86_64.AppImage
    curl -fsSL -o appimagetool \
      https://github.com/AppImage/appimagetool/releases/download/continuous/appimagetool-x86_64.AppImage
    chmod +x linuxdeploy linuxdeploy-plugin-qt appimagetool
  fi
}

# Plugins do Qt que o plugin-qt do linuxdeploy não trouxe: plataformas (xcb/wayland),
# integrações GL, formatos de imagem que o app usa e o estilo Fusion.
copy_qt_plugins() {
  local src="$QT_ROOT/plugins" dst="$APPDIR/usr/plugins"
  mkdir -p "$dst/platforms"
  cp -f "$src"/platforms/libqxcb.so "$dst/platforms/" 2>/dev/null || true
  cp -f "$src"/platforms/libqwayland-*.so "$dst/platforms/" 2>/dev/null || true
  for dir in xcbglintegrations wayland-decoration-client wayland-graphics-integration-client \
             wayland-shell-integration imageformats styles iconengines; do
    [ -d "$src/$dir" ] && mkdir -p "$dst/$dir" && cp -f "$src/$dir"/*.so "$dst/$dir/" 2>/dev/null || true
  done
  # O linuxdeploy trata libxcb-* como biblioteca do sistema e não as leva; aí o
  # libxcb-cursor do sistema era carregada contra o libxcb.so.1 empacotado (versões
  # diferentes) e o plugin xcb não abria. Levando a família toda do Debian, tudo casa.
  local libdir="$APPDIR/usr/lib"
  for so in libxcb-cursor.so.0 libxcb-icccm.so.4 libxcb-keysyms.so.1 libxcb-render-util.so.0 \
            libxcb-xinerama.so.0 libxcb-xkb.so.1 libxkbcommon-x11.so.0; do
    for found in /usr/lib/x86_64-linux-gnu/$so /usr/lib/x86_64-linux-gnu/${so%.so.*}.so.*; do
      [ -e "$found" ] && cp -fL "$found" "$libdir/" 2>/dev/null || true
    done
  done
  # Os plugins copiados à mão não passaram pelo plugin-qt, e o linuxdeploy deixou
  # libQt6XcbQpa/libQt6WaylandClient virem do sistema (Qt 6.11 do host) contra o Qt 6.8
  # empacotado — versão de símbolo errada e nenhuma plataforma abria. Todo libQt6 do Qt
  # instalado entra, então o pacote é consistente.
  local qlib="$QT_ROOT/lib"
  for f in "$qlib"/libQt6*.so.6; do
    [ -e "$f" ] || continue
    [ -e "$APPDIR/usr/lib/$(basename "$f")" ] || cp -fL "$f" "$APPDIR/usr/lib/"
  done
  # RelWithDebInfo guarda símbolos de depuração; sem esta limpeza cada pacote fica com
  # ~150 MB de elficos gordos. `--strip-unneeded` preserva o que o carregador e o Qt
  # precisam (o Flatpak usa o mesmo recurso no fim da build).
  find "$APPDIR/usr" -type f \( -name "*.so*" -o -perm -u+x \) -print0 2>/dev/null |
    xargs -0 -r strip --strip-unneeded 2>/dev/null || true
  echo "== plugins do Qt no AppDir: $(ls "$dst"/platforms 2>/dev/null | wc -l) de plataforma"
}

qt_deploy() {
  tools
  echo "== linuxdeploy (Qt + bibliotecas)"
  cd "$WORK"
  export LD_LIBRARY_PATH="$QT_ROOT/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
  export EXTRA_QT_MODULES="svg"   # ícone .svg e o plugin de imagem do Qt
  export APPIMAGE_EXTRACT_AND_RUN=1
  export QMAKE="$QT_ROOT/bin/qmake6"
  export DEPLOY_PLATFORM_THEMES=1
  ./linuxdeploy-plugin-qt --appdir "$APPDIR"
  copy_qt_plugins
  ./linuxdeploy --appdir "$APPDIR" \
    --desktop-file "$APPDIR/usr/share/applications/io.github.cassiofiorin.Amplia.desktop" \
    --icon-file "$APPDIR/usr/share/icons/hicolor/scalable/apps/io.github.cassiofiorin.Amplia.svg"
}

prepare() {
  configure_and_build
  install_appdir
  qt_deploy
}

write_apprun() {
  # O linuxdeploy deixa AppRun como link para usr/bin/amplia; escrever por cima do link
  # sobrescreveria o próprio binário (aconteceu: o pacote saiu com um script no lugar do
  # executável). Remove o link antes de criar o arquivo.
  rm -f "$APPDIR/AppRun"
  cat > "$APPDIR/AppRun" <<'EOF'
#!/bin/sh
# AppRun do AppImage: o linuxdeploy deixa um link para o binário, e aí o WM_CLASS vira
# "AppRun" (a janela perde a associação com o ícone e o nome do app na barra de tarefas).
# Este wrapper faz o exec com o caminho certo e declara os plugins do Qt empacotado.
HERE="${APPDIR:-$(cd "$(dirname "$0")" && pwd)}"
export QT_PLUGIN_PATH="$HERE/usr/plugins"
export QT_QPA_PLATFORM_PLUGIN_PATH="$HERE/usr/plugins/platforms"
export LD_LIBRARY_PATH="$HERE/usr/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
exec "$HERE/usr/bin/amplia" "$@"
EOF
  chmod 0755 "$APPDIR/AppRun"
}

build_appimage() {
  prepare
  cd "$WORK"
  ./linuxdeploy --appdir "$APPDIR" \
    --desktop-file "$APPDIR/usr/share/applications/io.github.cassiofiorin.Amplia.desktop" \
    --icon-file "$APPDIR/usr/share/icons/hicolor/scalable/apps/io.github.cassiofiorin.Amplia.svg"
  write_apprun
  APPIMAGE_EXTRACT_AND_RUN=1 ARCH=x86_64 ./appimagetool "$APPDIR" \
    "$OUT/Amplia-${VERSION}-x86_64.AppImage"
  echo "== pronto: $OUT/Amplia-${VERSION}-x86_64.AppImage"
}

# O AppRun que o AppImage recebe é o binário: para o portátil e para os pacotes
# instalados, um wrapper com LD_LIBRARY_PATH apontando para as bibliotecas empacotadas.
write_wrapper() {
  local target="$1"
  cat > "$target" <<'EOF'
#!/bin/sh
# Wrapper do Amplia: as bibliotecas empacotadas vivem fora do ldconfig.
SELF=$(cd "$(dirname "$0")" && pwd)
case "$SELF" in
  /usr/bin) APPDIR=/opt/amplia ;;
  *)        APPDIR="$SELF" ;;
esac
export QT_PLUGIN_PATH="$APPDIR/usr/plugins"
export QT_QPA_PLATFORM_PLUGIN_PATH="$APPDIR/usr/plugins/platforms"
export LD_LIBRARY_PATH="$APPDIR/usr/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
exec "$APPDIR/usr/bin/amplia" "$@"
EOF
  chmod 0755 "$target"
}

build_tarball() {
  prepare
  rm -f "$APPDIR/AppRun"
  write_wrapper "$APPDIR/AppRun"
  local name="Amplia-${VERSION}-x86_64.tar.gz"
  tar -C "$APPDIR" -czf "$OUT/$name" .
  echo "== pronto: $OUT/$name"
}

build_package() {
  local packager="$1" arch="$2" ext="$3"
  prepare
  build_package_from_appdir "$packager" "$arch" "$ext"
}

build_package_from_appdir() {
  local packager="$1" arch="$2" ext="$3"
  echo "== empacotando .$ext com nfpm"
  local root=/tmp/pkgroot
  rm -rf "$root"
  mkdir -p "$root/opt" "$root/usr/bin" \
    "$root/usr/share/applications" \
    "$root/usr/share/icons/hicolor/scalable/apps" \
    "$root/usr/share/metainfo"
  cp -a "$APPDIR/usr" "$root/opt/amplia-usr"
  mkdir -p "$root/opt/amplia"
  mv "$root/opt/amplia-usr" "$root/opt/amplia/usr"
  write_wrapper "$root/usr/bin/amplia"
  install -m644 "$APPDIR/usr/share/applications/io.github.cassiofiorin.Amplia.desktop" \
    "$root/usr/share/applications/"
  install -m644 "$APPDIR/usr/share/icons/hicolor/scalable/apps/io.github.cassiofiorin.Amplia.svg" \
    "$root/usr/share/icons/hicolor/scalable/apps/"
  install -m644 "$APPDIR/usr/share/metainfo/io.github.cassiofiorin.Amplia.metainfo.xml" \
    "$root/usr/share/metainfo/"
  cat > /tmp/nfpm.yaml <<EOF
name: amplia
arch: ${arch}
platform: linux
version: "${VERSION}"
section: sound
priority: optional
maintainer: Cássio Fiorin <cassiofiorin@users.noreply.github.com>
description: |
  Player de música local com rádio local, listas por humor e biblioteca com BPM e tom.
  Inclui as bibliotecas que usa (Qt, FFmpeg, TagLib, SQLite, PipeWire): não depende de
  nada além da biblioteca C do sistema.
vendor: Cássio Fiorin
homepage: https://github.com/cassiofiorin/Amplia
license: GPL-3.0-or-later
deb:
  compression: xz
rpm:
  compression: zstd
contents:
  - src: ${root}/opt/amplia
    dst: /opt/amplia
  - src: ${root}/usr/bin/amplia
    dst: /usr/bin/amplia
    file_info:
      mode: 0755
  - src: ${root}/usr/share/applications/io.github.cassiofiorin.Amplia.desktop
    dst: /usr/share/applications/io.github.cassiofiorin.Amplia.desktop
  - src: ${root}/usr/share/icons/hicolor/scalable/apps/io.github.cassiofiorin.Amplia.svg
    dst: /usr/share/icons/hicolor/scalable/apps/io.github.cassiofiorin.Amplia.svg
  - src: ${root}/usr/share/metainfo/io.github.cassiofiorin.Amplia.metainfo.xml
    dst: /usr/share/metainfo/io.github.cassiofiorin.Amplia.metainfo.xml
EOF
  nfpm package --config /tmp/nfpm.yaml --packager "$packager" \
    --target "$OUT/Amplia-${VERSION}-x86_64.$ext"
  echo "== pronto: $OUT/Amplia-${VERSION}-x86_64.$ext"
}

# Uma passada só: o binário é compilado uma vez e o mesmo AppDir alimenta os quatro
# formatos. O AppImage fecha primeiro (ele cria o AppRun-lnk), depois o tarball troca o
# AppRun pelo wrapper, e .deb/.rpm copiam só o usr/.
build_all() {
  prepare
  cd "$WORK"
  ./linuxdeploy --appdir "$APPDIR" \
    --desktop-file "$APPDIR/usr/share/applications/io.github.cassiofiorin.Amplia.desktop" \
    --icon-file "$APPDIR/usr/share/icons/hicolor/scalable/apps/io.github.cassiofiorin.Amplia.svg"
  write_apprun
  APPIMAGE_EXTRACT_AND_RUN=1 ARCH=x86_64 ./appimagetool "$APPDIR" \
    "$OUT/Amplia-${VERSION}-x86_64.AppImage"
  rm -f "$APPDIR/AppRun"
  write_wrapper "$APPDIR/AppRun"
  tar -C "$APPDIR" -czf "$OUT/Amplia-${VERSION}-x86_64.tar.gz" .
  build_package_from_appdir deb amd64 deb
  build_package_from_appdir rpm x86_64 rpm
  echo "== pronto: AppImage, tar.gz, .deb e .rpm em $OUT"
}

case "$MODE" in
  appimage) build_appimage ;;
  all)      build_all ;;
  tarball)  build_tarball ;;
  deb)      build_package deb amd64 deb ;;
  rpm)      build_package rpm x86_64 rpm ;;
  *)        fail "modo desconhecido: $MODE" ;;
esac
