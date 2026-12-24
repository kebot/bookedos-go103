#!/bin/bash
# Host test of trialguard.c: counting, build change, confirm, time limit, damaged state, log cap.
set -u; cd "$(dirname "$0")/.."; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; f=0
cc -std=gnu11 -O1 -g -fsanitize=address,undefined -Wall -Wextra -DHOSTTEST trialguard.c -o "$T/g" || exit 1
fresh() { export TG_ROOT="$T/$1"; mkdir -p "$TG_ROOT"/{metadata,dev,system/etc}; echo "${2:-b1}" > "$TG_ROOT/system/etc/go103-build"; : > "$TG_ROOT/dev/kmsg"; }
ok() { if eval "$2"; then echo "ok   $1"; else echo "FAIL $1"; f=1; fi; }
M=metadata/go103
fresh count; "$T/g" start; "$T/g" start; ok "two starts go on" '[ ! -e "$TG_ROOT/edl" ] && [ "$(cat $TG_ROOT/$M/starts)" = 2 ]'
"$T/g" start; ok "third goes to EDL at once" '[ "$(cat $TG_ROOT/edl)" = now ]'; rm "$TG_ROOT/edl"
"$T/g" start; ok "after EDL counting starts again" '[ ! -e "$TG_ROOT/edl" ] && [ "$(cat $TG_ROOT/$M/starts)" = 1 ]'
fresh build; "$T/g" start; "$T/g" start; echo b2 > "$TG_ROOT/system/etc/go103-build"; "$T/g" start; ok "a new build starts at 1" '[ ! -e "$TG_ROOT/edl" ] && [ "$(cat $TG_ROOT/$M/starts)" = 1 ]'
fresh conf; "$T/g" start; "$T/g" start; "$T/g" confirm >/dev/null; rm "$TG_ROOT/dev/.go103-confirmed"; "$T/g" start; "$T/g" start; ok "confirm clears the count" '[ ! -e "$TG_ROOT/edl" ]'
fresh bad; mkdir "$TG_ROOT/$M"; echo b1 > "$TG_ROOT/$M/build"; echo 'x99' > "$TG_ROOT/$M/starts"; "$T/g" start; ok "damaged count is 1" '[ "$(cat $TG_ROOT/$M/starts)" = 1 ]'
fresh late; "$T/g" start; echo hello > "$TG_ROOT/dev/kmsg"; TG_LIMIT=1 "$T/g" watch; ok "no confirm: EDL through init" '[ "$(cat $TG_ROOT/edl)" = init ]'; ok "kernel log saved" 'grep -q hello $TG_ROOT/$M/kmsg.txt'
fresh good; "$T/g" start; (sleep 0.7; "$T/g" confirm >/dev/null) & TG_LIMIT=2 "$T/g" watch; wait; ok "confirmed in time: no EDL, watch ends" '[ ! -e "$TG_ROOT/edl" ] && grep -q confirmed $TG_ROOT/$M/log'
fresh big; "$T/g" start; head -c 2000000 /dev/zero > "$TG_ROOT/dev/kmsg"; TG_LIMIT=1 "$T/g" watch; ok "log is capped" '[ $(stat -f %z "$TG_ROOT/$M/kmsg.txt" 2>/dev/null || stat -c %s "$TG_ROOT/$M/kmsg.txt") -le 786432 ]'; ok "limit still works with a full log" '[ -e "$TG_ROOT/edl" ]'
fresh charge; touch "$TG_ROOT/charging"; for i in 1 2 3 4; do "$T/g" start; done; ok "charging while off is not a start" '[ ! -e "$TG_ROOT/edl" ] && [ ! -e "$TG_ROOT/$M/starts" ]'
TG_LIMIT=1 "$T/g" watch & w=$!; sleep 3; ok "charging longer than the limit: no EDL" '[ ! -e "$TG_ROOT/edl" ] && kill -0 $w'
rm "$TG_ROOT/charging"; wait $w; ok "going on from charging: counted and watched" '[ "$(cat $TG_ROOT/edl)" = init ] && [ "$(cat $TG_ROOT/$M/starts)" = 1 ]'
exit $f
