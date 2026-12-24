#!/system/bin/sh
# SPDX-License-Identifier: AGPL-3.0-only
# Go 10.3: changes to settings that reach a system already in use (phh-on-boot.sh's own run at the first start only). Each step
# runs once, after the storage is unlocked; its number is kept only when it went through. Never clear an app's data here.
F=/data/adbroot/go103-step; P=com.bookedos.epdsettings
n=0; while [ "$(getprop sys.user.0.ce_available)" != true ]; do n=$((n + 1)); [ $n -ge 720 ] && exit 0; sleep 5; done
at=$(cat $F 2>/dev/null); case "$at" in ""|*[!0-9]*) at=0;; esac
step1() {
    pm grant $P android.permission.BLUETOOTH_CONNECT || return 1     # the Quick Panel reads the Bluetooth state
    for t in ModeTile SleepTile ScreenshotTile PowerTile; do pm default-state --user 0 $P/.$t || return 1; done   # off in the first builds
    [ "$(settings get system screen_off_timeout)" = 1800000 ] && settings put system screen_off_timeout 300000      # the trials' 30 minutes
    settings put global ble_scan_always_enabled 0; settings put secure show_rotation_suggestions 0
    # switched off, not removed: `pm enable <name>` or Settings > Apps brings one back
    for a in com.android.calculator2 com.android.deskclock com.android.dialer com.android.messaging com.android.contacts \
             org.lineageos.aperture org.lineageos.recorder org.lineageos.audiofx; do
        pm path $a >/dev/null 2>&1 && { pm disable-user --user 0 $a >/dev/null || return 1; }
    done
    return 0
}
step2() { sh /system/bin/go103-look.sh colours; }     # status bar, notification cards, Settings: black and white (2026-12-24)
# lying on its screen, or held over the head in bed, Android took the tablet for put away and switched the display off 7 s later (2026-12-24)
step3() { device_config put attention_manager_service enable_flip_to_screen_off false; }
i=$((at + 1))
while [ "$(type step$i 2>/dev/null | grep -c function)" = 1 ]; do
    step$i || { log -t go103 "step $i failed, again at the next start"; exit 1; }
    echo $i > $F; log -t go103 "step $i done"; i=$((i + 1))
done
exit 0
