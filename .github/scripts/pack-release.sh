#!/bin/bash
# Packs an install tree of build-macos.sh into dxmt-<version>-x86_64.tar.xz: the tree in dxmt/, the
# licence files of the source in src/, and in release.json the version, the commit, and the Wine
# release the build used.
#   pack-release.sh <version> <install tree> <wine release.json> <output folder>
set -euo pipefail

version="$1" tree="$2" wine_release="$3" dist="$4"
DXMT_SRC="${DXMT_SRC:-$(cd "$(dirname "$0")/../.." && pwd)}"
out="$(mktemp -d "$dist/.pack.XXXXXX")"
mkdir -p "$out/src"
cp -R "$tree" "$out/dxmt"
cp "$DXMT_SRC/LICENSE" "$DXMT_SRC/LICENSE.OLD" "$DXMT_SRC/COPYING.LIB" "$out/src/"
jq -n --arg version "$version" --arg commit "$(git -C "$DXMT_SRC" rev-parse HEAD)" --slurpfile wine "$wine_release" \
  '{version: $version, arch: "x86_64", commit: $commit, wine_version: $wine[0].version, wine_commit: $wine[0].commit}' \
  > "$out/release.json"
file="$dist/dxmt-$version-x86_64.tar.xz"
rm -f "$file"
tar -cf - -C "$out" . | xz -T0 > "$file"
rm -rf "$out"
echo "$file"
