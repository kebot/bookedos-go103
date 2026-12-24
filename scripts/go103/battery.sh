#!/bin/bash
# SPDX-License-Identifier: AGPL-3.0-only
# Battery of the Go 10.3 over a night (plan 04, W6). Reads only; needs USB and `adb root`.
#   battery.sh start    note the counters, then pull the cable
#   battery.sh stop     after the night: mAh per hour, share of time suspended, what woke it
# The counters start again with the tablet: a restart in between makes the night void, and `stop` says so.
set -euo pipefail
B=${GO103_FILES:-$HOME/codes/go103-files}/battery; umask 077; mkdir -p "$B"
snap() {
    adb root >/dev/null; sleep 2; adb wait-for-device
    adb shell 'echo "boot $(cat /proc/sys/kernel/random/boot_id)"; echo "wall $(date +%s)"; echo "boottime $(cut -d. -f1 /proc/uptime)"
        echo "mono $(awk "/^now at/{print int(\$3/1000000000); exit}" /proc/timer_list)"
        for f in charge_counter capacity; do echo "$f $(cat /sys/class/power_supply/battery/$f 2>/dev/null)"; done
        echo "suspends $(cat /sys/power/suspend_stats/success 2>/dev/null || awk "/^success/{print \$2}" /sys/kernel/debug/suspend_stats)"' </dev/null | tr -d '\r'
}
v() { awk -v k="$2" '$1==k{print $2}' "$1"; }
trap 'adb unroot >/dev/null 2>&1 || true' EXIT
case "${1:-}" in
start) snap | tee "$B/start.txt";;
stop)  N=$B/$(date +%Y%m%d-%H%M).txt; snap > "$N"; S=$B/start.txt
       [ "$(v "$S" boot)" = "$(v "$N" boot)" ] || { echo "restarted since the start: this night does not count"; exit 1; }
       awk -v q0="$(v "$S" charge_counter)" -v q1="$(v "$N" charge_counter)" -v b0="$(v "$S" boottime)" -v b1="$(v "$N" boottime)" -v m0="$(v "$S" mono)" -v m1="$(v "$N" mono)" -v s0="$(v "$S" suspends)" -v s1="$(v "$N" suspends)" \
           -v c0="$(v "$S" capacity)" -v c1="$(v "$N" capacity)" 'BEGIN { h=(b1-b0)/3600; printf "%.1f h, %d %% to %d %%, %.1f mAh/h, suspended %.1f %% of the time, %d suspends\n", h, c0, c1, (q0-q1)/1000/h, 100*(1-(m1-m0)/(b1-b0)), s1-s0 }'
       adb shell 'dumpsys batterystats --charged | grep -E "Wake lock|Kernel Wake|Wakeup reason" | head -25' </dev/null | tee -a "$N";;
*) sed -n 3,7p "$0"; exit 1;;
esac
