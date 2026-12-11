#!/bin/bash
# Builds DXMT for x86_64 macOS against a Wine install tree and installs it into $DESTDIR.
#   TOOLCHAIN  the unpacked pieces of a phorus-group/wine-macos-toolchain release, whose install.sh ran
#   WINE       a Wine install tree, the stage/ folder of a phorus-group/wine release file
#   DXMT_SRC   the DXMT source with its submodules, by default the checkout this script is in
#   BUILD_DIR  the build tree, by default build/dxmt under the current folder
#   DESTDIR    the install tree
set -euo pipefail

TOOLCHAIN="${TOOLCHAIN:?TOOLCHAIN is the unpacked toolchain release}"
WINE="${WINE:?WINE is the Wine install tree}"
DXMT_SRC="${DXMT_SRC:-$(cd "$(dirname "$0")/../.." && pwd)}"
BUILD_DIR="${BUILD_DIR:-$PWD/build/dxmt}"
DESTDIR="${DESTDIR:?DESTDIR is the install tree}"
prefix="$DESTDIR"
# meson install puts an exported DESTDIR in front of the prefix.
unset DESTDIR

rm -rf "$BUILD_DIR" "$prefix"
mkdir -p "$BUILD_DIR"
native="$BUILD_DIR/native-x86_64.txt"
cat > "$native" <<NATIVE
[binaries]
c = ['clang', '-arch', 'x86_64', '-ffile-prefix-map=$HOME=/home']
cpp = ['clang++', '-arch', 'x86_64', '-ffile-prefix-map=$HOME=/home']
objc = ['clang', '-arch', 'x86_64', '-ffile-prefix-map=$HOME=/home']
objcpp = ['clang++', '-arch', 'x86_64', '-ffile-prefix-map=$HOME=/home']
NATIVE

for cross in build-win64.txt build-win32.txt; do
  meson setup "$BUILD_DIR/${cross%.txt}" "$DXMT_SRC" --cross-file "$DXMT_SRC/$cross" --native-file "$native" \
    -Dnative_llvm_path="$TOOLCHAIN/llvm" -Dwine_install_path="$WINE" \
    --buildtype release --strip --prefix "$prefix"
  meson compile -C "$BUILD_DIR/${cross%.txt}"
  meson install -C "$BUILD_DIR/${cross%.txt}"
done
