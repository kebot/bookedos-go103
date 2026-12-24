#!/bin/bash
# After `trial.sh start --yes`: report how the tablet comes back. Reads only; the first adb answer from the trial is confirmed.
#   exit 0 trial up and confirmed, 3 stock came back, 4 EDL (9008), 5 fastboot, 6 nothing in LIMIT seconds, 7 up but not confirmed, 8 kernel crash (900E)
cd "$(dirname "$0")"; T0=$(date +%s); LIMIT=${LIMIT:-840}; last=""; sleep "${SETTLE:-15}"
say() { [ "$1" = "$last" ] || { echo "$(( $(date +%s) - T0 ))s $1"; last=$1; }; }
q() { perl -e 'alarm 8; exec @ARGV' "$@" </dev/null 2>/dev/null | tr -d '\r'; }
while [ $(( $(date +%s) - T0 )) -lt "$LIMIT" ]; do
  st=$(q adb get-state)
  if [ "$st" = device ]; then
    if [ "$(q adb shell getprop ro.build.version.sdk)" = 37 ]; then say "trial answers on adb"
      [ "$(q adb shell getprop sys.boot_completed)" = 1 ] || { say "still starting"; sleep 3; continue; }
      if perl -e 'alarm 60; exec @ARGV' bash ./trial.sh confirm </dev/null; then exit 0; fi
      n=$((${n:-0}+1)); [ $n -ge 4 ] && exit 7
    elif [ -n "$(q adb shell getprop ro.build.display.id)" ]; then say "stock is back"; exit 3; fi
  elif q ioreg -p IOUSB -l -w0 | grep -qE '"idProduct" = 36872'; then say "EDL (9008)"; exit 4
  elif q ioreg -p IOUSB -l -w0 | grep -qE '"idProduct" = 36878'; then say "kernel crash dump mode (900E): hold the power button about 15 s"; exit 8
  elif q fastboot devices | grep -q fastboot; then say "fastboot"; exit 5
  else say "no answer yet (${st:-no usb device})"; fi
  sleep 3
done; say "nothing"; exit 6
