#!/bin/sh
# Builds and runs the host tests of the frame rate comparison's rules.
set -e
cd "$(dirname "$0")"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT
c++ -std=c++20 -Wall -Werror play_load_test.cpp -o "$out/play_load_test"
"$out/play_load_test"
