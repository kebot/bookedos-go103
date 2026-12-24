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
        self.writes, self.reset, self.fault, self.charged = [], 0, None, True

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


def go(t, side, update=None, blind=False):
    I.edl = t
    if t.charged:
        I.CHARGED.write_text("80\n")
    else:
        I.CHARGED.unlink(missing_ok=True)
    out = io.StringIO()
    try:
        with contextlib.redirect_stdout(out):
            I.write(side, update, blind)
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
    IMG = sorted((I.F / "out/builds").glob("go103-install-*.img"))[0]
    with tempfile.TemporaryDirectory(dir=I.F / "out") as d:
        d = Path(d)
        I.LEVEL, I.HALF, I.CHARGED = d / "level", d / "half", d / "charged"   # never the real tablet's notes
        t = Tablet(d); t.charged = False
        ok("battery was not checked" in go(t, "new") and not t.writes and not I.HALF.exists(), "battery not checked: nothing written")
        ok(go(t, "new", blind=True) == "done" and good(t, "new") and not I.HALF.exists(), "a tablet that does not start: written on --battery-unknown")
        sysn = next(r for r in m["ranges"] if r["name"] == "system")["sector"]
        t.poke(0, sysn + 1000, b"\x11" * I.S)   # broken, sent to EDL by its own guard: the update repairs it
        ok("--battery-unknown" in go(t, "new", IMG) and go(t, "new", IMG, blind=True) == "done", "so is an update, and the refusal says how")
        t.charged = True
        t.fault = lambda s, k: 0
        ok("does not read back" in go(t, "old") and not I.HALF.exists(), "nothing reached the tablet: no note of a half written one")
        t.fault = None
        ok(go(t, "new", IMG) == "done", "and it can still be updated")
        t.writes = []; t.fault = lambda s, k: 0 if s == I.MISC and k > 1 else None
        ok("does not read back" in go(t, "new", IMG) and I.HALF.read_text() == "verified\n", "only the marker is left: noted as verified")
        t.fault = None; ok(go(t, "new", IMG) == "done" and not I.HALF.exists() and not any(t.at(0, I.MISC, 1)), "an update may finish that")
        t = Tablet(d)
        ok(go(t, "new") == "done" and t.reset == 1 and good(t, "new"), "install writes every range and restarts once")
        ok(t.writes[0] == I.MISC and t.writes[-1] == I.MISC and not any(t.at(0, I.MISC, 1)), "marker first, taken away last")
        ok(I.LEVEL.read_text().strip() == I.prop(I.OUT / "new/system", "ro.build.version.security_patch") and not I.HALF.exists(), "install notes the patch level")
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
        # the tablet restarted meanwhile: recovery has read the marker and written it back its own way; the battery cannot be read any more
        t.poke(0, I.MISC, b"boot-recovery".ljust(32, b"\0") + b"okay".ljust(32, b"\0")); t.fault, t.charged = None, False
        ok("stopped half way" in go(t, "new", IMG) and t.reset == 0, "an update does not finish a torn install")
        ok(go(t, "new") == "done" and good(t, "new") and not any(t.at(0, I.MISC, 1)), "a second run finishes what the first one left")
        t.charged = True
        # an update: a tablet in use, its data and keys changed since the install, the system another build
        sysr = next(r for r in m["ranges"] if r["name"] == "system")
        used = {I.METADATA + 5: b"\x77" * I.S, I.USERDATA + 9: b"\x66" * I.S}
        for sector, d_ in used.items():
            t.poke(0, sector, d_)
        t.poke(0, sysr["sector"] + 1000, b"\x11" * I.S)
        before = {r["name"]: I.sha(t.lun[r["lun"]], r["sector"] * I.S, r["sectors"] * I.S) for r in m["ranges"]}
        t.writes, t.reset = [], 0
        ok(go(t, "new", IMG) == "done" and t.reset == 1, "update runs and restarts")
        ok(set(t.writes) == {I.MISC, sysr["sector"]} and not any(t.at(0, I.MISC, 1)), "update writes the system and the marker only")
        ok(all(I.sha(t.lun[r["lun"]], r["sector"] * I.S, r["sectors"] * I.S) == (I.sha(IMG) if r["name"] == "system" else before[r["name"]]) for r in m["ranges"]), "data and keys as they were")
        # forward to the newest build and back to the first: the way back after a bad update
        newest = sorted((I.F / "out/builds").glob("go103-install-*.img"))[-1]
        for to in (newest, IMG):
            r = go(t, "new", to)
            ok(r == "done" and I.sha(t.lun[0], sysr["sector"] * I.S, sysr["sectors"] * I.S) == I.sha(to)
               and all(t.at(0, x, 1) == v for x, v in used.items()), f"update to {to.stem}, data kept" + ("" if r == "done" else f" ({r})"))
        t = Tablet(d); r = go(t, "new", IMG)
        ok("cannot be updated" in r and not t.writes and not t.reset, "update of a stock tablet: refused, nothing written")
        # images `update` must refuse before it talks to the tablet
        bad = d / "bad.img"; subprocess.run(["cp", "-c", IMG, bad], check=True); bad.chmod(0o600)
        shutil.copy(IMG.with_suffix(".sha256"), d / "bad.sha256")
        with open(bad, "r+b") as f:
            f.seek(1 << 30); f.write(b"\x01")
        t.writes = []
        ok("damaged" in go(t, "new", bad) and not t.writes, "a damaged image: refused")
        real, I.prop = I.prop, lambda img, key: "2026-11-01"
        ok("older than" in go(t, "new", IMG) and not t.writes, "an older security patch: refused")
        I.prop = real
        # a tablet that is not the backed-up one
        t = Tablet(d); t.poke(0, I.MISC, b"boot-recovery".ljust(64, b"\0") + b"recovery\n--wipe_data\n")
        ok("misc" in go(t, "new") and not t.writes, "another message for recovery: nothing written")
        for lun, sector, what in ((0, 2, "partition table"), (4, I.gpt(I.head(I.B4, 64 * I.S))["boot_a"][0], "boot_a"),
                                  (0, I.SUPER + m["vendor"][0][0] // I.S + 7, "vendor_a"), (0, I.MISC, "misc")):
            t = Tablet(d); t.poke(lun, sector, b"\x5a" * 64)
            r = go(t, "new")
            ok(what in r and not t.writes and not t.reset, f"changed {what}: nothing written")
    print(n, "checks passed")


main()
