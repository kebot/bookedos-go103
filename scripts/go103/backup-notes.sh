#!/bin/bash
# SPDX-License-Identifier: AGPL-3.0-only
# Copy the BookedOS apps' data (notes, books, feeds, settings) and the Documents and Download folders from the Go 10.3 to this
# computer, and compare every note file. Needs USB and `adb root`. The copy is private: it stays in $GO103_FILES/notes-backup.
#   backup-notes.sh          prints the folder of the checked copy
set -euo pipefail
B=${GO103_FILES:-$HOME/codes/go103-files}/notes-backup; T=$B/$(date +%Y%m%d-%H%M%S); umask 077; mkdir -p "$T/x"
[ "$(adb shell getprop ro.product.device </dev/null | tr -d '\r')" ] || { echo "no tablet"; exit 1; }
adb root >/dev/null; sleep 2; adb wait-for-device
trap 'adb unroot >/dev/null 2>&1 || true' EXIT
N=data/data/com.bookedos.inknotes/files
adb shell am force-stop com.bookedos.inknotes </dev/null     # nothing half written
adb exec-out 'cd / && tar cf - --exclude="*/cache" --exclude="*/code_cache" data/data/com.bookedos.* data/user_de/0/com.bookedos.* data/media/0/Documents data/media/0/Download 2>/data/local/tmp/notes-tar.err' > "$T/apps.tar"
adb shell 'cat /data/local/tmp/notes-tar.err; rm -f /data/local/tmp/notes-tar.err' </dev/null | tr -d '\r' > "$T/not-copied.txt"
[ ! -s "$T/not-copied.txt" ] || { echo "the tablet could not read everything (not-copied.txt):"; head -5 "$T/not-copied.txt"; }
tar xf "$T/apps.tar" -C "$T/x"
adb shell "cd /$N && find . -type f -exec sha256sum {} +" </dev/null | tr -d '\r' | awk '{print $1}' > "$T/tablet.txt"
(cd "$T/x/$N" && find . -type f | LC_ALL=C sort | tr '\n' '\0' | xargs -0 shasum -a 256 | awk '{print $1}') > "$T/mac.txt"
n=$(wc -l < "$T/tablet.txt" | tr -d ' ')
[ "$n" -gt 0 ] && diff -q <(sort "$T/tablet.txt") <(sort "$T/mac.txt") >/dev/null || { echo "THE COPY DIFFERS: $T"; exit 1; }
echo "$n note files copied and identical: $T"
