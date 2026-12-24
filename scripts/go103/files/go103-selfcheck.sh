#!/system/bin/sh
# Installed system only: nobody confirms a start from a computer there. This start counts as good once Android, adb and the
# display engine have all run for 40 seconds in a row; otherwise go103-trialguard restarts into EDL after 10 minutes.
ok=0; n=0
while [ $n -lt 58 ]; do
    if [ "$(getprop sys.boot_completed)" = 1 ] && [ "$(getprop init.svc.adbd)" = running ] && [ "$(getprop init.svc.surfaceflinger)" = running ] \
       && pidof epdbridge >/dev/null; then ok=$((ok + 1)); else ok=0; fi
    if [ $ok -ge 5 ]; then /system/bin/go103-trialguard mark "self-check good"; exec /system/bin/go103-trialguard confirm; fi
    n=$((n + 1)); sleep 10
done
/system/bin/go103-trialguard mark "self-check failed"
