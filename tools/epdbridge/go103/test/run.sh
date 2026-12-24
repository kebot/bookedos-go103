#!/bin/bash
# Host tests of panel.h; then, with NDK set, the device build.
set -eu; cd "$(dirname "$0")"; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
cc -std=gnu11 -g -O1 -fsanitize=address,undefined -Wall -Wextra -Wno-unused-function panel_test.c -o "$T/t"; "$T/t"
[ -z "${NDK:-}" ] || "$NDK"/toolchains/llvm/prebuilt/*/bin/aarch64-linux-android30-clang -static -O2 -Wall -Wextra -march=armv8-a -mno-outline-atomics -s ../panel.c -o "${OUT:?}/go103-panel"
