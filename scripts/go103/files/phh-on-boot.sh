#!/system/bin/sh
# Go 10.3: the parts of TrebleDroid's phh-on-boot.sh this tablet needs. Left out on purpose: `bootctl
# mark-boot-successful` (writes the partition table) and "Clear looping services" (stops anything mid-restart).
if [ ! -e /sys/fs/bpf/netd_shared/map_netd_uid_owner_map ]; then
    settings put global restricted_networking_mode 0
    log -t phh-on-boot "restricted networking off: no uid_owner_map"
fi
[ -f /sys/fs/fuse/features/fuse_bpf ] || setprop persist.sys.fuse.bpf.override false
setprop ctl.start media.swcodec
for i in wpa p2p; do
    f=/data/misc/wifi/${i}_supplicant.conf
    [ -f $f ] || cp /vendor/etc/wifi/wpa_supplicant.conf $f
    chmod 0660 $f
    chown wifi:system $f
done
# the trial only: no setup pages, awake for 30 minutes (a sleeping e-paper screen looks frozen), `adb root` allowed
if [ ! -f /data/adbroot/enabled ]; then
    settings put secure user_setup_complete 1
    settings put global device_provisioned 1
    pm disable-user --user 0 org.lineageos.setupwizard
    am force-stop org.lineageos.setupwizard   # its process keeps Home, Recents and the shade disabled while it lives
    am force-stop com.android.launcher3   # it read "setup not finished" when it started
    settings put system screen_off_timeout 1800000
    for k in window_animation_scale transition_animation_scale animator_duration_scale; do settings put global $k 0; done   # each animation frame costs an e-paper refresh
    cmd uimode night no
    locksettings set-disabled true   # Android puts an untouched lock screen back to sleep after 4 to 10 s
    # Android's own black, white and grey colours: tinted greys are muddy on e-paper
    settings put secure theme_customization_overlay_packages '{"android.theme.customization.system_palette":"FFFFFF","android.theme.customization.accent_color":"FFFFFF","android.theme.customization.color_source":"preset","android.theme.customization.theme_style":"MONOCHROMATIC"}'
    settings put secure accessibility_text_cursor_blink_interval_ms 2147483647   # a blinking cursor is a refresh every half second
    cmd overlay enable-exclusive --category com.android.internal.systemui.navbar.threebutton   # Back, Home, Recents: the swipe is unreliable here
    K=com.bookedos.keyboard/.ime.KeyboardService
    ime enable $K && ime set $K
    setprop ctl.start go103-look
    echo 1 > /data/adbroot/enabled
    setprop ctl.restart adb_root
fi
exit 0
