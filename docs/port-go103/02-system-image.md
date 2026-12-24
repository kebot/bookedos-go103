# 02 System image

Reviewed 2026-12-24; what the review changed is in [07](07-review-log.md).

## Base choice
| | A: `eyzner` LineageOS 24 GSI, EXT4, 2026-12-10 | B: LineageOS 24 `tangorpro` from source, `armv8-a` | C: BookedOS 1.1.11 |
|---|---|---|---|
| Runs on Armv8.0 | core binaries clean [I]; **never shown to boot on SM6225** [?] | works on Go Color 7 [F] | **no** [I] |
| Kernel 4.19 fixes | mostly built in: BPF loader, memevents, cgroup2 retry, ion label [I] | must be added: tethering with Armv8.0 crypto libraries, `netbpfload`, memevents, ring buffer [F] | Go 7's own set |
| VNDK 30, policy 30.0 | included | add | included |
| VINTF level 5 | **missing** | missing | present |
| EROFS APEXes (this kernel cannot mount them) | **two**: `com.android.virt`, Google `gmssystem` | virt [F] | none |
| Size | 2977 MiB; 32 MiB and **352 inodes** free | 2.1-2.7 GiB [?] | 2700 MiB |
| Cost | download | x86-64 Linux host, several hundred GB | |
| Licence | none stated: private use only | open | open |

**A for first boot, B for anything shared. Keep two separate fix lists. Never run `patch-aosp17.py` on A:** it stops on purpose, and its
`netbpfload.rc` header alone would make every program that loads `libmemevents` abort.
Do not binary-patch C.

## Super layout (single slot)
Cap 4092 MiB: `vendor_a` 479 + `system_a` grown to about 3400 = 3879, plus small empty 4096-byte-block ext4 `product_a` and `system_ext_a`.
Their content lives inside `system` (links and `skip_mount.cfg` verified). No `odm`, no `system_x`.

## Before first boot (base A)
| ID | Do | Done when |
|---|---|---|
| I1 | CPU check of the remaining suspects: `libjxl.so`, `libinputflinger.so`, `libwebviewchromium.so`, virt payload, 32-bit code, dot product. `wpa_supplicant_mainline` **would crash**: make sure only the vendor's supplicant can start | Each guarded, removed, or replaced |
| I2 | On stock, run `/system/bin/bootstrap/linker64` + `toybox` from `/data/local/tmp`. Cheap, but says nothing about other programs | Exit 0 |
| I3 | Remove Google: `gmssystem` APEX, Phonesky, GoogleServicesFramework, GooglePartnerSetup (about 240 MiB) | No Google package; D4 "no" is true |
| I4 (done for the trial) | Replace `com.android.virt.apex` by a no-VM ext4 version made from A's own files, **keeping `framework-virtualization.jar`** (zygote needs it). Decide APEX signing first: payload and container signature, manifest and key must agree | Signatures verify; no EROFS payload in any APEX |
| I5 | Remove the AVB footer, then grow the file system to about 3400 MiB offline with more inodes | `e2fsck` clean; ≥ 8,000 free inodes |
| I5b (built, not started) | **Trial variant for DSU:** not grown beyond need, all edits done, then a new footer with `avbtool add_hashtree_footer` and a throwaway key. Without a valid footer stock falls back to its own hashtree or refuses the image. The install variant has no footer | `avbtool` verifies the file; trial starts |
| I6 | **Stop the base changing itself:** delete `rw-system.sh` lines 330-344 (remounts and resizes the system each boot) | Hash of `system_a` equal after 3 boots |
| I7 | Reduce the phh scripts to what this tablet needs (`/mnt/phh`, `/persist` bind, bootdevice link). **Must be done before C5:** `phh-ota` edits `super` at each boot, and `update_engine` enables itself; delete the `phh-ota` binary, disable `update_engine` and `update_verifier`. Set `persist.sys.disable_rescue=true` (a rescue request in `misc` could make stock recovery wipe `/data`) [?]. Remove `phh-ota.rc`, `phh-remotectl.rc`, `twrp.rc`, and "Clear looping services" in `phh-on-boot.sh` (stops anything mid-restart, such as the display engine). Check the `/vendor/etc/audio` condition | Every root script at boot read and listed kept / removed, with reasons (`00-fix-metadata.sh` read: acts only if `/metadata` is not mounted) |
| I8 | No `resetprop` at boot: remove `resetprop_phh` calls (`rw-system.sh` 1038, 1137, 1164, prop handler) and leave out `booxboot.sh` ([BookedOS #16](https://github.com/bookedos/bookedos-go7/issues/16)). Put values in `/system/product/etc/build.prop`, which loads after the vendor's: `ro.control_privapp_permissions=log`, colour management off, density (U1), `ro.surface_flinger.primary_display_orientation=ORIENTATION_270`, `vendor.display.disable_partial_split=1`, `qemu.hw.mainkeys=0`. Trial variant only: `ro.debuggable=1` so `adb root` works | `getprop` right on the tablet, stable over 3 boots |
| I9 | Vendor fit: add `compatibility_matrix.5.xml` from C with `PM_AUTOSLEEP=y` (this kernel has `y` [M]); `import /vendor/ueventd.rc`; `/firmware` and `/dsp` links; `/waveform` labelled `rootfs` | Offline VINTF check and policy compile pass against stock vendor |
| I10 | BPF, netd, tethering: **change nothing**; collect logs | Fix only a failure that was seen |
| I11 | From stock: both `.idc` files, `/waveform/eink_waveform.wbf`, any key layouts | Hashes match S2 |
| I12 | Engine service: one guarded composer restart after boot, then start (fork `android17.rc`). Dedicated permissive SELinux domain with rules for **both** `surfaceflinger` and `system_server`; do not reuse `phhsu_daemon` | One restart only; policy compiles |
| I13 | adb: key at `/system/product/etc/security/adb_keys` (`adb_keys_file`, 0644), `persist.sys.usb.config=adb` and `persist.vendor.usb.config=adb`, `ro.adb.secure=1` | adb without a prompt; only the owner's key |
| I14 | Logs, step a: stock `boot`, numbered markers in `/metadata`. Step b, **forbidden without a cable or test point**, and only if marker 01 is missing: logger `boot_a` from the fork, stock one saved | A deliberate failure can be read by EDL. (APEX failure goes to EDL, N11, without a log) |
| I15 | Keyboard that renders: include BookedKeyboard now; the stock one was invisible on the Wi-Fi password screen in the fork | Password can be typed |
| I16 | `vbmeta_a` unsigned with verification off (N6) | No verity error |

## After first boot
| ID | Do | Done when |
|---|---|---|
| I17 | Order: base with logs → adb → composer and engine → touch → Wi-Fi → sound, Bluetooth → sleep | Each step logged; G3 |
| I18 | Vendor-called scripts `TouchMisc.sh`, `init.onyx.sh`, `init.onyxconfig.sh`, `tpCalibrate.sh` | Table: port / stub / drop |
| I19 | Absent hardware: NFC, camera, fingerprint, vibrator, telephony, front light | No dead settings, no crash loops |
| I20 | `/data` durability: 20 forced restarts during app installs, **in the simulator or trial only**, never on daily data | No lost package state |
| I21 | Apps and overlays (after U4); native app zygote off for Chromium browsers on 4.19 | Brave or Chromium opens a page |
| I22 | Engine domain enforced instead of permissive | Before anything is shared |
| I23 | Base B: build, fix list B, same tests; moving to it erases `/data` (N17) | G3 repeated |

**DSU trial:** see plan 01, C5. It needs S1 and C4a (backup), not S9. It writes `/metadata` and `/data` and does not replace a way back.
