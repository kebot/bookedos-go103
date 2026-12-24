#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Rebuild com.android.virt.apex for the Go 10.3: ext4 instead of EROFS (its 4.19 kernel has no EROFS), without virtual machines.

The Java libraries, their JNI libraries and the metadata stay: the zygote loads framework-virtualization.jar at start.
The programs, the guest system and the two apps go: this kernel has no KVM. A new local key signs payload and container.
"""
import argparse, os, re, shutil, subprocess, tempfile, zipfile
from pathlib import Path

E2 = Path("/opt/homebrew/opt/e2fsprogs/sbin")
DROP = ("bin", "etc/fs", "priv-app", "app/EmptyPayloadApp*", "etc/vintf", "etc/sysconfig", "etc/*.rc", "etc/*.img", "etc/*.bin",
        "etc/microdroid.json", "lib64/MicrodroidExitNativeLib.so")
KEEP = ("javalib/framework-virtualization.jar", "javalib/service-virtualization.jar", "etc/classpaths/bootclasspath.pb",
        "etc/classpaths/systemserverclasspath.pb", "lib64/libvirtualmachine_jni.so", "apex_manifest.pb")


def run(*a, **k):
    r = subprocess.run([str(x) for x in a], capture_output=True, text=True, **k)
    if r.returncode:
        raise SystemExit(f"{Path(str(a[0])).name} failed ({r.returncode}):\n{r.stdout[-1500:]}{r.stderr[-1500:]}")
    return r.stdout


def main():
    p = argparse.ArgumentParser()
    for n in ("apex", "fsck_erofs", "avbtool", "build_tools", "keys", "out"):
        p.add_argument("--" + n.replace("_", "-"), type=Path, required=True)
    a = p.parse_args()
    a.keys.mkdir(mode=0o700, parents=True, exist_ok=True)
    pem, p8, crt = a.keys / "apex.pem", a.keys / "apex.pk8", a.keys / "apex.crt"
    if not pem.exists():
        run("openssl", "genrsa", "-out", pem, "4096")
        run("openssl", "req", "-new", "-x509", "-key", pem, "-days", "10000", "-subj", "/CN=go103 local", "-out", crt)
        run("openssl", "pkcs8", "-topk8", "-nocrypt", "-outform", "DER", "-in", pem, "-out", p8)
        os.chmod(pem, 0o600), os.chmod(p8, 0o600)
    with tempfile.TemporaryDirectory(dir=a.out.parent) as t:
        t = Path(t)
        with zipfile.ZipFile(a.apex) as z:
            z.extractall(t / "zip", [n for n in z.namelist() if not n.startswith("META-INF/")])
        run(a.fsck_erofs, f"--extract={t}/fs", "--no-preserve", t / "zip/apex_payload.img")
        root = t / "fs"
        for g in DROP:
            for f in root.glob(g):
                shutil.rmtree(f) if f.is_dir() and not f.is_symlink() else f.unlink()
        for f in KEEP:
            if not (root / f).is_file():
                raise SystemExit(f"missing after trimming: {f}")
        img = t / "zip/apex_payload.img"
        img.unlink()
        size = sum((f.stat().st_size + 4095) // 4096 for f in root.rglob("*") if f.is_file() and not f.is_symlink())
        run(E2 / "mke2fs", "-q", "-t", "ext4", "-b", "4096", "-I", "256", "-N", "256", "-m", "0", "-O",
            "none,ext_attr,dir_index,filetype,extent,sparse_super,large_file,huge_file,uninit_bg,dir_nlink,extra_isize",
            "-d", root, img, str(size + 256))
        cmds = []
        for f in [root, *sorted(root.rglob("*"))]:
            rel = "/" + str(f.relative_to(root)) if f != root else "/"
            link = f.is_symlink()
            d = f.is_dir() and not link
            lab = "system_lib_file" if rel.startswith("/lib") else "system_file"
            (t / lab).write_bytes(f"u:object_r:{lab}:s0\0".encode())
            top = rel == "/" or not d
            cmds += [f"set_inode_field {rel} uid {1000 if top else 0}", f"set_inode_field {rel} gid {1000 if top else 2000}",
                     f"set_inode_field {rel} mode {'0120777' if link else '040755' if d else '0100644'}", f"ea_set -f {t / lab} {rel} security.selinux"]
        (t / "c").write_text("\n".join(cmds) + "\n")
        run(E2 / "debugfs", "-w", "-f", t / "c", img)
        run(E2 / "e2fsck", "-fn", img)
        n = img.stat().st_size
        run("python3", "-I", a.avbtool, "add_hashtree_footer", "--image", img, "--partition_size", (n // 4096 + 400) * 4096,
            "--partition_name", "", "--do_not_generate_fec", "--hash_algorithm", "sha256", "--algorithm", "SHA256_RSA4096", "--key", pem,
            "--prop", "apex.key:com.android.virt")
        run("python3", "-I", a.avbtool, "extract_public_key", "--key", pem, "--output", t / "zip/apex_pubkey")
        run("python3", "-I", a.avbtool, "verify_image", "--image", img, "--key", pem)
        with zipfile.ZipFile(t / "u.apex", "w", zipfile.ZIP_STORED) as z:
            for f in sorted((t / "zip").rglob("*")):
                if f.is_file():
                    z.write(f, f.relative_to(t / "zip"))
        run(a.build_tools / "zipalign", "-f", "4096", t / "u.apex", t / "a.apex")
        run(a.build_tools / "apksigner", "sign", "--key", p8, "--cert", crt, "--min-sdk-version", "30", "--alignment-preserved", "true", "--out", a.out, t / "a.apex")
        run(a.build_tools / "zipalign", "-c", "4096", a.out)
        run(a.build_tools / "apksigner", "verify", "--min-sdk-version", "30", a.out)
    with zipfile.ZipFile(a.out) as z, z.open("apex_payload.img") as f:
        assert f.read(1082)[1080:] == b"\x53\xef"
    print(a.out, a.out.stat().st_size)


main()
