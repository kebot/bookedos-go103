#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Install the Go 10.3 system permanently, or put stock back (docs/port-go103/06, N5-N10).

    install.py edl      check the battery over adb (50 % or more) and restart the tablet into EDL; nothing below writes without it
    install.py build    make every range to write, offline, from the backup and the system image
    install.py check    write them into a COPY of the backup and check the result, both ways (install, then restore)
    install.py install --yes-erase-this-tablet      write to the tablet (in EDL), read back, restart
    install.py restore --yes-erase-this-tablet      the same with the stock bytes
    install.py update IMAGE --yes-replace-the-system      only the system (and the marker): notes, apps and settings stay. Refused unless
                                                    the tablet already has this installer's tables
    --battery-unknown after any of the three: only for a tablet that no longer starts, so that `edl` cannot ask it; charge it for some hours first

Written, and nothing else: a marker in the first sector of misc (put back at the end), the first 1 MiB of super (only slot 0 of its table changes), the place of the new system in super, vbmeta_a,
metadata, the first 16 MiB of userdata. vendor_a, boot_a, the partition tables and every calibration partition are only read.
"""
import hashlib, json, os, shutil, struct, subprocess, sys, tempfile, time
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent.parent / "bookedos-installer"))
import lpmeta as lp

F = Path(os.environ.get("GO103_FILES", Path.home() / "codes/go103-files"))
OUT, B0, B4 = F / "out/install", F / "backup/pass1/lun0_0_1116712.bin", F / "backup/pass1/lun4_0_258304.bin"
IMG = F / "out/system-install.img"
LEVEL, HALF, CHARGED = F / "out/patch-level", F / "out/unfinished", F / "out/battery-checked"   # what the tablet ran; a write that did not end; `edl`'s note
E2 = Path("/opt/homebrew/opt/e2fsprogs/sbin")
S, MB = 4096, 1 << 20
SUPER, METADATA, USERDATA, VBMETA, MISC = 8712, 1106472, 1116712, 90294, 8200      # first sectors (4096 bytes); super..userdata on LUN 0, vbmeta_a on LUN 4
SUPER_SIZE, WIPE = 4 << 30, 16 * MB
WANT = {0: {"super": (8712, 1057287), "metadata": (1106472, 1110567), "userdata": (1116712, 14507002)},
        4: {"vbmeta_a": (90294, 90309)}}


def die(m):
    raise SystemExit("STOP: " + m)


def run(*a, **k):
    r = subprocess.run([str(x) for x in a], capture_output=True, text=True, stdin=subprocess.DEVNULL, **k)
    if r.returncode:
        die(f"{Path(str(a[0])).name} failed ({r.returncode}): {(r.stdout + r.stderr)[-800:]}")
    return r.stdout


def sha(path, off=0, n=None):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        f.seek(off)
        while n is None or n > 0:
            b = f.read(min(1 << 24, n) if n is not None else 1 << 24)
            if not b:
                break
            h.update(b)
            if n is not None:
                n -= len(b)
    if n:
        die(f"{path} is too short")
    return h.hexdigest()


def cut(src, off, n, dst):
    with open(src, "rb") as f, open(dst, "wb") as o:
        f.seek(off)
        while n:
            b = f.read(min(1 << 24, n))
            if not b:
                die(f"{src} is too short")
            o.write(b); n -= len(b)


def gpt(raw):
    """{name: (first, last)} from the first sectors of a LUN; both checksums must hold"""
    import zlib
    h = bytearray(raw[S:S + 92])
    if h[:8] != b"EFI PART":
        die("no partition table")
    crc = struct.unpack("<I", h[16:20])[0]; h[16:20] = b"\0" * 4
    lba, n, size, tcrc = struct.unpack("<QIII", raw[S + 72:S + 92])
    t = raw[lba * S:lba * S + n * size]
    if zlib.crc32(bytes(h)) != crc or zlib.crc32(t) != tcrc:
        die("partition table checksum")
    out = {}
    for i in range(n):
        e = t[i * size:(i + 1) * size]
        if any(e[:16]):
            name = e[56:128].decode("utf-16le").rstrip("\0")
            if name in out:
                die(f"two partitions named {name}")
            out[name] = struct.unpack("<QQ", e[32:48])
    return out


def head(path, n):
    with open(path, "rb") as f:
        return f.read(n)


def super_head(old, system_size):
    rep = lp.parse_and_validate(old, super_size=SUPER_SIZE)
    if not rep.ok:
        die("stock super table: " + "; ".join(rep.errors))
    t, g, d = rep.slots[0]["table"], rep.geometry, rep.slots[0]["table"]["block_devices"][0]
    first, n = d["first_logical_sector"], system_size // 512
    if system_size % 4096 or first * 512 != MB:
        die("sizes")
    parts = []
    vendor = [(off // 512, size // 512) for off, size in lp.extents_of(rep, 0, "vendor_a")]
    vgroup = next(p for p in t["partitions"] if p["name"] == "vendor_a")
    if first + n > min(a for a, _ in vendor):
        die("the new system would reach into vendor_a")
    parts = [lp.Partition("system_a", lp.ATTR_READONLY, vgroup["group"], [lp.Extent(n, first)]),
             lp.Partition("vendor_a", vgroup["attributes"], vgroup["group"], [lp.Extent(c, a) for a, c in vendor])]
    md = lp.Metadata(lp.Geometry(g["metadata_max_size"], g["slot_count"], g["logical_block_size"]),
                     [lp.BlockDevice(first, d["alignment"], d["alignment_offset"], d["size"], d["name"], d["flags"])],
                     [lp.Group(x["name"], x["max_size"], x["flags"]) for x in t["groups"]], parts, t["flags"], t["minor"] >= 2)
    slot = lp.serialize_table(md).ljust(g["metadata_max_size"], b"\0")
    new = bytearray(old)
    for off in (lp.primary_offset(md.geometry, 0), lp.backup_offset(md.geometry, 0)):
        new[off:off + len(slot)] = slot
    rep = lp.parse_and_validate(bytes(new), super_size=SUPER_SIZE, expected={0: {"system_a": system_size, "vendor_a": sum(c for _, c in vendor) * 512}})
    if not rep.ok:
        die("new super table: " + "; ".join(rep.errors))
    return bytes(new), [(a * 512, c * 512) for a, c in vendor]


def fresh_metadata(dst):
    """The stock file system with every file taken out: the folders keep their owners and labels; no key, no update state, no trial."""
    cut(B0, METADATA * S, 16 * MB, dst)

    def ls(p):
        import re
        o = subprocess.run([str(E2 / "debugfs"), "-R", f"ls -p {p}", str(dst)], capture_output=True, text=True, check=True).stdout
        return [(m[1].startswith("04"), m[2]) for m in re.finditer(r"^/\d+/(\d+)/[^/]*/[^/]*/([^/]+)/", o, re.M) if m[2] not in (".", "..")]
    cmds = []

    def empty(p):
        for isdir, name in ls(p):
            q = f"{p}/{name}"
            if isdir:
                empty(q); cmds.append(f"rmdir {q}")
            else:
                cmds.append(f"rm {q}")
    for isdir, name in ls("/"):
        if not isdir:
            cmds.append(f"rm /{name}")
        elif name != "lost+found":
            empty(f"/{name}")
    if cmds:
        subprocess.run([str(E2 / "debugfs"), "-w", "-f", "-", str(dst)], input="\n".join(cmds) + "\n", text=True, capture_output=True, check=True)
    subprocess.run([str(E2 / "e2fsck"), "-fy", str(dst)], capture_output=True)   # debugfs leaves the counts of shared label blocks
    run(E2 / "e2fsck", "-fn", dst)
    left = [f"{n}/{x}" for d, n in ls("/") if n != "lost+found" for _, x in ls("/" + n)]
    if left or not any(n == "vold" for _, n in ls("/")):
        die(f"metadata is not empty: {left}")


def build():
    if not IMG.is_file():
        die(f"no {IMG}")
    for b in (B0, B4):
        want = dict(reversed(x.split("  ")) for x in (F / "backup/pass1.sha256").read_text().split("\n") if x)[b.name]
        if sha(b) != want:
            die(f"backup damaged: {b.name}")
    for lun, b in ((0, B0), (4, B4)):
        t = gpt(head(b, 64 * S))
        for name, r in WANT[lun].items():
            if t.get(name) != r:
                die(f"{name} is at {t.get(name)}")
    shutil.rmtree(OUT, ignore_errors=True)
    for d in ("new", "old"):
        (OUT / d).mkdir(parents=True)
    size = IMG.stat().st_size
    run("cp", "-c", IMG, OUT / "new/system")
    cut(B0, SUPER * S + MB, size, OUT / "old/system")
    old = head_at(B0, SUPER * S, MB)
    new, vendor = super_head(old, size)
    (OUT / "old/super-table").write_bytes(old); (OUT / "new/super-table").write_bytes(new)
    cut(B4, VBMETA * S, 16 * S, OUT / "old/vbmeta")
    run("python3", "-I", F / "src/avb/avbtool.py", "make_vbmeta_image", "--flags", "2", "--padding_size", "4096", "--output", OUT / "new/vbmeta")
    v = (OUT / "new/vbmeta").read_bytes(); (OUT / "new/vbmeta").write_bytes(v.ljust(16 * S, b"\0"))
    fresh_metadata(OUT / "new/metadata"); shutil.copy(OUT / "new/metadata", OUT / "old/metadata")
    for d in ("new", "old"):
        (OUT / d / "userdata-start").write_bytes(b"\0" * WIPE)
    ranges = [("system", 0, SUPER + MB // S), ("super-table", 0, SUPER), ("vbmeta", 4, VBMETA), ("metadata", 0, METADATA), ("userdata-start", 0, USERDATA)]
    m = {"vendor": vendor, "build": run(E2 / "debugfs", "-R", "cat /system/etc/go103-build", IMG).strip(), "ranges": []}
    for name, lun, sector in ranges:
        n = (OUT / "new" / name).stat().st_size
        if n % S or n != (OUT / "old" / name).stat().st_size:
            die(f"size of {name}")
        m["ranges"].append({"name": name, "lun": lun, "sector": sector, "sectors": n // S, "new": sha(OUT / "new" / name), "old": sha(OUT / "old" / name)})
    (OUT / "manifest.json").write_text(json.dumps(m, indent=1))
    print(json.dumps(m, indent=1))


def head_at(path, off, n):
    with open(path, "rb") as f:
        f.seek(off); return f.read(n)


def manifest():
    m = json.loads((OUT / "manifest.json").read_text())
    for r in m["ranges"]:
        for d in ("new", "old"):
            if sha(OUT / d / r["name"]) != r[d]:
                die(f"{d}/{r['name']} changed since the build")
    return m


def check():
    m = manifest()
    with tempfile.TemporaryDirectory(dir=F / "out") as t:
        t = Path(t); c = {0: t / "lun0", 4: t / "lun4"}
        run("cp", "-c", B0, c[0]); run("cp", "-c", B4, c[4])
        for x in c.values():
            x.chmod(0o600)   # the backup is read-only, and so is its copy
        with open(c[0], "r+b") as f:
            f.truncate(USERDATA * S + WIPE)
        for side in ("new", "old"):
            for r in m["ranges"]:
                with open(OUT / side / r["name"], "rb") as i, open(c[r["lun"]], "r+b") as o:
                    o.seek(r["sector"] * S); shutil.copyfileobj(i, o, 1 << 24)
            # every byte outside the ranges is still the backup's
            for lun, b, end in ((0, B0, USERDATA * S), (4, B4, B4.stat().st_size)):
                at = 0
                for a, z in sorted((r["sector"] * S, (r["sector"] + r["sectors"]) * S) for r in m["ranges"] if r["lun"] == lun) + [(end, end)]:
                    a = min(a, end)
                    if a > at and sha(b, at, a - at) != sha(c[lun], at, a - at):
                        die(f"LUN {lun}: bytes {at}..{a} changed")
                    at = max(at, z)
            rep = lp.parse_and_validate(head_at(c[0], SUPER * S, MB), super_size=SUPER_SIZE)
            if not rep.ok:
                die("; ".join(rep.errors))
            for part in ("system_a", "vendor_a"):
                with open(t / part, "wb") as o:
                    for off, n in lp.extents_of(rep, 0, part):
                        with open(c[0], "rb") as f:
                            f.seek(SUPER * S + off)
                            while n:
                                x = f.read(min(1 << 24, n)); o.write(x); n -= len(x)
                run(E2 / "e2fsck", "-fn", t / part)
            stock = F / "stock"
            if head_at(t / "vendor_a", 0, (stock / "vendor_a.img").stat().st_size) != (stock / "vendor_a.img").read_bytes():
                die("vendor_a differs from stock")
            want = IMG if side == "new" else stock / "system_a.img"
            n = want.stat().st_size
            if sha(t / "system_a", 0, n) != sha(want):
                die(f"{side}: system_a differs from {want.name}")
            print(f"{side}: system_a = {want.name}, vendor_a = stock, all other bytes = backup, partitions {[p['name'] for p in rep.slots[0]['table']['partitions']]}")
    print("REHEARSAL PASSED")


# ---- the tablet ----
def edl(*a, ok=None):
    cmd = [str(F / "venv/bin/python"), "edl.py", *map(str, a), f"--loader={F / 'loader/x/sm6225.bin'}"] + ([] if a[0] == "reset" else ["--memory=ufs"])
    r = subprocess.run(cmd, cwd=F / "edl", capture_output=True, text=True, stdin=subprocess.DEVNULL, env={**os.environ, "PYTHONWARNINGS": "ignore"})
    with open(F / "logs/install.txt", "a") as f:
        f.write(f"\n== {time.strftime('%F %T')} {' '.join(map(str, a))} rc={r.returncode}\n{r.stdout[-3000:]}{r.stderr[-2000:]}")
    return r


def marked(sector):
    """misc's first sector with the message that sends the bootloader to recovery's fastboot: an interrupted write lands there, not in half a system"""
    return b"boot-fastboot".ljust(32, b"\0") + b"\0" * 32 + b"recovery\n--fastboot\n".ljust(768, b"\0") + sector[832:]


def interrupted(misc):
    """our marker, as we wrote it or as recovery writes it back when it has read it (command boot-recovery, its own status)"""
    return misc[:32].rstrip(b"\0") in (b"boot-fastboot", b"boot-recovery") and misc[64:832] == marked(misc)[64:832]


def to_edl():
    r = subprocess.run(["adb", "shell", "getprop ro.product.vendor.model"], capture_output=True, text=True, stdin=subprocess.DEVNULL)
    if r.returncode or r.stdout.strip() != "Go103":
        die("the device on adb is not a Go 10.3, or there is more than one")
    r = subprocess.run(["adb", "shell", "dumpsys battery"], capture_output=True, text=True, stdin=subprocess.DEVNULL)
    level = [int(l.split(":")[1]) for l in r.stdout.splitlines() if l.strip().startswith("level:")]
    if r.returncode or len(level) != 1:
        die("cannot read the battery over adb")
    if level[0] < 50:
        die(f"battery at {level[0]} %: charge to 50 % first")
    CHARGED.write_text(f"{level[0]}\n")
    run("adb", "reboot", "edl")
    print(f"battery {level[0]} %, restarting into EDL")


def put(name, lun, sector, sectors, f, want, x):
    """write until it reads back right, at most twice; a range that is right already is left alone"""
    for go in range(3):
        if sha(read(lun, sector, sectors, x)) == want:
            print(f"{name}: verified", flush=True)
            return
        if go < 2:
            print(f"writing {name} ({sectors * S / MB:.1f} MiB)", flush=True)
            edl("ws", sector, f, f"--lun={lun}")
    die(f"{name} does not read back right after two writes. The tablet stays in EDL: do not restart it")


def read(lun, sector, n, dst):
    for _ in range(2):
        Path(dst).unlink(missing_ok=True)
        r = edl("rs", sector, n, dst, f"--lun={lun}")
        if r.returncode == 0 and Path(dst).is_file() and Path(dst).stat().st_size == n * S:
            return dst
    die(f"cannot read LUN {lun} {sector}+{n}. The tablet stays in EDL")


def prop(img, key):
    for l in run(E2 / "debugfs", "-R", "cat /system/build.prop", img).splitlines():
        if l.startswith(key + "="):
            return l.split("=", 1)[1].strip()
    die(f"{img}: no {key}")


def updatable(img, m):
    """An image for `update`: a whole one, of the installed size, with a patch level no older than what this tablet ran (an older one can lock its data for good)"""
    img = Path(img); side = img.with_suffix(".sha256"); size = next(r["sectors"] for r in m["ranges"] if r["name"] == "system") * S
    if not img.is_file() or not side.is_file():
        die(f"no {img} with its .sha256")
    h = sha(img)
    if side.read_text().split()[0] != h or img.stat().st_size != size:
        die("the image is damaged or not of the installed size")
    level, ran = prop(img, "ro.build.version.security_patch"), LEVEL.read_text().strip()
    if level < ran:
        die(f"security patch {level} is older than {ran}: the tablet's data could become unreadable")
    return img, h, level


def write(side, update=None, blind=False):
    m = manifest()
    if update:
        img, want, level = updatable(update, m)
        if HALF.is_file() and HALF.read_text().strip() not in ("update", "verified"):
            die(f"the last {HALF.read_text().strip()} stopped half way, and an update cannot finish it: run install or restore again (both erase the data); nothing written")
    elif side == "new":
        level = prop(OUT / "new/system", "ro.build.version.security_patch")
    with tempfile.TemporaryDirectory(dir=F / "out") as t:
        t = Path(t); x = t / "r"
        print("checking that this is the backed-up tablet (reading only)")
        for lun, b in ((0, B0), (4, B4)):
            if sha(read(lun, 0, 6, x)) != sha(b, 0, 6 * S):
                die(f"partition table of LUN {lun} differs from the backup; nothing written")
        t4 = gpt(head(B4, 64 * S))
        for name in ("boot_a", "dtbo_a"):
            a, z = t4[name]
            if sha(read(4, a, z - a + 1, x)) != sha(B4, a * S, (z - a + 1) * S):
                die(f"{name} differs from the backup; nothing written")
        for off, n in m["vendor"]:
            a = SUPER + off // S
            if off % S or n % S or sha(read(0, a, n // S, x)) != sha(B0, a * S, n):
                die("vendor_a differs from the backup; nothing written")
        if update:   # metadata and userdata are neither read nor written: the keys to the owner's data are there
            for r in m["ranges"]:
                if r["name"] in ("super-table", "vbmeta") and sha(read(r["lun"], r["sector"], r["sectors"], x)) != r["new"]:
                    die(f"{r['name']} is not the installed one: this tablet cannot be updated; nothing written")
        misc = read(0, MISC, 1, x).read_bytes()
        clean = b"\0" * 832 + misc[832:]
        if misc != clean and not interrupted(misc):
            die("misc holds an unknown message; nothing written")
        # an interrupted write goes on whatever the battery says: half a system is worse
        if misc == clean and not blind and not (HALF.is_file() and HALF.read_text().strip() != "verified") and not (CHARGED.is_file() and time.time() - CHARGED.stat().st_mtime < 1800):
            die("the battery was not checked in the last half hour: enter EDL with `install.py edl`. Only for a tablet that no longer starts: charge it for some hours, then add --battery-unknown; nothing written")
        (t / "clean").write_bytes(clean); (t / "marked").write_bytes(marked(clean))
        put("marker", 0, MISC, 1, t / "marked", sha(t / "marked"), x)
        HALF.write_text("update\n" if update else "install\n" if side == "new" else "restore\n")   # from here on the system may be half written
        for r in [r for r in m["ranges"] if not update or r["name"] == "system"]:
            put(r["name"], r["lun"], r["sector"], r["sectors"], img if update else OUT / side / r["name"], want if update else r[side], x)
        for lun, b in ((0, B0), (4, B4)):
            if sha(read(lun, 0, 6, x)) != sha(b, 0, 6 * S):
                die("a partition table changed. The tablet stays in EDL")
        if side == "new":
            LEVEL.write_text(level + "\n")
        HALF.write_text("verified\n")
        put("marker removed", 0, MISC, 1, t / "clean", sha(t / "clean"), x)
        HALF.unlink(); CHARGED.unlink(missing_ok=True)
    if edl("reset").returncode:
        print("ALL WRITTEN AND VERIFIED, but the restart failed: hold the power button until the tablet starts")
    else:
        print("ALL WRITTEN AND VERIFIED, restarting")


if __name__ == "__main__":
    a = sys.argv[1:]
    blind = a[-1:] == ["--battery-unknown"]
    if blind and a[0] in ("install", "restore", "update"):
        a.pop()
    if a == ["build"]:
        build()
    elif a == ["check"]:
        check()
    elif a == ["edl"]:
        to_edl()
    elif len(a) == 2 and a[0] in ("install", "restore") and a[1] == "--yes-erase-this-tablet":
        write("new" if a[0] == "install" else "old", blind=blind)
    elif len(a) == 3 and a[0] == "update" and a[2] == "--yes-replace-the-system":
        write("new", update=a[1], blind=blind)
    else:
        sys.exit(__doc__)
