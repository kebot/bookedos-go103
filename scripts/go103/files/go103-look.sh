#!/system/bin/sh
# SPDX-License-Identifier: AGPL-3.0-only
# Go 10.3: the black and white look, set once at the first start (phh-on-boot.sh) or by hand: go103-look.sh [off]
# Fabricated overlays, not a framework overlay in the image: a wrong one of those stops Android from starting; each of these can
# be switched off on the running system. `off` takes them all away.
PRE=com.android.shell:bk_
colours() { cat <<L
android surface_dim system_surface_dim_light ffffff
android surface system_surface_light ffffff
android surface_bright system_surface_bright_light ffffff
android surface_container system_surface_container_light ffffff
android surface_container_low system_surface_container_low_light ffffff
android surface_container_lowest system_surface_container_lowest_light ffffff
android background system_background_light ffffff
android a200 system_accent2_200 ffffff
android eff1 system_surface_effect_1_light e6e6e6
com.android.systemui shade shade_panel_fallback ffffff
com.android.launcher3 ovscrim overview_scrim ffffff
com.android.launcher3 wfall widget_picker_blur_fallback_light ffffff
com.android.launcher3 folder folder_background_light ffffff
com.android.launcher3 icfg themed_icon_color 000000
com.android.launcher3 icbg themed_icon_background_color ffffff
L
}
if [ "$1" = off ]; then colours | while read -r t n c v; do cmd overlay disable --user 0 $PRE$n </dev/null; done; cmd overlay disable --user 0 com.bookedos.overlay.launcher 2>/dev/null; exit 0; fi
colours | while read -r t n c v; do
    { cmd overlay fabricate --target $t --name bk_$n $t:color/$c 0x1c 0xff$v && cmd overlay enable --user 0 $PRE$n; } </dev/null || log -t go103 "look: $n not set"
done
# the launcher's own settings: icon shape, one-colour icons (its app list has a switch that only its file holds)
A=content://com.android.launcher3.grid_control; F=/data/data/com.android.launcher3/shared_prefs/com.android.launcher3.prefs.xml
content update --uri $A/shape --bind shape_key:s:rounded_rect
content update --uri $A/icon_themed --bind boolean_value:b:true
sleep 2
# shapes and the first bottom row: in the image but off; a new home screen reads its layout once, so only a first start clears it
if cmd overlay enable --user 0 com.bookedos.overlay.launcher 2>/dev/null && [ "$1" = first ]; then
    pm clear com.android.launcher3; sleep 3; input keyevent HOME; sleep 5
    content update --uri $A/shape --bind shape_key:s:rounded_rect; content update --uri $A/icon_themed --bind boolean_value:b:true; sleep 2
fi
am force-stop com.android.launcher3
[ -f $F ] && ! grep -q pref_allapps_themed_icons $F && sed -i 's#</map>#    <boolean name="pref_allapps_themed_icons" value="true" />\n</map>#' $F
exit 0
