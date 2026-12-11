#!/bin/bash
# Downloads the release file that .github/build-inputs.json names under <name>, checks its SHA-256
# and unpacks it into <folder>.
#   fetch-input.sh <name> <folder>
set -euo pipefail

name="$1" dest="$2"
inputs="$(dirname "$0")/../build-inputs.json"
url="$(jq -r --arg name "$name" '.[$name].url // empty' "$inputs")"
sha="$(jq -r --arg name "$name" '.[$name].sha256 // empty' "$inputs")"
if [ -z "$url" ] || [ -z "$sha" ]; then
  echo "error: $inputs has no url and sha256 for $name" >&2
  exit 1
fi
file="$dest.download"
curl -fsSL --retry 3 -o "$file" "$url"
actual="$(shasum -a 256 "$file" | cut -d' ' -f1)"
if [ "$actual" != "$sha" ]; then
  echo "error: SHA-256 of $url is $actual, $inputs has $sha" >&2
  exit 1
fi
rm -rf "$dest"
mkdir -p "$dest"
tar -xJf "$file" -C "$dest"
rm "$file"
