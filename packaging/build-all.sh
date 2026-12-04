#!/usr/bin/env bash
# ---------------------------------------------------------------------------
# Build every release artifact locally:
#   - Fedora/RHEL RPM
#   - single-file AppImage
#   - portable tar.gz
# and copy the installers to dist/ with a SHA256SUMS file.
#
#   ./packaging/build-all.sh
#
# Requirements: Fedora/RHEL build host with rpm-build, cmake, ninja, Qt 6,
# FFmpeg and ALSA development packages. The GitHub Actions release workflow
# runs the same steps in clean containers.
# ---------------------------------------------------------------------------
set -euo pipefail

ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
DIST="$ROOT/dist"
VERSION="$(sed -n 's/^project(VeyraStudio VERSION \([0-9][0-9.]*\).*/\1/p' \
    "$ROOT/CMakeLists.txt" | head -n1)"
VERSION="${VERSION:-0.1.0}"

say() { printf '\033[1;35m==>\033[0m %s\n' "$*"; }

mkdir -p "$DIST"

say "Building RPM"
"$ROOT/packaging/build-rpm.sh"
cp "$ROOT"/build-rpm/RPMS/x86_64/veyra-studio-[0-9]*.rpm "$DIST/"

say "Building AppImage"
"$ROOT/packaging/build-appimage.sh"

say "Building portable bundle"
"$ROOT/packaging/build-portable.sh"

say "Writing checksums"
(
    cd "$DIST"
    sha256sum ./*.rpm ./*.AppImage ./*.tar.gz > SHA256SUMS
    cat SHA256SUMS
)

say "Release artifacts are in $DIST"
