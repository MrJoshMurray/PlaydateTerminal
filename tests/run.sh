#!/bin/sh
# Builds and runs the emulator tests on the Mac, with memory checks on.
set -e
cd "$(dirname "$0")/.."
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
cc -std=c11 -Wall -Wextra -g -O1 -fsanitize=address,undefined -Isrc \
    tests/test_emulators.c src/vt100.c src/teletext.c -o "$out/test"
"$out/test"
