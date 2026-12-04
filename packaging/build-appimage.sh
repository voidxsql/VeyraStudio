#!/usr/bin/env bash
# ---------------------------------------------------------------------------
# Build a self-contained Linux AppImage for Veyra Studio.
#
# It builds a Release binary, deploys Qt, QML modules and FFmpeg with
# linuxdeploy, then packs the AppDir with appimagetool.
#
#   ./packaging/build-appimage.sh
#   ./packaging/build-appimage.sh --no-build
#
# The resulting file is written to dist/VeyraStudio-<version>-<arch>.AppImage.
# ---------------------------------------------------------------------------
set -euo pipefail

ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
VERSION="$(sed -n 's/^project(VeyraStudio VERSION \([0-9][0-9.]*\).*/\1/p' \
    "$ROOT/CMakeLists.txt" | head -n1)"
VERSION="${VERSION:-0.1.0}"
ARCH="$(uname -m)"
BUILD_DIR="${BUILD_DIR:-$ROOT/build-release}"
# Do not read $APPDIR: AppImage runtimes export it, so a build started from
# inside an AppImage (for example the editor's own terminal) would use the
# mount point instead of the project directory.
APPDIR="${VEYRA_APPDIR:-$ROOT/AppDir}"
DIST="$ROOT/dist"
TOOLS="${VEYRA_TOOLS_DIR:-$ROOT/.tools}"
DO_BUILD=1

for arg in "$@"; do
    case "$arg" in
        --no-build) DO_BUILD=0 ;;
        -h|--help)
            sed -n '2,15p' "$0"
            exit 0
            ;;
        *)
            echo "unknown option: $arg" >&2
            exit 1
            ;;
    esac
done

say() { printf '\033[1;35m==>\033[0m %s\n' "$*"; }
die() { printf '\033[1;31merror:\033[0m %s\n' "$*" >&2; exit 1; }

download() {
    local url="$1" output="$2"
    if [ -x "$output" ]; then
        return
    fi
    mkdir -p "$(dirname "$output")"
    say "Downloading $(basename "$output")"
    if command -v curl >/dev/null 2>&1; then
        curl -fL --retry 3 -o "$output" "$url"
    elif command -v wget >/dev/null 2>&1; then
        wget -q -O "$output" "$url"
    else
        die "curl or wget is required to download AppImage tooling"
    fi
    chmod +x "$output"
}

if [ "$DO_BUILD" -eq 1 ]; then
    say "Configuring a Release build"
    CMAKE_ARGS=()
    # install-qt-action and similar setups expose a standalone Qt tree here.
    if [ -n "${QT_ROOT_DIR:-}" ]; then
        CMAKE_ARGS+=("-DCMAKE_PREFIX_PATH=$QT_ROOT_DIR")
    fi
    cmake -S "$ROOT" -B "$BUILD_DIR" -G Ninja \
        -DCMAKE_BUILD_TYPE=Release \
        -DBUILD_TESTING=OFF \
        "${CMAKE_ARGS[@]}"
    say "Building"
    # C++ template compilation is memory hungry. Cap the job count so a small
    # machine does not swap itself to a halt; VEYRA_JOBS overrides the cap.
    JOBS="${VEYRA_JOBS:-$(nproc 2>/dev/null || echo 2)}"
    if [ -r /proc/meminfo ]; then
        mem_kb="$(awk '/^MemTotal:/ {print $2}' /proc/meminfo)"
        if [ -n "$mem_kb" ] && [ "$mem_kb" -gt 0 ]; then
            max_jobs=$((mem_kb / 1500000))
            [ "$max_jobs" -lt 1 ] && max_jobs=1
            [ "$max_jobs" -gt 8 ] && max_jobs=8
            [ "$JOBS" -gt "$max_jobs" ] && JOBS="$max_jobs"
        fi
    fi
    cmake --build "$BUILD_DIR" --parallel "$JOBS"
fi

[ -x "$BUILD_DIR/veyra-studio" ] || die "binary not found: $BUILD_DIR/veyra-studio"

download "https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-x86_64.AppImage" \
    "$TOOLS/linuxdeploy-x86_64.AppImage"
download "https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/continuous/linuxdeploy-plugin-qt-x86_64.AppImage" \
    "$TOOLS/linuxdeploy-plugin-qt-x86_64.AppImage"
download "https://github.com/AppImage/appimagetool/releases/download/continuous/appimagetool-x86_64.AppImage" \
    "$TOOLS/appimagetool-x86_64.AppImage"
download "https://github.com/AppImage/type2-runtime/releases/download/continuous/runtime-x86_64" \
    "$TOOLS/runtime-x86_64"

# linuxdeploy looks up the Qt plugin by its short name.
ln -sf "linuxdeploy-plugin-qt-x86_64.AppImage" "$TOOLS/linuxdeploy-plugin-qt"

export APPIMAGE_EXTRACT_AND_RUN=1
export PATH="$TOOLS:$PATH"
export QML_SOURCES_PATHS="$ROOT/src/ui"

# linuxdeploy ships an old binutils whose strip cannot read the SHT_RELR
# (.relr.dyn) sections emitted by current toolchains. Skip stripping; the
# AppImage is slightly larger but stays valid on every distribution.
export NO_STRIP="${NO_STRIP:-1}"
if [ -z "${QMAKE:-}" ]; then
    candidates=(qmake6 qmake-qt6 /usr/lib64/qt6/bin/qmake6 /usr/lib/qt6/bin/qmake6 qmake)
    if [ -n "${QT_ROOT_DIR:-}" ]; then
        candidates=("$QT_ROOT_DIR/bin/qmake6" "$QT_ROOT_DIR/bin/qmake" "${candidates[@]}")
    fi
    for candidate in "${candidates[@]}"; do
        if command -v "$candidate" >/dev/null 2>&1 || [ -x "$candidate" ]; then
            QMAKE="$candidate"
            break
        fi
    done
fi
[ -n "${QMAKE:-}" ] || die "qmake6 was not found; install the Qt 6 development package"
export QMAKE

say "Deploying the AppDir"
rm -rf "$APPDIR"

# The desktop entry declares Icon=com.veyra.Studio, so linuxdeploy must receive
# an icon with that exact base name; otherwise it cannot create the root icon
# symlink and aborts after deploying the libraries.
ICON_STAGE="$(mktemp -d)"
trap 'rm -rf "$ICON_STAGE"' EXIT
cp "$ROOT/resources/icons/veyra-studio.svg" "$ICON_STAGE/com.veyra.Studio.svg"

"$TOOLS/linuxdeploy-x86_64.AppImage" \
    --appdir "$APPDIR" \
    --plugin qt \
    --executable "$BUILD_DIR/veyra-studio" \
    --desktop-file "$ROOT/packaging/com.veyra.Studio.desktop" \
    --icon-file "$ICON_STAGE/com.veyra.Studio.svg"

# linuxdeploy normally makes AppRun a symlink to the binary. The dynamic
# loader then resolves $ORIGIN against the symlink in the AppDir root, so the
# binary's "$ORIGIN/../lib" runpath misses usr/lib and dependencies such as
# libbz2 fail on distributions with a different system SONAME. Use a launcher
# that sets the bundled paths explicitly instead.
rm -f "$APPDIR/AppRun"
cat > "$APPDIR/AppRun" <<'EOF'
#!/bin/sh
HERE="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
export LD_LIBRARY_PATH="$HERE/usr/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export QT_PLUGIN_PATH="$HERE/usr/plugins${QT_PLUGIN_PATH:+:$QT_PLUGIN_PATH}"
export QT_QPA_PLATFORM_PLUGIN_PATH="$HERE/usr/plugins/platforms"
export QML2_IMPORT_PATH="$HERE/usr/qml${QML2_IMPORT_PATH:+:$QML2_IMPORT_PATH}"
exec "$HERE/usr/bin/veyra-studio" "$@"
EOF
chmod +x "$APPDIR/AppRun"

# Qt's SVG image plugin is only loaded at runtime through the image format
# factory, so deployment tools regularly skip it. Copy it explicitly when the
# build host provides it; otherwise every bundled icon renders as nothing.
QT_PLUGINS_DIR="$("$QMAKE" -query QT_INSTALL_PLUGINS 2>/dev/null || true)"
if [ -n "$QT_PLUGINS_DIR" ] && [ -f "$QT_PLUGINS_DIR/imageformats/libqsvg.so" ]; then
    mkdir -p "$APPDIR/usr/plugins/imageformats"
    cp -L "$QT_PLUGINS_DIR/imageformats/libqsvg.so" \
        "$APPDIR/usr/plugins/imageformats/"
fi

# linuxdeploy may treat distribution FFmpeg libraries as system libraries.
# Copy any libav/libsw library the binary still resolves dynamically so the
# AppImage does not depend on the host's FFmpeg ABI.
mkdir -p "$APPDIR/usr/lib"
while read -r library; do
    [ -n "$library" ] && [ -f "$library" ] || continue
    cp -L "$library" "$APPDIR/usr/lib/"
done < <(ldd "$BUILD_DIR/veyra-studio" | awk '/=>/ && $3 ~ /lib(av|sw)/ {print $3}')

mkdir -p "$APPDIR/usr/share/doc/veyra-studio"
cp "$ROOT/LICENSE" "$ROOT/LICENSE-COMMERCIAL.md" "$ROOT/TRADEMARK.md" \
    "$ROOT/resources/fonts/OFL-Inter.txt" "$ROOT/resources/fonts/OFL-JetBrainsMono.txt" \
    "$APPDIR/usr/share/doc/veyra-studio/"

mkdir -p "$APPDIR/usr/share/metainfo"
cp "$ROOT/packaging/com.veyra.Studio.metainfo.xml" \
    "$APPDIR/usr/share/metainfo/com.veyra.Studio.metainfo.xml"

mkdir -p "$DIST"
OUTPUT="$DIST/VeyraStudio-$VERSION-$ARCH.AppImage"
say "Packing $OUTPUT"
rm -f "$OUTPUT"
# --runtime-file must be absolute: appimagetool resolves it after changing
# directories. Passing the runtime explicitly also avoids a network fetch.
ARCH="$ARCH" "$TOOLS/appimagetool-x86_64.AppImage" \
    --runtime-file "$TOOLS/runtime-x86_64" \
    "$APPDIR" "$OUTPUT"

say "Done"
echo "  $OUTPUT"
