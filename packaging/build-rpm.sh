#!/usr/bin/env bash
# ---------------------------------------------------------------------------
# Build a Fedora/RHEL RPM for Veyra Studio.
#
# The script creates a clean source tarball, copies the spec into a local
# rpmbuild tree and runs rpmbuild. It does not modify the repository.
#
#   ./packaging/build-rpm.sh
#   ./packaging/build-rpm.sh --define "_smp_build_nthreads 2"
#
# Extra arguments are passed to rpmbuild, which is handy on machines with
# little memory: the default %_smp_build_nthreads builds one file per CPU.
#
# Requirements:
#   sudo dnf install rpm-build dnf-plugins-core
#   sudo dnf builddep packaging/veyra-studio.spec
# ---------------------------------------------------------------------------
set -euo pipefail

ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
SPEC="$ROOT/packaging/veyra-studio.spec"
VERSION="$(sed -n 's/^project(VeyraStudio VERSION \([0-9][0-9.]*\).*/\1/p' \
    "$ROOT/CMakeLists.txt" | head -n1)"
VERSION="${VERSION:-0.1.0}"
TOPDIR="${RPM_TOPDIR:-$ROOT/build-rpm}"
STAGE="$TOPDIR/stage/veyra-studio-$VERSION"

say() { printf '\033[1;35m==>\033[0m %s\n' "$*"; }
die() { printf '\033[1;31merror:\033[0m %s\n' "$*" >&2; exit 1; }

command -v rpmbuild >/dev/null 2>&1 || die \
    "rpmbuild not found. Install it with: sudo dnf install rpm-build dnf-plugins-core"

spec_version="$(sed -n 's/^Version:[[:space:]]*//p' "$SPEC" | head -n1)"
if [ "$spec_version" != "$VERSION" ]; then
    die "spec Version ($spec_version) does not match CMake project version ($VERSION)"
fi

say "Preparing Veyra Studio $VERSION source tree"
rm -rf "$TOPDIR/stage" "$TOPDIR/SOURCES/veyra-studio-$VERSION.tar.gz"
mkdir -p "$STAGE" "$TOPDIR/SOURCES" "$TOPDIR/SPECS" "$TOPDIR/BUILD" \
    "$TOPDIR/BUILDROOT" "$TOPDIR/RPMS" "$TOPDIR/SRPMS"

tar -C "$ROOT" \
    --exclude=./.git \
    --exclude=./build \
    --exclude=./build-* \
    --exclude=./build-rpm \
    --exclude=./AppDir \
    --exclude=./dist \
    --exclude=./.tools \
    --exclude=./*.log \
    --exclude=./.cache \
    -cf - . | tar -C "$STAGE" -xf -

tar -C "$TOPDIR/stage" -czf "$TOPDIR/SOURCES/veyra-studio-$VERSION.tar.gz" \
    "veyra-studio-$VERSION"
cp "$SPEC" "$TOPDIR/SPECS/veyra-studio.spec"

say "Running rpmbuild"
rpmbuild --define "_topdir $TOPDIR" "$@" -ba "$TOPDIR/SPECS/veyra-studio.spec"

say "RPMs written under $TOPDIR/RPMS"
find "$TOPDIR/RPMS" -type f -name '*.rpm' -print
