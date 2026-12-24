#!/system/bin/sh
# SPDX-License-Identifier: AGPL-3.0-only
# Go 10.3: SurfaceFlinger must compose one full picture. Given separate layers, the panel driver misreads their sizes and the
# kernel crashes (2026-12-24, trial 2). Runs each time SurfaceFlinger starts; the engine repeats it every minute.
for i in $(seq 60); do
    case "$(service call SurfaceFlinger 1008 i32 1 2>&1)" in *"Parcel(NULL)"*) log -t go103 "one picture: set after $i tries"; exit 0;; esac
    sleep 0.2
done
log -t go103 "one picture: NOT set"; exit 1
