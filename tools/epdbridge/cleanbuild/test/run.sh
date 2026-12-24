#!/bin/sh
# SPDX-License-Identifier: AGPL-3.0-only
# Host tests for the plain decisions of the daemon rules of 2026-10-02 (tools/epdbridge/cleanbuild/epdbridge.c). Lifts
# the HOSTTEST blocks out of the daemon's own text into extracted.h, compiles rules_host_test.c with the Mac's cc and
# runs it. No device, no Docker.
#   sh tools/epdbridge/cleanbuild/test/run.sh     exit 0 only when every case passes
set -eu
here=$(cd "$(dirname "$0")" && pwd)
src="$here/../epdbridge.c"
BLOCKS="rules_pure logo_pure type_secure_pure charge_pure stock_pure"
work=$(mktemp -d "${TMPDIR:-/tmp}/epd-rules-test.XXXXXX")
trap 'rm -rf "$work"' EXIT
: > "$work/extracted.h"
for b in $BLOCKS; do
  n=$(sed -n "/HOSTTEST BEGIN $b \*\//,/HOSTTEST END $b \*\//p" "$src" | wc -l)
  if [ "$n" -lt 3 ]; then echo "run.sh: HOSTTEST block $b not found in $src" >&2; exit 2; fi
  sed -n "/HOSTTEST BEGIN $b \*\//,/HOSTTEST END $b \*\//p" "$src" >> "$work/extracted.h"
done
# the words E-Ink Settings sends, from its own sources: each needs a place in go103_event_kind's test
words=$(grep -rhoE 'emit\([^"]*"[A-Z_]+|else "OPEN_[A-Z]+' "$here/../../../../apps/epdsettings/app/src/main/java" | sed 's/.*"//' | sort -u | sed 's/.*/"&",/' | tr -d '\n')
[ -n "$words" ] || { echo "run.sh: no event words found" >&2; exit 2; }
cc -std=c11 -g -O1 -fsanitize=address,undefined -Wall -Wextra -DEVENT_WORDS="$words" -I"$here/.." -o "$work/panel_geom_test" "$here/panel_geom_test.c"
"$work/panel_geom_test"
cc -std=c11 -O2 -Wall -Wextra -I"$work" -I"$here/.." -o "$work/rules_host_test" "$here/rules_host_test.c"
"$work/rules_host_test"
