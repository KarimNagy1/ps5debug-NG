#!/usr/bin/env sh
# SPDX-License-Identifier: GPL-3.0-only
set -eu

ROOT="$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)"
BIN="$(mktemp "${TMPDIR:-/tmp}/ps5debug-verified-detach.XXXXXX")"
trap 'rm -f "$BIN"' EXIT HUP INT TERM

"${CC:-cc}" -std=c11 -Wall -Wextra -Werror \
    -fsanitize=address,undefined -fno-omit-frame-pointer \
    -I"$ROOT/common/include" \
    "$ROOT/tests/verified_detach_contract_test.c" \
    -o "$BIN"
"$BIN"
