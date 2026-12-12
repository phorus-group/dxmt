#!/bin/bash
# Builds DXMT for macOS against a Wine install tree and installs it into $DESTDIR.
#   ARCH       x86_64 for the i386 and x86_64 DXMT, arm64 for the ARM64X one
#   TOOLCHAIN  the unpacked pieces of a phorus-group/wine-macos-toolchain release, whose install.sh ran
#   NATIVE_LLVM  LLVM 15 for the Mac side, by default the llvm folder of TOOLCHAIN
#   WINE       a Wine install tree, the stage/ folder of a phorus-group/wine release file
#   DXMT_SRC   the DXMT source with its submodules, by default the checkout this script is in
#   BUILD_DIR  the build tree, by default build/dxmt under the current folder
#   DESTDIR    the install tree
set -euo pipefail

ARCH="${ARCH:-x86_64}"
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
native="$BUILD_DIR/native-$ARCH.txt"
cat > "$native" <<NATIVE
[binaries]
c = ['/usr/bin/clang', '-arch', '$ARCH', '-ffile-prefix-map=$HOME=/home']
cpp = ['/usr/bin/clang++', '-arch', '$ARCH', '-ffile-prefix-map=$HOME=/home']
objc = ['/usr/bin/clang', '-arch', '$ARCH', '-ffile-prefix-map=$HOME=/home']
objcpp = ['/usr/bin/clang++', '-arch', '$ARCH', '-ffile-prefix-map=$HOME=/home']
NATIVE

crosses=(build-win64.txt build-win32.txt)
if [ "$ARCH" = arm64 ]; then
  crosses=(build-arm64ec.txt)
  export PATH="$TOOLCHAIN/llvm-mingw/bin:$PATH"
fi
for cross in "${crosses[@]}"; do
  meson setup "$BUILD_DIR/${cross%.txt}" "$DXMT_SRC" --cross-file "$DXMT_SRC/$cross" --native-file "$native" \
    -Dnative_llvm_path="${NATIVE_LLVM:-$TOOLCHAIN/llvm}" -Dwine_install_path="$WINE" \
    --buildtype release --strip --prefix "$prefix"
  meson compile -C "$BUILD_DIR/${cross%.txt}"
  meson install -C "$BUILD_DIR/${cross%.txt}"
done
