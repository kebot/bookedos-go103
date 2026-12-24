#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""install.py's writing half against a pretend tablet: clones of the backup behind the same rs/ws/reset calls. Needs GO103_FILES (private)."""
import io, contextlib, shutil, subprocess, sys, tempfile
from pathlib import Path
from types import SimpleNamespace as R
sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import install as I

OK, BAD = R(returncode=0, stdout="", stderr=""), R(returncode=1, stdout="", stderr="")


class Tablet:
    def __init__(self, d):
        self.lun = {0: d / "lun0", 4: d / "lun4"}
        for l, b in ((0, I.B0), (4, I.B4)):
            subprocess.run(["cp", "-c", b, self.lun[l]], check=True); self.lun[l].chmod(0o600)
        with open(self.lun[0], "r+b") as f:
            f.truncate(I.USERDATA * I.S + I.WIPE)
        self.poke(0, I.USERDATA, b"\x33" * I.WIPE)   # a used data partition
        self.writes, self.reset, self.fault = [], 0, None

    def at(self, lun, sector, n):
        return I.head_at(self.lun[lun], sector * I.S, n * I.S)

    def poke(self, lun, sector, data):
        with open(self.lun[lun], "r+b") as f:
            f.seek(sector * I.S); f.write(data)

    def __call__(self, *a):
        if a[0] == "reset":
            self.reset += 1; return OK
        lun = int(a[-1].split("=")[1])
        if a[0] == "rs":
            I.cut(self.lun[lun], a[1] * I.S, a[2] * I.S, a[3]); return OK
        assert a[0] == "ws"
        self.writes.append(a[1])
        n = Path(a[2]).stat().st_size
        cut = self.fault(a[1], len(self.writes)) if self.fault else None
        with open(a[2], "rb") as i, open(self.lun[lun], "r+b") as o:
            o.seek(a[1] * I.S)
            left = n if cut is None else cut
            while left:
                b = i.read(min(1 << 24, left)); o.write(b); left -= len(b)
        return OK if cut is None else BAD


def go(t, side):
    I.edl = t
    out = io.StringIO()
    try:
        with contextlib.redirect_stdout(out):
            I.write(side)
        return "done"
    except SystemExit as e:
        return str(e)


def main():
    n = 0

    def ok(c, what):
        nonlocal n
        if not c:
            raise SystemExit("FAILED: " + what)
        n += 1; print("ok", what)
    m = I.manifest()
    I.manifest = lambda: m
    mark = I.marked(b"\0" * I.S)

    def good(t, side):
        return all(I.sha(t.lun[r["lun"]], r["sector"] * I.S, r["sectors"] * I.S) == r[side] for r in m["ranges"])
    with tempfile.TemporaryDirectory(dir=I.F / "out") as d:
        d = Path(d)
        t = Tablet(d)
        ok(go(t, "new") == "done" and t.reset == 1 and good(t, "new"), "install writes every range and restarts once")
        ok(t.writes[0] == I.MISC and t.writes[-1] == I.MISC and not any(t.at(0, I.MISC, 1)), "marker first, taken away last")
        ok(set(t.writes) == {I.MISC} | {r["sector"] for r in m["ranges"]}, "nothing else is written")
        t.writes = []
        ok(go(t, "old") == "done" and good(t, "old"), "restore brings the stock bytes back")
        # a write that tears half way, once, then twice
        t = Tablet(d); seen = []
        t.fault = lambda s, k: 5 * I.MB if s == I.SUPER + I.MB // I.S and not seen and not seen.append(1) else None
        ok(go(t, "new") == "done" and good(t, "new"), "one torn write is written again")
        t = Tablet(d); t.fault = lambda s, k: 5 * I.MB if s == I.SUPER + I.MB // I.S else None
        r = go(t, "new")
        ok("does not read back" in r and t.reset == 0 and t.at(0, I.MISC, 1) == mark, "two torn writes: stop, no restart, marker stays")
        t.fault = None
        ok(go(t, "new") == "done" and good(t, "new") and not any(t.at(0, I.MISC, 1)), "a second run finishes what the first one left")
        # a tablet that is not the backed-up one
        for lun, sector, what in ((0, 2, "partition table"), (4, I.gpt(I.head(I.B4, 64 * I.S))["boot_a"][0], "boot_a"),
                                  (0, I.SUPER + m["vendor"][0][0] // I.S + 7, "vendor_a"), (0, I.MISC, "misc")):
            t = Tablet(d); t.poke(lun, sector, b"\x5a" * 64)
            r = go(t, "new")
            ok(what in r and not t.writes and not t.reset, f"changed {what}: nothing written")
    print(n, "checks passed")


main()
