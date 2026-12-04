#!/usr/bin/env bash
# ---------------------------------------------------------------------------
# Build the portable Veyra Studio bundle from an AppDir.
#
# The bundle is a normal directory with the binary, bundled Qt/FFmpeg
# libraries, QML modules, plugins and a launcher. It does not need installation
# and works from a USB stick or an extracted tarball.
#
#   ./packaging/build-portable.sh
#   VEYRA_APPDIR=/path/to/AppDir ./packaging/build-portable.sh
#
# Output: dist/VeyraStudio-<version>-linux-<arch>.tar.gz
# ---------------------------------------------------------------------------
set -euo pipefail

ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
VERSION="$(sed -n 's/^project(VeyraStudio VERSION \([0-9][0-9.]*\).*/\1/p' \
    "$ROOT/CMakeLists.txt" | head -n1)"
VERSION="${VERSION:-0.1.0}"
ARCH="$(uname -m)"
# Do not read $APPDIR: AppImage runtimes export it, so a build started from
# inside an AppImage would point at the mount point instead of the project.
APPDIR="${VEYRA_APPDIR:-$ROOT/AppDir}"
DIST="$ROOT/dist"
NAME="VeyraStudio-$VERSION-linux-$ARCH"

say() { printf '\033[1;35m==>\033[0m %s\n' "$*"; }
die() { printf '\033[1;31merror:\033[0m %s\n' "$*" >&2; exit 1; }

[ -d "$APPDIR" ] || die "AppDir not found: $APPDIR (run packaging/build-appimage.sh first)"
[ -x "$APPDIR/usr/bin/veyra-studio" ] || die "binary not found in $APPDIR/usr/bin"

say "Creating $NAME"
rm -rf "$DIST/$NAME"
mkdir -p "$DIST/$NAME"
cp -a "$APPDIR/." "$DIST/$NAME/"

cat > "$DIST/$NAME/veyra-studio" <<'EOF'
#!/bin/sh
# Portable Veyra Studio launcher. It keeps every bundled library and QML module
# local to this directory so the editor can run from anywhere.
HERE="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
export LD_LIBRARY_PATH="$HERE/usr/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export QT_PLUGIN_PATH="$HERE/usr/plugins${QT_PLUGIN_PATH:+:$QT_PLUGIN_PATH}"
export QT_QPA_PLATFORM_PLUGIN_PATH="$HERE/usr/plugins/platforms"
export QML2_IMPORT_PATH="$HERE/usr/qml${QML2_IMPORT_PATH:+:$QML2_IMPORT_PATH}"
exec "$HERE/usr/bin/veyra-studio" "$@"
EOF
chmod +x "$DIST/$NAME/veyra-studio"

cp "$ROOT/README.md" "$ROOT/LICENSE" "$ROOT/LICENSE-COMMERCIAL.md" "$ROOT/TRADEMARK.md" \
    "$DIST/$NAME/"
mkdir -p "$DIST/$NAME/docs"
cp "$ROOT/docs/architecture.md" "$ROOT/docs/implementation-report.md" "$DIST/$NAME/docs/" 2>/dev/null || true

say "Packing the tarball"
tar -C "$DIST" -czf "$DIST/$NAME.tar.gz" "$NAME"

say "Done"
echo "  $DIST/$NAME.tar.gz"
