#!/bin/bash
set -euo pipefail

url="$(sed -n 's/^  WINE_URL: //p' .github/workflows/ci.yml)"
mkdir -p wine
curl -fsSL --retry 3 -o wine.tar.gz "$url"
tar -xzf wine.tar.gz -C wine
rm wine.tar.gz
