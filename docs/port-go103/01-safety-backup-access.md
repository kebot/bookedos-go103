# 01 Safety, backup and access

Reviewed 2026-12-24; what the review changed is in [07](07-review-log.md).

Goal: be able to return the tablet to stock before the first risky write.

**What a restore gives back: stock firmware on an EMPTY tablet.** Nothing personal comes back: the owner waived the export (S1).
`docs/RECOVERY.md` promises more for the Go 7; that promise does not apply here.

## Facts
- Slot `_a`, unlocked, `orange`, verity `enforcing`, `ro.debuggable=0` [M].
- `ro.product.ab_ota_partitions` lists only `system, system_ext, product, vbmeta_system` [M]. The sibling's full package also carries `boot`, `vendor`, `abl`, `xbl` [F], so a stock update may change the bootloader. Never count on one as a repair.
- `product_a-cow` remains in `super` metadata [M]. It does not by itself prove an unfinished merge. If a merge is pending, part of its data may sit in `/data`, and a backup without `/data` would be incomplete [?].
- `/data` uses hardware-wrapped keys with the key directory in `/metadata` [M]: the two must always be reset together.
- On the sibling, `fastboot boot` is rejected and recovery adb is `unauthorized` [F].
- Loader `sm6225.bin` is reported to work on Go103 [W]. The fork pins SHA-256 `f7799eb9…f30bba`, qualified on **eMMC**, not UFS [F]. Its erase was refused; writes worked.
- Onyx says 4.2 cannot be downgraded [F]. This tablet is on 4.2 [M].
- Panel controller firmware is in no OTA partition; `persist` is a candidate for its home [F, ?].

## Write rule: default deny
Only these may ever be written, by name, LUN and range: `boot_a`, `boot_b` (S9 only), `super`, `vbmeta_a`, `vbmeta_system_a`, `metadata`,
`misc`, `userdata`. **Our tools never write anything else on any LUN**, including names first seen in S5. That covers `xbl`, `abl`, `tz`,
`hyp`, `keymaster`, `devinfo`, `persist`, `modem*`, `fsg`, `fsc`, `frp`, `ssd`, `keystore`, `tee`, `onyxconfig`, `dsp`, `bluetooth`, `aop`, `splash`
and all GPTs. Never change the active slot, bootable LUN or UFS provisioning. Never write sysfs `ebc/erase`, `ebc/force_update_fw`,
`sepdc/debug/reset_test`; never read `panel_init/clean/last`.

## Tasks
| ID | Do | Done when |
|---|---|---|
| S0 | Turn off BOOX automatic updates; record build | No stock update until the project ends |
| S1 | **Waived by the owner, 2026-12-24:** nothing important on the tablet; notes are already PDFs on their NAS. No copy is made. Before the first trial, remind once that everything left on the tablet may be lost | Owner's statement recorded |
| S2 | Get exact stock firmware for `2026-05-19_22-31_4.2-rel_0519_c76f35ce8`; decrypt, extract | Partition list and hashes recorded; waveform and `.idc` files extracted |
| S3 | Get loader; compare with the fork's pin and bkerler/Loaders issue 97 | Provenance written down; mismatch explained, or stop |
| S4 | `edl` in a pinned virtualenv, `--memory=ufs`. Do **not** use `scripts/gsi/*.py` or the Go 7 installer here (`gsikit.py:301` forces eMMC) | Starts cleanly |
| S5 | Battery ≥ 60 %; `adb reboot edl`; identify; `printgpt` on every LUN; decode A/B flags | HWID `001b80e1…`; PKHASH recorded and compared with `d40eee56…`; UFS with 4096-byte sectors; all GPT checksums valid; table name → LUN, start, length; duplicate names listed |
| **S5b** | **Reach EDL without Android**: powered off or held in reset, EDL cable (docs/INSTALL.md, "Use the EDL cable"); else find the test point and how to open the case. Prove the exit too. Note whether fastboot is reachable without Android | 9008 reached twice without adb, stock boots after each. **Until then S9 and C6 are forbidden**; the trial (C5) is allowed |
| S6 | Read every partition except `userdata` twice **in one session** | See checks below |
| S7 | Offline: `misc`, `/metadata/ota`, LP tables in all slots, with `devstate.py` rules | No boot command; merge state `none`; empty snapshots; every `*-cow` extent listed. Anything unrecognised counts as **not finished** |
| S8 | If pending: boot stock normally, repeat S6-S7 | Clear within two boots, else stop. Backups from a pending state are labelled "not restorable" |
| **S9** | **G1 write test** (below) | All five parts pass |
| S10 | **Not planned** (root on stock); replaced by C5 | - |
| S11 | Waveform, `.idc`, vendor configs, policy from S2/S6 images; `/metadata/ota` from the S6 image; cold-boot log from the trial | Fixture folder |
| S12 | Restore dry run against the backup files, with battery and time estimate for the wipe | Before P3 |

**S6 checks:** sizes equal GPT sizes; `boot_a`, `dtbo_a`, `vbmeta_a`, `vbmeta_system_a` and `vendor_a` match S2; `super` parses; `metadata` opens; `persist`,
`modemst1/2`, `fsg`, `onyxconfig` are not blank; both GPT copies of each LUN saved; manifest has LUN, sector, size, length, hash, loader hash.
Copies encrypted, re-hashed, one off this Mac. RPMB is **not** backed up. (Two equal reads alone would also pass with a wrong LUN.)

**S9 write test:**
1. Write `boot_b` with a random pattern in one aligned block of unused tail. New EDL session; read all; the hash must have **changed to the expected value**.
2. Write the original back; new session; original hash.
3. Repeat with a 16 MiB block on the LUN that holds `super`, in space no LP slot uses.
4. Re-read neighbours and all GPTs: unchanged.
5. Stock boots.

(Writing back the same bytes proves nothing: a loader that ignores writes would pass.)

## Route without an EDL cable (owner's wish, 2026-12-24; corrected after the Fable and Astra reviews)
Main road: run Android 17 as a **DSU trial** beside stock. No raw write to the tablet is needed for it. In one-shot mode stock marks the trial
"disabled" before starting it, so the next restart returns to stock (AOSP 11 `libgsi.cpp`, `CanBootIntoGsi`; Onyx's copy unchecked [?]).

**Fastboot is not a way back.** Untouched `boot_a` keeps it present, not reachable: it needs adb or a key, and this tablet has only a power key. The
upstream Qualcomm bootloader has no command for EDL, and builds without the update commands cannot flash. This repo records a Go 7 stranded there
(`tools/gsi/guard_first.py:5-9`). `reboot edl` from a running system does work, so our own system must send itself to EDL when unhealthy.

**Order:** C0 → S0 → S2-S4 → C4a → stock baselines (C4c) → small trial build → C5 system and adb → C5 display and pen → G2 →
S5b → C4b → G1 → C6. Apps beyond Notes and installer work wait until C5 has worked.

| ID | Do | Done when |
|---|---|---|
| **C0** | **First of all**, read-only: `pm path com.android.dynsystem`, `/system/bin/gsid`, free space (`/data` needs ≥ 40 % free), shell permission `INSTALL_DYNAMIC_SYSTEM`, `msm_poweroff` `download_mode` | DSU present or absent. Absent: this route ends before C5; ask the owner |
| C1 | All work that needs no tablet: engine, pen, trial image (I5b, I6, I7, I8, I13), guard (N12), simulator | Ready to test |
| C2 | Look at fastboot. Allowed only: `getvar all`, `flashing get_unlock_ability`, `oem device-info`, `oem edl`, `reboot`. Forbidden: `flash`, `erase`, `set_active`, `flashing lock`, `reboot fastboot` | Verbs recorded. **Does not satisfy S5b** |
| C3 | Can fastboot or EDL be reached by buttons from power off? Expected: no | Written down |
| C4a | S5-S8, reading only. Prove leaving EDL twice, by `edl reset` and by power hold, and re-attaching after unplugging USB. `metadata` backup must predate the trial | Checked backup; no raw write made |
| C4c | On stock, before any wipe: film the pen, photograph ghosting, measure battery (W6) and note real suspend; list which BOOX notes can be opened **editable** in BookedOS Notes and which only as PDF | Written numbers; list agreed with the owner |
| C5 | One-shot trial. Check no trial exists already; space for the packed image, the unpacked system, trial user data **and** 40 % still free. Set the feature flag, start through `VerificationActivity` with explicit sizes, wait for READY, restart with `ACTION_REBOOT_TO_DYN_SYSTEM`. Later starts re-arm the same trial; reinstalling deletes its data. First start: engine off, check adb, root, logs, and that `/data` and its key folder are the trial's own (`mount`, dm devices); **stop if not**. Then engine test modes (E8), then guard tests (N12), one per start. After **each** trial read `misc` and compare `super` metadata, `boot_a`, both vbmeta, `frp`, `persist` with S6 | G2 passes; stock unlocks; a few sample files open; `ro.gsid.image_running` unset; differences explained |
| C5b | **Stay one-shot; no permanent trial.** After one good start AOSP writes `ok` and stops counting failures (`libgsi.cpp`), so a later failure could loop for ever | Stock remains the daily system |
| C4b | S9 write test. Needs S5b first. Prove from GPT, image, AVB and every LP slot that the test ranges are unused; if none is, stop | S9 passes |
| C6 | Real install, stock `boot_a`, trial discarded first (N5). **Needs S5b (cable or test point), S9 and C5.** A good trial does not replace a way back | G3 |

**C0 result, 2026-12-24 [M]:** the trial installer and its `VerificationActivity` are present, shell holds `INSTALL_DYNAMIC_SYSTEM`, `/data` has 36 of 51 GB
free, no trial is running, `download_mode` is 0. `/system/bin/gsid` answers "permission denied", so it seems to exist. Whether a trial
really starts is still unknown.

**Why C6 waits for a cable or test point:** a bad partition table in `super`, a first-stage mount failure, a refused vbmeta or an interrupted write all fail
before our guard runs. The owner may still accept that risk, but only as a separate, explicit decision; it is not part of the plan.

## Results, 2026-12-24 [M]
Files are in `~/codes/go103-files` (outside the repo; private).
- **S2 done in part:** exact stock package downloaded (md5 `30d037ef...`, same as the update server states) and decrypted; `.idc` and waveform still to extract.
- **S3, S4 done:** loader equals the fork's pin and its author names Go103; `edl` pinned at `2f8e89a8`; `backup.sh` refuses write commands.
- **S5 done:** HWID `001b80e1`, PKHASH `d40eee56...` as on the sibling; UFS 64 GB, 6 LUNs, 4096-byte sectors; all main GPTs and backup GPT headers valid; no duplicate names.
- **S6 done:** all except `userdata`, RPMB and the unused middle of LUN 4 read twice, identical. **All 12 partitions of the stock package match its hashes**, `boot_a`, `vendor_a`
  and `system_a` included. `fsg`, `ssd` and `keystore` are blank on this unit. Still to do: an encrypted copy off this Mac.
- **S7 done:** no boot command, merge status none, no snapshots, no trial installed. S8 not needed.
- C4a in part: `adb reboot edl` works, and `edl reset` returned to stock once. Second exit, power hold and USB re-attach not tested.
- `super` slot 1 still describes old `_b` partitions; treat `_b` as unusable.
- **Stock is Android 12 on an Android 11 vendor and boot image.** The DSU findings were checked against AOSP 11; check `gsid` and the installer against AOSP 12 before C5.

## Recovery ladder
1. Reboot; then a long power hold.
2. Bootloader, only to look; it is probably not a way to EDL (C2). **Do not switch slots:** the flags live in the GPT and `_b` has no complete system.
3. EDL (S5 or S5b), reading first: device, GPTs, slot flags, hashes. **GPT differs or `_a` marked unbootable: stop.** GPT repair is not in this plan.
4. Write only what differs. For a stock restore: `super`, `vbmeta_a`, `vbmeta_system_a`, `misc`, `boot_a`, plus a **fresh** `metadata` image and the
   `userdata` wipe as a pair (N7). Never old `metadata` with wiped `userdata`. Read back everything before restarting. Recovery's factory reset is not
   a substitute.

## Rules
- Every write needs the owner's explicit yes for that write. One change per boot, except one planned install session (N6); log before and after hashes.
- Before each write session compare live build, `boot_a`, `vbmeta_a`, `super` with the backup; unexpected difference → back to S6.
- Never write stock images older than the build now on the tablet.
- Every command names its LUN. LP metadata counts 512-byte units although the disk uses 4096.
- Never start a write below 50 % battery.

## Offline build results, 2026-12-24 [M]
Sources: `scripts/go103/` and `tools/epdbridge/go103/`. Built files: `~/codes/go103-files/out`. **Nothing has been installed on the tablet.**
- **Trial image v0** (`build_trial.py`): base + safety + adb + logs, no display engine. Every written file read back, `e2fsck` clean, new AVB footer verified.
  Google removed (I3); virt module rebuilt as ext4 without virtual machines (I4); no EROFS module left.
- **Removed because they write outside the trial:** `phh-ota`, `update_engine` and `update_verifier` services, `bootctl`, `misctrl`, `uncrypt`, `lptools`, `snapshotctl`,
  `remount`, `enable-verity`, `disable-verity`. TrebleDroid's 1,300-line root script is now about 20 lines (`files/rw-system.sh`).
- **N11:** 16 restart targets now go to EDL. **Not covered:** a crash of `init` itself still goes to fastboot (its default is in the stock boot image).
  In a one-shot trial, leaving fastboot should lead to stock; untested.
- **N12 trial guard** (`trialguard.c`): static, 11 host tests pass. Third unconfirmed start, or 10 minutes without `confirm`: EDL. Writes only `/metadata/go103`.
- **I1:** scan of 2,723 arm64 programs. Only `wpa_supplicant_mainline` would crash (disabled by default; the vendor's supplicant is separate). `libart` picks its lock
  routine at run time. 32-bit code not scanned.
- **Policy:** Android 17's policy compiles against the stock vendor policy (needs `secilc` newer than 3.8). **Kernel:** no conflict with matrix level 5. HAL check (VINTF) not run.
- **Left out on purpose:** `/onyxconfig` has no mount point, so the trial cannot change that partition. `persist` **is** mounted writable, as the vendor needs it.
- **Panel tool** (`go103-panel`, E8-E11): 336 host checks pass. Waves 1, 2, 4 and flags 0 only, stop file, single instance, dry run unless `--go`.
- **`epdbridge` itself is not ported yet** (E1-E7, E9 there; pen P1, P3). Its own host tests had 4 failures out of 215 before any change here, all in the sleep timers.

**C5 procedure:** `scripts/go103/trial.sh check | push | install | wait | start | confirm | facts | logs | back | cleanup`. Steps that change the tablet need `--yes`.
`confirm` refuses unless `/data` provably sits on the trial's own `userdata_gsi`. Checked today: no trial installed, 46 % of `/data` stays free (the installer wants 40).

## First trial start, 2026-12-24 [M]

Build `go103-trial-20261224-154409`, one-shot DSU start beside stock.

| Item | Result |
|---|---|
| Start | adb answered 74 s after the restart command; Android 17, SELinux enforcing |
| Storage | `/data` sits on `userdata_gsi` (8 GiB), proven by device number before `confirm` |
| Guard | start 1 logged, confirmed at 203 s; kernel log limit reached at 218 s |
| Panel | whole-screen and block updates (wave 2) accepted; owner saw the picture |
| Panel table | `/waveform/eink_waveform.wbf`; no per-unit table in `onyxconfig` |
| VCOM | driver -1.87 V, same as the value stored in `onyxconfig` (187) |
| Finger, pen | owner: both work. Pen: 20832x15624, 4096 pressure levels, tilt, `ORIENTATION_270` |
| Wi-Fi, Bluetooth | owner: both work |
| Sleep and wake | owner: seems to work; no sleep picture is drawn. Deep suspend and battery drain not measured |
| Front light | none on this device (owner). The `onyx_bl_br` and `onyx_bl_ct` nodes exist but drive nothing: hide the brightness and warmth controls |
| Present, not exercised | sound card, 26 sensors, battery |
| Return to stock | `adb reboot` from the trial: stock Android 12 up in about 33 s, user storage unlocked, trial still installed and disabled |
| Partition comparison after the trial | **skipped by the owner's decision, 2026-12-24.** Unknown whether `persist` or `misc` changed; the live-against-backup check before any write session still applies |
| Not tested | sound output, rotation, partial waves 1 and 4 |

Needed changes for the next build:

1. Force one composed buffer. With hardware layers the driver logs `__sde_plane_atomic_update_epdc(): error!`; `service call SurfaceFlinger 1008 i32 1` stops it, but is lost at restart.
2. `android.hardware.biometrics.fingerprint@2.1-service` crashes with SIGSEGV (3 tombstones), then stays down. Left alone: hiding a declared HAL could make Android wait for it.
3. `traced` keeps restarting: disable or fix.
4. Longer screen timeout: at 1 minute the tablet dozes and the frozen e-paper picture looks like a hang.
5. `adb root` needs Settings > Developer options > Rooted debugging, off by default. The guard allows 10 minutes, so set it in the image.
6. Start markers are missing from the kernel log: find out why.

The DRM mode is the packed link mode (360x1965@85), so identify the panel by the composed buffer (2480x1860, stride 2496), never by the mode.

**Second build, `go103-trial-20261224-161838`** (`trial-v1.img`, ran from 2026-12-24): items 1 (sent by the engine), 3, 4, 5 and 6 done (`go103.rc` had the stage
name on the wrong line). Adds `/system/bin/epdbridge` as service `go103-epd`, started by hand with `trial.sh engine start`.

**Third build, `go103-trial-20261224-174412`** (`trial-v2.img`, started 2026-12-24): the engine of 2026-12-24 starts with Android and
again if it dies (asked of the running policy: init may enter `u:r:su:s0`); Reader, Notes, Keyboard, Files, Calculator, Clock,
Weather and Feeds in `/system/product/app`; BookedKeyboard, three-button navigation, no animations and no blinking cursor set at
the first start. Left out: overlays (U4: a wrong one stops zygote) and E-Ink Settings (U6: it shows a front light this tablet lacks).
Its first start came up by itself with the engine, all eight apps and the settings, and was confirmed. About three minutes after
the start, while Notes was being opened, the kernel crashed: USB showed 05c6:900E (memory dump mode), adb was gone, and it did
not restart alone. Holding the power button brought stock back; `trial.sh again --yes` started the same trial with its data.

**Cause (from the saved kernel log and logcat):** the base's `me.phh.treble.app` runs `SurfaceFlinger 1008 0` some seconds after
the start ("Set surface flinger hwc overlay to true"), which undid the engine's `1008 1`. The next new window (Notes) went to the
panel driver as separate layers, narrow strips it read with the wrong stride (`__sde_plane_atomic_update_epdc(): error!`, 26 times),
and the kernel died 0.4 s later. The engine repeats its call only every 60 s. In trial 1 the app ran before the engine was started.
In the running trial 2 the app is disabled (kept over restarts); then 4 sleep and wake rounds, app switching, scrolling, shade and
Recents gave no driver error.

**Fourth build, `go103-trial-20261224-190112`** (`trial-v3.img`, started 2026-12-24): as trial 2, without that app;
`go103-onepicture.sh` sets `1008 1` each time SurfaceFlinger starts; the engine with the sleep picture and the fast screen
signal (plan 03); a white default wallpaper; Android's black and white colour style; E-Ink Settings with the pages that work here
(Clean screen, Appearance, Refresh, Pen);
the black and white look (`go103-look.sh`, plan 05).
Its first start took about 100 s and set up engine, look, bottom row and wallpaper by itself. All apps, sleep picture, pen and
scrolling checked, no driver error. Open: `go103-onepicture.sh` works by hand, but its line from the start was not found
(the kernel log had wrapped); the app that caused the crash is gone and the engine makes the same call.

## Permanent install: owner's decision and preparation, 2026-12-24
**The owner accepted the risk of a permanent install.** Prepared offline, nothing written to the tablet yet:
- `build_trial.py --install`: the same system, but it confirms its own starts (`go103-selfcheck.sh`, 41 s on the running trial) and has the swipe lock screen off.
- `install.py build | check | install | restore`: writes only slot 0 of the `super` table, the new system from 1 MiB into `super`, `vbmeta_a` (unsigned,
  flags 2), an emptied `metadata`, and zeros over the first 16 MiB of `userdata`. `vendor_a` stays where it is. **Rehearsed on a copy of the backup, both ways:**
  every byte outside those ranges unchanged, stock `system_a` back bit for bit. The part that talks to the tablet has not run.
- **Correction: there is a way in without Android and without a cable** (read from this tablet's `abl_a`; not tried yet). Starting with the power
  key held: held 3 to 10 s in the bootloader, released, then pressed 5 times with at most 2 s for each step, starts **recovery**. (`BootIntoDload` and
  `BootIntoFastboot` need a volume-down key, which this tablet lacks.) `recovery_a` is its own partition and is not written. It has `fastbootd` and
  sideload; `fastbootd` should be able to write stock `system_a` on this unlocked tablet. **To prove first: the key pattern, and that its menu can be seen and used.**
- **Way back over the normal cable, tried on the tablet 2026-12-24 [M]:** `adb reboot recovery` shows a usable menu (adb there is unauthorized); "Enter fastboot" gives
  `fastbootd` (`is-userspace: yes`, `unlocked: yes`, sees `super`, `system_a`, `vbmeta_a`, `metadata`, `boot_a`). `fastboot reboot bootloader` and from there
  `fastboot reboot fastboot` both work without touching the tablet, `fastboot reboot` returns to BOOX. A failed early start goes to the bootloader (`init`'s
  default), so the computer can bring it to `fastbootd`. This replaces "the bootloader strands this tablet" above. **No write through `fastbootd` has been tried.**
- The power-key pattern did not start recovery in the owner's tries. Do not count on it.
- **Interrupted install:** `install.py` first puts `boot-fastboot` into `misc` and removes it last, so a start in between should lead to `fastbootd` (`abl_a` checks for
  that word). `test/install_sim.py`: 11 checks on a pretend tablet, torn writes and a wrong tablet included.
- Left: a start that hangs or crashes in the kernel without restarting into the bootloader. The kernel, drivers and system are those of the trials.

## Installed permanently, 2026-12-24 [M]
On the owner's explicit yes, over `adb reboot edl` and the normal cable: `install.py install`, build `go103-install-20261224-200620`. Every range written once, read back
right the first time; partition tables unchanged. First start complete after 84 s, `/data` formatted by itself (51 GB), self-check good at 125 s, all apps open,
no driver error. BOOX and its data are gone from the tablet; the way back is `install.py restore` or `fastbootd` (neither tried for real).
Open: G4 (a week of use), battery (plan 04, W6), updates that keep `/data` (N13).
