#!/bin/bash
# SPDX-License-Identifier: AGPL-3.0-only
# One-shot trial on the Go 10.3 (docs/port-go103/01, C5). Steps that change the tablet need --yes, each time.
#   check | push --yes | install --yes | wait | start --yes        on stock
#   again --yes                                                    on stock: one more start of the installed trial, its data kept
#   confirm | facts | logs                                         in the trial (within 10 minutes of its start)
#   engine start|stop|log                                       in the trial: the display engine (v2 starts it by itself)
#   back | cleanup --yes                                           return to stock; remove the trial from stock
set -euo pipefail
B=${GO103_FILES:-$HOME/codes/go103-files}; IMG=$B/out/trial-v3.img; GZ=$IMG.gz; DEV=/storage/emulated/0/Download/go103-trial.gz
DATA=$((8 << 30)); STOCK=2026-05-19_22-31_4.2-rel_0519_c76f35ce8; PK=com.android.dynsystem
sh_() { adb shell "$@" </dev/null | tr -d '\r'; }
die() { echo "STOP: $*" >&2; exit 1; }
yes_() { [ "${1:-}" = --yes ] || die "this changes the tablet: add --yes after the owner agreed to this step"; }
stock() { [ "$(sh_ getprop ro.product.vendor.model)" = Go103 ] || die "not a Go103"; case "$(sh_ getprop ro.build.display.id)" in *"$STOCK"*) ;; *) die "not the stock system that was backed up";; esac; }
trial() { [ "$(sh_ getprop ro.build.version.sdk)" = 37 ] || die "the trial is not running"; }
check() {
  stock; [ "$(cut -d' ' -f1 "$B/out/trial-v3.sha256")" = "$(shasum -a 256 "$IMG" | cut -d' ' -f1)" ] || die "image hash"
  local st lv free total size; st=$(sh_ gsi_tool status 2>/dev/null | tail -1); [ "$st" = normal ] || die "a trial exists already: $st"
  lv=$(sh_ dumpsys battery | awk '/ level:/{print $2}'); [ "$lv" -ge 60 ] || die "battery $lv %"
  read -r total free < <(sh_ df /data | awk 'END{print $2, $4}'); size=$(( ($(stat -f %z "$IMG") + $(stat -f %z "$GZ") + DATA) / 1024 ))
  local pct=$(( (free - size) * 100 / total )); [ $pct -ge 42 ] || die "only $pct % of /data would stay free; the installer wants 40"
  [ "$(sh_ getprop ro.boot.slot_suffix)" = _a ] || die "slot"
  echo "ok: stock build, no trial, battery $lv %, $pct % of /data stays free"
}
case "${1:-}" in
check) check;;
push) yes_ "${2:-}"; check; adb push "$GZ" "$DEV"; [ "$(sh_ sha256sum "$DEV" | cut -d' ' -f1)" = "$(shasum -a 256 "$GZ" | cut -d' ' -f1)" ] || die "the copy differs"; echo "copied and verified";;
install) yes_ "${2:-}"; check; sh_ setprop persist.sys.fflag.override.settings_dynamic_system true
  sh_ am start-activity -n $PK/$PK.VerificationActivity -a android.os.image.action.START_INSTALL -d "file://$DEV" --el KEY_SYSTEM_SIZE "$(stat -f %z "$IMG")" --el KEY_USERDATA_SIZE $DATA
  echo "if the tablet asks for the PIN or a confirmation, the owner answers it there";;
wait) for _ in $(seq 100); do s=$(sh_ logcat -d -s DynamicSystemInstallationService | tail -1); case "$s" in *"status: READY"*) echo installed; exit 0;; esac; sleep 5; done; sh_ logcat -d -s DynamicSystemInstallationService InstallationAsyncTask gsid | tail -30; die "not installed yet: $s";;
start) yes_ "${2:-}"; stock   # READY is not enabled: this action arms the trial for one start and restarts
  sh_ dumpsys activity services $PK | grep -q DynamicSystemInstallationService || die "the installer is not waiting (READY): install again"
  sh_ am startservice -n $PK/$PK.DynamicSystemInstallationService -a $PK.ACTION_REBOOT_TO_DYN_SYSTEM; echo "now: watch-start.sh";;
again) yes_ "${2:-}"; stock; sh_ gsi_tool status 2>/dev/null | grep -q installed || die "no trial is installed"
  sh_ gsi_tool enable --single-boot; adb reboot; echo "now: watch-start.sh";;
confirm) trial; [ "$(sh_ getprop sys.boot_completed)" = 1 ] || die "still starting"
  for _ in 1 2 3 4 5; do adb root >/dev/null 2>&1; sleep 2; adb wait-for-device; [ "$(sh_ id -u)" = 0 ] && break; done; [ "$(sh_ id -u)" = 0 ] || die "no root yet"
  # proof, not absence of a warning: /data's encrypted device must sit on userdata_gsi
  below=$(sh_ 'dmctl table userdata' | grep -oE '[0-9]+:[0-9]+' | tail -1) || true; own=$(sh_ 'cat /sys/class/block/$(basename $(dmctl getpath userdata_gsi))/dev') || true
  echo "/data sits on $below, the trial's own data device is $own"; sh_ 'grep " /data " /proc/mounts; ls /metadata/vold/metadata_encryption/dsu' || true
  [ -n "$own" ] && [ "$below" = "$own" ] || die "cannot prove that /data is the trial's own: run '$0 back' now"
  sh_ /system/bin/go103-trialguard confirm;;
facts) trial; sh_ 'getprop ro.build.version.release; uptime; cat /metadata/go103/log; getprop | grep -E "init.svc.*(restarting|stopped)" | head -40; dmctl list devices; cat /proc/mounts | grep -E " /(data|metadata|vendor|persist)"';;
logs) trial; o=$B/logs/trial-$(date +%Y%m%d-%H%M%S); mkdir -p "$o"; adb pull /metadata/go103 "$o/" >/dev/null; adb exec-out logcat -d -b all > "$o/logcat.txt"; adb exec-out dmesg > "$o/dmesg.txt"; adb exec-out getprop > "$o/getprop.txt"; echo "$o";;
engine) trial; [ "$(sh_ id -u)" = 0 ] || { adb root >/dev/null; sleep 2; adb wait-for-device; }
  case "${2:-}" in
  start) sh_ 'rm -f /data/local/tmp/panel.stop; grep -q su:s0 /system/etc/init/go103.rc && setprop ctl.start go103-epd || { setsid /system/bin/epdbridge --device go103 --panel-only </dev/null >/dev/null 2>&1 & }; sleep 4; pgrep -l epdbridge; dmesg | grep epdbridge: | tail -15';;
  stop) sh_ 'touch /data/local/tmp/panel.stop; setprop ctl.stop go103-epd; pkill -x epdbridge; sleep 1; pgrep -l epdbridge || echo stopped';;
  log) sh_ 'dmesg | grep -E "epdbridge:|SEND_UPDATE" | tail -80; cat /sys/class/sepdc/debug/status';;
  *) die "engine start|stop|log";; esac;;
back) trial; adb reboot; echo "restarting to stock";;
cleanup) yes_ "${2:-}"; stock; sh_ gsi_tool wipe; sh_ rm -f "$DEV"; sh_ gsi_tool status 2>/dev/null | tail -1;;
*) sed -n 3,9p "$0"; exit 2;;
esac
