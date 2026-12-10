#!/bin/bash
set -euo pipefail

mkdir -p wine
gh release download --repo phorus-group/tannin --pattern 'tannin-engine-x86_64-*.tar.xz' --output wine.tar.xz
tar -xJf wine.tar.xz -C wine
rm wine.tar.xz
