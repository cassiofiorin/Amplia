#!/usr/bin/env bash
# Constrói os pacotes Linux do Amplia dentro do contêiner de empacotamento (R2.1).
#
# Uso:  scripts/build-packages.sh [appimage|tarball|deb|rpm|all]
#
# Por que contêiner: o binário precisa nascer contra a glibc 2.36 do Debian 12 e contra
# o Qt 6.8.3 empacotado, não contra o SDK do Flatpak (que é mais novo e não roda fora
# dele). O Dockerfile fica em packaging/docker/Dockerfile.package.
#
# Requisitos no host: podman (ou docker), e acesso à rede na primeira execução (apt,
# download.qt.io, GitHub para o linuxdeploy).
set -euo pipefail

MODE="${1:-appimage}"
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
IMAGE="amplia-package:debian12-qt68"
DIST="$ROOT/dist"

command -v podman >/dev/null || { echo "ERRO: podman não encontrado" >&2; exit 1; }

if ! podman image exists "$IMAGE"; then
  echo "== construindo a imagem de empacotamento ($IMAGE)"
  podman build -t "$IMAGE" -f "$ROOT/packaging/docker/Dockerfile.package" "$ROOT/packaging/docker"
fi

mkdir -p "$DIST"

run() {
  podman run --rm \
    -v "$ROOT":/src:ro,Z \
    -v "$DIST":/out:Z \
    -e HOME=/tmp \
    "$IMAGE" \
    bash /src/scripts/package-linux.sh "$1"
}

case "$MODE" in
  appimage) run appimage ;;
  tarball)  run tarball ;;
  deb)      run deb ;;
  rpm)      run rpm ;;
  all)      run all ;;
  *)        echo "ERRO: modo desconhecido: $MODE (use appimage|tarball|deb|rpm|all)" >&2; exit 1 ;;
esac

# Checksums dos pacotes Linux: o auto-update confere tamanho + SHA-256 contra
# o SHA256SUMS publicado no release (D-170).
(
  cd "$DIST"
  shopt -s nullglob
  packages=(Amplia-*.AppImage Amplia-*.deb Amplia-*.rpm Amplia-*.tar.gz Amplia-*.zip Amplia-*setup.exe)
  if [ "${#packages[@]}" -gt 0 ]; then
    sha256sum "${packages[@]}" > SHA256SUMS
    echo "== checksums: $DIST/SHA256SUMS (${#packages[@]} arquivo(s))"
  fi
)

echo "== pacotes em $DIST"
ls -la "$DIST"
