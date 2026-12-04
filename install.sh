#!/usr/bin/env bash
# ---------------------------------------------------------------------------
# Veyra Studio installer for Linux.
#
# It installs the build/runtime dependencies with the distribution package
# manager, configures a release build, installs the binary and desktop
# integration, and refreshes the desktop/icon caches.
#
# Examples:
#   ./install.sh                 # system-wide install in /usr/local
#   ./install.sh --user          # install in ~/.local (no root for files)
#   ./install.sh --no-deps       # skip package installation
#   ./install.sh --test          # build and run the test suite first
#   ./install.sh --uninstall     # remove a system-wide install
#   ./install.sh --user --uninstall
# ---------------------------------------------------------------------------
set -euo pipefail

ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
APP_ID="com.veyra.Studio"
BIN_NAME="veyra-studio"
APP_NAME="Veyra Studio"
VERSION="$(sed -n 's/^project(VeyraStudio VERSION \([0-9][0-9.]*\).*/\1/p' \
    "$ROOT/CMakeLists.txt" | head -n1)"
VERSION="${VERSION:-0.1.0}"

PREFIX="/usr/local"
BUILD_DIR="$ROOT/build-install"
USER_INSTALL=0
INSTALL_DEPS=1
DO_UNINSTALL=0
RUN_TESTS=0
PURGE=0
JOBS="$(nproc 2>/dev/null || echo 2)"

say()  { printf '\033[1;35m==>\033[0m %s\n' "$*"; }
warn() { printf '\033[1;33mwarning:\033[0m %s\n' "$*" >&2; }
die()  { printf '\033[1;31merror:\033[0m %s\n' "$*" >&2; exit 1; }

usage() {
    cat <<EOF
$APP_NAME installer $VERSION

Usage: ./install.sh [options]

Options:
  --prefix DIR       Install prefix (default: /usr/local)
  --user             Install to ~/.local instead of /usr/local
  --no-deps          Do not install distribution packages
  --test             Run the test suite after building
  --uninstall        Remove the installed files
  --purge            With --uninstall, also remove user preferences
  --build-dir DIR    Build directory (default: ./build-install)
  -j, --jobs N       Parallel build jobs (default: $(nproc 2>/dev/null || echo 2))
  -h, --help         Show this help

The script detects Fedora/RHEL, Debian/Ubuntu, Arch and openSUSE package
managers. Installing packages and a system-wide prefix uses sudo when needed.
EOF
}

while [ $# -gt 0 ]; do
    case "$1" in
        --prefix)
            [ $# -ge 2 ] || die "--prefix needs a directory"
            PREFIX="$2"
            shift 2
            ;;
        --user)
            USER_INSTALL=1
            PREFIX="$HOME/.local"
            shift
            ;;
        --no-deps)
            INSTALL_DEPS=0
            shift
            ;;
        --test)
            RUN_TESTS=1
            shift
            ;;
        --uninstall)
            DO_UNINSTALL=1
            shift
            ;;
        --purge)
            PURGE=1
            shift
            ;;
        --build-dir)
            [ $# -ge 2 ] || die "--build-dir needs a directory"
            BUILD_DIR="$2"
            shift 2
            ;;
        -j|--jobs)
            [ $# -ge 2 ] || die "--jobs needs a number"
            JOBS="$2"
            shift 2
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        *)
            die "unknown option: $1 (use --help)"
            ;;
    esac
done

# Keep relative paths predictable regardless of where the script is invoked
# from. CMake also requires an absolute install prefix.
case "$PREFIX" in
    /*) ;;
    *) PREFIX="$(pwd)/$PREFIX" ;;
esac
case "$BUILD_DIR" in
    /*) ;;
    *) BUILD_DIR="$ROOT/$BUILD_DIR" ;;
esac

run_root() {
    if [ "$(id -u)" -eq 0 ]; then
        "$@"
    else
        sudo "$@"
    fi
}

run_install() {
    if [ "$USER_INSTALL" -eq 1 ]; then
        "$@"
    else
        run_root "$@"
    fi
}

detect_package_manager() {
    for manager in dnf apt-get pacman zypper; do
        if command -v "$manager" >/dev/null 2>&1; then
            echo "$manager"
            return 0
        fi
    done
    return 1
}

# Some distributions fold Qt Quick Controls 2 into the Qt Declarative
# development package; others ship a separate package. Install the optional
# package only when the repository actually provides it.
dnf_has_package() {
    dnf -q list --available "$1" >/dev/null 2>&1 || rpm -q "$1" >/dev/null 2>&1
}

apt_has_package() {
    apt-cache show "$1" >/dev/null 2>&1
}

pacman_has_package() {
    pacman -Si "$1" >/dev/null 2>&1
}

zypper_has_package() {
    zypper -q info "$1" >/dev/null 2>&1
}



install_dependencies() {
    if [ "$INSTALL_DEPS" -eq 0 ]; then
        say "Skipping dependency installation (--no-deps)"
        return 0
    fi

    local manager
    manager="$(detect_package_manager)" || die \
        "no supported package manager found; install CMake, Ninja, a C++20 compiler, Qt 6, FFmpeg and ALSA development packages manually"

    case "$manager" in
        dnf)
            local ffmpeg_dev=""
            if dnf_has_package ffmpeg-devel; then
                ffmpeg_dev="ffmpeg-devel"          # RPM Fusion
            elif dnf_has_package ffmpeg-free-devel; then
                ffmpeg_dev="ffmpeg-free-devel"     # Fedora repositories
            else
                die "no FFmpeg development package found (tried ffmpeg-devel and ffmpeg-free-devel)"
            fi
            local packages=(
                cmake ninja-build gcc-c++ pkgconf-pkg-config
                qt6-qtbase-devel qt6-qtdeclarative-devel qt6-qt5compat
                qt6-qtsvg-devel
                "$ffmpeg_dev" alsa-lib-devel desktop-file-utils
            )
            if dnf_has_package qt6-qtquickcontrols2-devel; then
                packages+=(qt6-qtquickcontrols2-devel)
            fi
            say "Installing dependencies with dnf"
            run_root dnf install -y "${packages[@]}"
            ;;
        apt-get)
            say "Installing dependencies with apt"
            run_root apt-get update
            local packages=(
                build-essential cmake ninja-build pkg-config
                qt6-base-dev qt6-declarative-dev
                libqt6svg6-dev
                qml6-module-qtqml qml6-module-qtqml-models
                qml6-module-qtqml-workerscript
                qml6-module-qtquick qml6-module-qtquick-controls
                qml6-module-qtquick-dialogs qml6-module-qtquick-layouts
                qml6-module-qtquick-shapes qml6-module-qtquick-templates
                qml6-module-qtquick-window
                qml6-module-qt5compat-graphicaleffects
                libavformat-dev libavcodec-dev libavutil-dev
                libswscale-dev libswresample-dev libasound2-dev
                desktop-file-utils
            )
            if apt_has_package qt6-quickcontrols2-dev; then
                packages+=(qt6-quickcontrols2-dev)
            fi
            run_root apt-get install -y "${packages[@]}"
            ;;
        pacman)
            say "Installing dependencies with pacman"
            run_root pacman -Sy --needed --noconfirm \
                base-devel cmake ninja pkgconf \
                qt6-base qt6-declarative qt6-5compat qt6-svg \
                ffmpeg alsa-lib desktop-file-utils
            if pacman_has_package qt6-quickcontrols2; then
                run_root pacman -S --needed --noconfirm qt6-quickcontrols2
            fi
            ;;
        zypper)
            say "Installing dependencies with zypper"
            local packages=(
                cmake ninja gcc-c++ pkg-config
                qt6-base-devel qt6-declarative-devel qt6-qt5compat
                qt6-svg-devel
                ffmpeg-devel alsa-devel desktop-file-utils
            )
            if zypper_has_package qt6-quickcontrols2-devel; then
                packages+=(qt6-quickcontrols2-devel)
            fi
            run_root zypper --non-interactive install "${packages[@]}"
            ;;
    esac
}

check_tools() {
    local missing=0
    for tool in cmake ninja pkg-config c++; do
        if ! command -v "$tool" >/dev/null 2>&1; then
            warn "missing build tool: $tool"
            missing=1
        fi
    done
    if [ "$missing" -ne 0 ]; then
        die "install the missing build tools and run the installer again"
    fi
}

refresh_desktop_caches() {
    local data_dir="$PREFIX/share"
    local applications="$data_dir/applications"
    local icons="$data_dir/icons/hicolor"

    if command -v update-desktop-database >/dev/null 2>&1 && [ -d "$applications" ]; then
        run_install update-desktop-database "$applications" >/dev/null 2>&1 || true
    fi
    if command -v gtk-update-icon-cache >/dev/null 2>&1 && [ -d "$icons" ]; then
        run_install gtk-update-icon-cache -f -t "$icons" >/dev/null 2>&1 || true
    fi
    if command -v xdg-desktop-menu >/dev/null 2>&1; then
        run_install xdg-desktop-menu forceupdate >/dev/null 2>&1 || true
    fi
}

uninstall_files() {
    say "Removing $APP_NAME from $PREFIX"

    local files=(
        "$PREFIX/bin/$BIN_NAME"
        "$PREFIX/share/applications/$APP_ID.desktop"
        "$PREFIX/share/metainfo/$APP_ID.metainfo.xml"
        "$PREFIX/share/icons/hicolor/scalable/apps/$APP_ID.svg"
    )
    for file in "${files[@]}"; do
        if [ -e "$file" ]; then
            run_install rm -f "$file"
        fi
    done

    if [ -d "$PREFIX/share/doc/veyra-studio" ]; then
        run_install rm -rf "$PREFIX/share/doc/veyra-studio"
    fi

    if [ "$PURGE" -eq 1 ]; then
        say "Removing user preferences"
        rm -rf "$HOME/.config/Veyra"
        rm -rf "$HOME/.cache/Veyra"
        rm -rf "$HOME/.local/share/Veyra"
    fi

    refresh_desktop_caches
    say "Removed. Project files and media were not touched."
}

build_and_install() {
    say "$APP_NAME $VERSION"
    install_dependencies
    check_tools

    say "Configuring a release build in $BUILD_DIR"
    cmake -S "$ROOT" -B "$BUILD_DIR" -G Ninja \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX="$PREFIX" \
        -DBUILD_TESTING="$([ "$RUN_TESTS" -eq 1 ] && echo ON || echo OFF)"

    say "Building with $JOBS jobs"
    cmake --build "$BUILD_DIR" --parallel "$JOBS"

    if [ "$RUN_TESTS" -eq 1 ]; then
        say "Running the test suite"
        ctest --test-dir "$BUILD_DIR" --output-on-failure
    fi

    say "Installing to $PREFIX"
    # Use the build tool's install target: it works with every generator and
    # keeps the configure-time prefix.
    run_install cmake --build "$BUILD_DIR" --target install
    refresh_desktop_caches

    say "Installed $APP_NAME $VERSION"
    echo "  binary: $PREFIX/bin/$BIN_NAME"
    echo "  desktop entry: $PREFIX/share/applications/$APP_ID.desktop"
    if [ "$USER_INSTALL" -eq 1 ] && [ "$PREFIX" = "$HOME/.local" ]; then
        echo "  If ~/.local/bin is not in PATH, add it to your shell profile."
    fi
}

if [ "$DO_UNINSTALL" -eq 1 ]; then
    uninstall_files
else
    build_and_install
fi
