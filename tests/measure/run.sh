#!/bin/sh
# Builds and runs the host tests of the frame rate comparison's rules.
set -e
cd "$(dirname "$0")"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT
for test in play_load_test measure_test; do
  c++ -std=c++20 -Wall -Werror "$test.cpp" -o "$out/$test"
  "$out/$test"
done
