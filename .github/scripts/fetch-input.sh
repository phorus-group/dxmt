#!/bin/bash
# Downloads the file that .github/build-inputs.json names under <name> of $ARCH, x86_64 by default,
# checks its SHA-256 and unpacks it into <folder>. For toolchain it is a toolchain release manifest:
# each piece it lists is downloaded from the folder of the manifest, checked against the SHA-256 of
# the manifest and unpacked into <folder>, and the manifest is copied to <folder>/toolchain.json.
#   fetch-input.sh <name> <folder>
set -euo pipefail

name="$1" dest="$2"
ARCH="${ARCH:-x86_64}"
inputs="$(dirname "$0")/../build-inputs.json"
url="$(jq -r --arg arch "$ARCH" --arg name "$name" '.[$arch][$name].url // empty' "$inputs")"
sha="$(jq -r --arg arch "$ARCH" --arg name "$name" '.[$arch][$name].sha256 // empty' "$inputs")"
if [ -z "$url" ] || [ -z "$sha" ]; then
  echo "error: $inputs has no url and sha256 for $name of $ARCH" >&2
  exit 1
fi

download() {
  local url="$1" sha="$2" file="$3" actual
  curl -fsSL --retry 3 -o "$file" "$url"
  actual="$(shasum -a 256 "$file" | cut -d' ' -f1)"
  if [ "$actual" != "$sha" ]; then
    echo "error: SHA-256 of $url is $actual, expected $sha" >&2
    exit 1
  fi
}

file="$dest.download"
download "$url" "$sha" "$file"
rm -rf "$dest"
mkdir -p "$dest"
if [ "$name" = toolchain ]; then
  while read -r piece piece_sha; do
    download "${url%/*}/$piece" "$piece_sha" "$dest.piece"
    tar -xJf "$dest.piece" -C "$dest"
    rm "$dest.piece"
  done < <(jq -r '.pieces[] | "\(.file) \(.sha256)"' "$file")
  mv "$file" "$dest/toolchain.json"
else
  tar -xJf "$file" -C "$dest"
  rm "$file"
fi
