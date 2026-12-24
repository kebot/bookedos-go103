#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Build the Go 10.3 one-shot trial image: base + safety + adb + logs (docs/port-go103/02, I3-I14a). The display engine starts with Android; --apps adds BookedOS apps.

Every edit is offline, on a copy, and read back. The result ends in a new AVB hashtree footer (I5b).
"""
import argparse, hashlib, re, shutil, struct, subprocess, tempfile, time, zipfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
E2 = Path("/opt/homebrew/opt/e2fsprogs/sbin")
BASE_SIZE = 3122057216
INIT = "/system/etc/init"
REMOVE_TREES = (  # settings for other phones; at each start it hands the panel driver separate layers, which crashes the kernel
    "/system/priv-app/TrebleApp",
    # Google (I3)
    "/system/product/priv-app/Phonesky", "/system/product/priv-app/GooglePartnerSetup", "/system/system_ext/priv-app/GoogleServicesFramework")
REMOVE = (
    "/system/product/apex/com.google.android.gmssystem.prodvic.apex",
    # root scripts and tools of the base that write to super, misc, vbmeta or the partition table (I6, I7)
    "/system/bin/phh-ota", "/system/bin/phh-remotectl.sh", "/system/bin/twrp.sh", "/system/bin/phh-securize.sh", "/system/bin/phh-on-data.sh",
    "/system/bin/phh-prop-handler.sh", "/system/bin/power-mode-monitor.sh", "/system/bin/vndk-detect", "/system/bin/lptools", "/system/bin/remount",
    "/system/bin/enable-verity", "/system/bin/disable-verity", "/system/bin/set-verity-state", "/system/bin/bootctl", "/system/bin/misctrl",
    "/system/bin/snapshotctl", "/system/bin/uncrypt", "/system/bin/clean_scratch_files",
    *(f"{INIT}/{n}.rc" for n in ("phh-ota", "phh-remotectl", "twrp", "update_engine", "update_verifier", "misctrl", "kcmdlinectrl", "uncrypt",
                                 "clean_scratch_files", "8849-proinfo")))
SELFCHECK = b"""
# the installed system confirms its own starts
service go103-selfcheck /system/bin/sh /system/bin/go103-selfcheck.sh
    user root
    group root
    seclabel u:r:su:s0
    disabled
    oneshot

on property:sys.boot_completed=1
    start go103-selfcheck
"""
PROPS = """
# --- Go 10.3 trial ---
ro.debuggable=1
ro.adb.secure=1
persist.sys.usb.config=adb
persist.vendor.usb.config=adb
persist.sys.disable_rescue=true
persist.sys.vndk=30
ro.control_privapp_permissions=log
ro.surface_flinger.use_color_management=false
ro.surface_flinger.primary_display_orientation=ORIENTATION_270
ro.sf.lcd_density=300
vendor.display.disable_partial_split=1
qemu.hw.mainkeys=0
persist.traced.enable=0
ro.config.wallpaper=/system/etc/go103-wallpaper.png
"""


def run(*a, **k):
    r = subprocess.run([str(x) for x in a], capture_output=True, text=True, stdin=subprocess.DEVNULL, **k)
    if r.returncode:
        raise SystemExit(f"{Path(str(a[0])).name} failed ({r.returncode}): {r.stdout[-1500:]}{r.stderr[-1500:]}")
    return r.stdout


def dbg(img, cmd, binary=False):
    r = subprocess.run([str(E2 / "debugfs"), "-R", cmd, str(img)], capture_output=True, stdin=subprocess.DEVNULL, check=True)
    return r.stdout if binary else r.stdout.decode("utf-8", "replace")


def exists(img, p):
    return "Inode:" in dbg(img, f"stat {p}")


def cat(img, p):
    if not exists(img, p):
        raise SystemExit(f"missing in base: {p}")
    return dbg(img, f"cat {p}", True)


def label(img, p):
    m = re.search(r'security\.selinux \(\d+\) = "u:object_r:(\w+):s0', dbg(img, f"ea_list {p}"))
    if not m:
        raise SystemExit(f"no label on {p}")
    return m[1]


def tree(img, p):
    """files first, then folders, deepest first"""
    files, dirs = [], []
    for ino, mode, name in re.findall(r"^/(\d+)/(\d+)/[^/]*/[^/]*/([^/]+)/", dbg(img, f"ls -p {p}"), re.M):
        if name in (".", ".."):
            continue
        if mode.startswith("04"):
            f, d = tree(img, f"{p}/{name}")
            files += f; dirs += d
        else:
            files.append(f"{p}/{name}")
    return files, dirs + [p]


def edl(text, name):
    """Every restart after a failure goes to EDL (N11): never to fastboot, never round and round."""
    out, n = [], 0
    for line in text.splitlines(keepends=True):
        m = re.match(r"(\s+)reboot_on_failure\s+\S+\s*$", line)
        c = re.match(r"(\s+)critical\b(.*)$", line)
        if m:
            line, n = f"{m[1]}reboot_on_failure reboot,edl\n", n + 1
        elif c:
            args = [x for x in c[2].split() if not x.startswith("target=")]
            line, n = " ".join([f"{c[1]}critical", *args, "target=edl"]) + "\n", n + 1
        out.append(line)
    return "".join(out), n


def once(text, old, new, what):
    if text.count(old) != 1:
        raise SystemExit(f"{what}: expected one match, found {text.count(old)}")
    return text.replace(old, new)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    for n in ("base", "virt-apex", "guard", "engine", "matrix5", "stock-system", "adb-key", "avbtool", "key", "out"):
        p.add_argument("--" + n, type=Path, required=True)
    p.add_argument("--apps", type=Path, nargs="*", default=[], help="APKs, each into /system/product/app/<file name>")
    p.add_argument("--install", action="store_true", help="the permanent system: it confirms its own starts (go103-selfcheck.sh)")
    a = p.parse_args()
    for f in (a.base, a.virt_apex, a.guard, a.engine, a.matrix5, a.stock_system, a.adb_key, a.avbtool, a.key, *a.apps):
        if not f.is_file():
            raise SystemExit(f"missing: {f}")
    if a.base.stat().st_size != BASE_SIZE:
        raise SystemExit("not the pinned base image")
    build = time.strftime(f"go103-{'install' if a.install else 'trial'}-%Y%m%d-%H%M%S")
    with tempfile.TemporaryDirectory(dir=a.out.parent) as t:
        t = Path(t)
        img = t / "system.img"
        run("cp", "-c", a.base, img)
        run("python3", "-I", a.avbtool, "erase_footer", "--image", img)
        put = {}     # path -> (bytes, mode, label)

        # restart targets
        total = 0
        for d in (INIT, f"{INIT}/hw", "/system/system_ext/etc/init", "/system/product/etc/init"):
            for name in re.findall(r"^/\d+/10\d+/[^/]*/[^/]*/([^/]+\.rc)/", dbg(img, f"ls -p {d}"), re.M):
                path = f"{d}/{name}"
                if path in REMOVE:
                    continue
                old = cat(img, path).decode()
                new, n = edl(old, path)
                total += n
                if path == f"{INIT}/hw/init.rc":
                    new = once(new, "    exec_start apexd-bootstrap\n", "    exec u:r:phhsu_daemon:s0 root -- /system/bin/go103-trialguard start\n"
                               "    start go103-watch\n    exec_start apexd-bootstrap\n", path)
                if new != old:
                    put[path] = (new.encode(), "0644", label(img, path))
        if total < 14:
            raise SystemExit(f"only {total} restart targets found")

        for src, path, mode, lab in (
                ("rw-system.sh", "/system/bin/rw-system.sh", "0755", "phhsu_exec"), ("phh-on-boot.sh", "/system/bin/phh-on-boot.sh", "0755", "phhsu_exec"),
                ("go103-onepicture.sh", "/system/bin/go103-onepicture.sh", "0755", "system_file"),
                ("go103-look.sh", "/system/bin/go103-look.sh", "0755", "system_file"), ("go103-steps.sh", "/system/bin/go103-steps.sh", "0755", "system_file"),
                ("vndk.rc", f"{INIT}/vndk.rc", "0644", "system_file"), ("go103.rc", f"{INIT}/go103.rc", "0644", "system_file")):
            put[path] = ((HERE / "files" / src).read_bytes(), mode, lab)
        if a.install:
            d, m, l = put[f"{INIT}/go103.rc"]
            put[f"{INIT}/go103.rc"] = (d + SELFCHECK, m, l)
            put["/system/bin/go103-selfcheck.sh"] = ((HERE / "files/go103-selfcheck.sh").read_bytes(), "0755", "system_file")
        if b"sys.boot_from_charger_mode" not in a.guard.read_bytes():
            sys.exit(f"{a.guard}: an old guard, it takes charging for a failed start: build trialguard.c again")
        put["/system/bin/go103-trialguard"] = (a.guard.read_bytes(), "0755", "system_file")
        put["/system/bin/epdbridge"] = (a.engine.read_bytes(), "0755", "system_file")
        put["/system/etc/epdbridge.device"] = (b"go103\n", "0644", "system_file")
        art = HERE.parent.parent / "apps/epdsettings/app/src/main/res/raw/screen_off.png"
        gray = subprocess.run(["magick", str(art), "-background", "white", "-alpha", "remove", "-colorspace", "Gray", "-resize", "1860x2480^", "-gravity", "center",
                               "-extent", "1860x2480", "-rotate", "270", "-depth", "8", "gray:-"], check=True, capture_output=True).stdout
        if len(gray) != 2480 * 1860:
            raise SystemExit("sleep picture: wrong size")
        put["/system/product/overlay/BooxOsLauncherOverlay.apk"] = ((HERE.parent.parent / "overlays/booxos-launcher-go103/build/BooxOsLauncherOverlay.apk").read_bytes(), "0644", "system_file")   # tools/a17-overlay-build.sh booxos-launcher-go103
        # Settings in black and white: in the image but off, go103-steps.sh switches it on; `cmd overlay disable com.bookedos.overlay.settings` takes it back
        put["/system/product/overlay/BooxOsSettingsOverlay.apk"] = ((HERE.parent.parent / "overlays/booxos-settings/build/BooxOsSettingsOverlay.apk").read_bytes(), "0644", "system_file")   # tools/a17-overlay-build.sh booxos-settings
        put["/system/etc/go103-sleep.gray"] = (gray, "0644", "system_file")   # turned as the panel is; the engine draws it at screen off
        white = subprocess.run(["magick", "-size", "2480x2480", "xc:white", "png:-"], check=True, capture_output=True).stdout
        put["/system/etc/go103-wallpaper.png"] = (white, "0644", "system_file")   # ro.config.wallpaper
        put["/system/etc/go103-build"] = ((build + "\n").encode(), "0644", "system_file")
        put["/system/apex/com.android.virt.apex"] = (a.virt_apex.read_bytes(), "0644", label(img, "/system/apex/com.android.virt.apex"))

        # properties: later files win, and product is the last one init reads
        bp = cat(img, "/system/build.prop").decode()
        put["/system/build.prop"] = (once(bp, "\nro.debuggable=0\n", "\nro.debuggable=1\n", "build.prop").encode(), "0600", "system_file")
        put["/system/product/etc/build.prop"] = (cat(img, "/system/product/etc/build.prop") + PROPS.encode(), "0600", label(img, "/system/product/etc/build.prop"))
        key = a.adb_key.read_bytes()
        if not re.fullmatch(rb"[A-Za-z0-9+/=]+( \S+)?\s*", key):
            raise SystemExit("not an adb public key")
        put["/system/product/etc/security/adb_keys"] = (key.split()[0] + b" owner\n", "0644", "adb_keys_file")

        # vendor fit (I9), stock input and waveform files (I11)
        ue = cat(img, "/system/etc/ueventd.rc").decode()
        put["/system/etc/ueventd.rc"] = (once(ue, "import /vendor/etc/ueventd.rc\n", "import /vendor/ueventd.rc\nimport /vendor/etc/ueventd.rc\n", "ueventd").encode(),
                                         "0644", "system_file")
        put["/system/etc/vintf/compatibility_matrix.5.xml"] = (a.matrix5.read_bytes(), "0644", "system_file")
        for f in ("cyttsp5_mt.idc", "onyx_emp_Wacom_I2C_Digitizer.idc"):
            put[f"/system/usr/idc/{f}"] = (cat(a.stock_system, f"/system/usr/idc/{f}"), "0644", "system_file")
        put["/waveform/eink_waveform.wbf"] = (cat(a.stock_system, "/waveform/eink_waveform.wbf"), "0644", "rootfs")
        dirs = {"/waveform": "rootfs", "/system/product/etc/security": "system_file"}
        for apk in a.apps:
            d = f"/system/product/app/BookedOS-{apk.stem}"
            with zipfile.ZipFile(apk) as z:   # an app in the image runs its libraries from inside the APK: they must be stored, not packed
                bad = [i.filename for i in z.infolist() if i.filename.startswith("lib/") and i.compress_type != zipfile.ZIP_STORED]
            if bad:
                raise SystemExit(f"{apk.name}: packed libraries: {bad[:3]}")
            dirs[d] = "system_file"
            put[f"{d}/{apk.name}"] = (apk.read_bytes(), "0644", "system_file")
        links = {"/firmware": "/vendor/firmware_mnt", "/dsp": "/vendor/dsp"}

        cmds, gone = [], []
        for r in REMOVE_TREES:
            files, ds = tree(img, r)
            if not files:
                raise SystemExit(f"nothing at {r}")
            cmds += [f"rm {f}" for f in files] + [f"rmdir {d}" for d in ds]
            gone.append(r)
        for r in REMOVE:
            if exists(img, r):
                cmds.append(f"rm {r}"); gone.append(r)
            else:
                print("note: not in base:", r)

        def lab(name):
            f = t / f"l_{name}"
            f.write_bytes(f"u:object_r:{name}:s0\0".encode())
            return f.name
        for d, l in dirs.items():
            if not exists(img, d):
                cmds += [f"mkdir {d}", f"set_inode_field {d} mode 040755", f"ea_set -f {lab(l)} {d} security.selinux"]
        for l, target in links.items():
            if exists(img, l):
                raise SystemExit(f"already there: {l}")
            cmds += [f"symlink {l} {target}", f"ea_set -f {lab('rootfs')} {l} security.selinux"]
        for i, (path, (data, mode, l)) in enumerate(put.items()):
            (t / f"f{i}").write_bytes(data)
            if exists(img, path):
                cmds.append(f"rm {path}")
            gid = 2000 if path.startswith("/system/bin/") else 0
            cmds += [f"write f{i} {path}", f"set_inode_field {path} mode 0100{mode[1:]}", f"set_inode_field {path} uid 0",
                     f"set_inode_field {path} gid {gid}", f"ea_set -f {lab(l)} {path} security.selinux"]
        (t / "cmds").write_text("\n".join(cmds) + "\n")
        run(E2 / "debugfs", "-w", "-f", "cmds", img.name, cwd=t)

        # read everything back
        for path, (data, mode, l) in put.items():
            st = dbg(img, f"stat {path}")
            if cat(img, path) != data or label(img, path) != l or not re.search(rf"Type: regular\s+Mode:\s+{mode}\b", st):
                raise SystemExit(f"read-back failed: {path}")
        for g in gone:
            if exists(img, g):
                raise SystemExit(f"still there: {g}")
        for l, target in links.items():
            if f'Fast link dest: "{target}"' not in dbg(img, f"stat {l}"):
                raise SystemExit(f"bad link {l}")
        run(E2 / "e2fsck", "-fn", img)

        run("python3", "-I", a.avbtool, "add_hashtree_footer", "--image", img, "--partition_size", BASE_SIZE, "--partition_name", "system",
            "--do_not_generate_fec", "--hash_algorithm", "sha256", "--algorithm", "SHA256_RSA4096", "--key", a.key)
        run("python3", "-I", a.avbtool, "verify_image", "--image", img, "--key", a.key)
        h = hashlib.sha256()
        with img.open("rb") as f:
            while b := f.read(1 << 24):
                h.update(b)
        img.replace(a.out)
    a.out.with_suffix(".sha256").write_text(f"{h.hexdigest()}  {a.out.name}\n")
    print(f"{build}: {total} restart targets to EDL, {len(put)} files written, {len(gone)} removed\n{h.hexdigest()}  {a.out}")


main()
