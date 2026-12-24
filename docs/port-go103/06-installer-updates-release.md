# 06 Installer, updates, release

Reviewed 2026-12-24; what the review changed is in [07](07-review-log.md).

## What the Go 7 installer does with this tablet today
It **does refuse** before any EDL write, because the partition table does not match [R]. But it first sends any Onyx tablet to EDL and uploads the
Go 7 loader, and its **Heal** job removes packages and changes settings over adb with no model check. So: do not run it on this tablet.

## A. Private tool for this tablet (needed for P3)
| ID | Do | Where | Done when |
|---|---|---|---|
| N1 | Model check before EDL entry, loader upload and Heal; need HWID **and** PKHASH | `adb_to_edl`, `Heal.device_ready`, `anyfw.py:349`, `MODEL_CHECK` `bookedos.py:142` | Go103 fixture refused by all five menu jobs, before anything is sent |
| N2 | Address = `(LUN, byte offset)`, sector size from the loader and must be 4096, one GPT per LUN, unique names, **no default LUN** | `session.py:18,180,214,241,317,396,420,455`; `gptcheck.py:12`; `bookedos.py:102,483,1260,1280,1698,1860,1879`; `admit.py:67,214`; `install.py:149` | Simulated 6-LUN device passes; a write without a LUN raises an error |
| N3 | LP metadata stays in 512-byte units | `lpmeta.py:29` | Real header parses in 3 slots; our header parses back, extents are multiples of 8 units; restore writes the saved raw first 1 MiB |
| N4 | Size, group and cap become required arguments; refuse cap > super (today the 6.4 GB cap is accepted on 4 GiB); no `odm`, no `system_x` | `lpmeta.py:33-35`, `devprofile.py:186`, `assemble.py:27,132,141,167`, `admit.py:43,190`, `qualify.py:105,140` | Assembles the layout of plan 02 |
| N5 | New `go103.py` modelled on the fork's `color7.py`. Preconditions: slot `_a` successful, unlocked, no boot command, no merge/DSU state, live `boot_a`, `dtbo_a`, `vendor_a` equal the backup | new file | Refuses each broken precondition in tests |
| N6 | Write order: marker → `super` contents → `super` header last → `vbmeta_a` (unsigned, flags 2) → `metadata` → first 16 MiB of `userdata` → `misc` → verify GPTs and neighbours → remove marker → restart. `boot_a` stays stock | N5 | Dry run on backup files |
| N7 | `/data` reset: write a **prepared empty ext4 image** to `metadata` (4096-byte blocks, right label), and zero the start of `userdata`. Always both. A blank `metadata` ends in recovery (`write-metadata.py:6`). This tablet's fstab has `formattable` and no `dirsync` [M], so the vendor image needs no patch | N5 | First boot formats `/data`; no full zero fill |
| N8 | All ext4 images use 4096-byte blocks; 1 KiB blocks cannot mount on this disk | checked with `ext4ro.py` | Wrong image refused |
| N9 | Resume: keep the original and new **bytes** of every target range on the computer, and a journal of verified writes. A block matching neither is torn: rewrite it. Never restart while the marker exists; stay in EDL. The old system is gone once its blocks are overwritten, however late the header is written | N5 | Simulator only: cuts inside blocks, header, vbmeta, metadata, wipe and the marker itself. **No deliberate cuts on this tablet** |
| N10 | Restore writes only the plan 01 list. **Do not reuse** `anyfw.Recover`: it rewrites GPTs, `persist` and modem data (`anyfw.py:732`) | N5 | GPT mismatch means stop |

## B. Boot protection and updates (P5)
| ID | Do | Where | Done when |
|---|---|---|---|
| N11 | APEX start failure must reboot to **`edl`**: change `reboot_on_failure reboot,bootloader,…` in `apexd.rc`. Not bootloader (strands this tablet), not a plain restart (`guard_first.py:42,76` loops forever). Same for `critical` services | recipe | Broken trial image lands in 9008. **Before C5** |
| N12 | Two guards. **Trial guard:** arms itself, tied to the build, **cannot touch the partition table** (the existing `trial` mark rewrites it: do not use). **Install guard:** seeded in the prepared metadata image; today an unknown kind is ignored and a missing `pending` file ends the check (`earlyguard.c:463`). Both: third unconfirmed start, or 10 min without the computer's confirmation, restarts with `"edl"`. Define confirming, re-arming, clean-up, early/late handover. Audit **every** restart target (`apexd`, `vold`, `netd`). Armv8.0 binary. Not covered: failures before second-stage init | `earlyguard.c`, `bookedos-bootguard.sh` | Offline tests before C5; then good start, timeout, repeated failure and leaving EDL, each its own trial |
| N13 | Computer upgrades: changed blocks only, keeps `/data` | N5 | Two upgrades with data intact |
| N14 | On-tablet **file patches**: do not need a second system. Limits are free space (16 MiB kept free) and inodes; patches are cumulative | `PatchApplier.kt`, `EngineMain.kt:89`, `Engine.kt:139,406`, bootguard | Power cut at every step; undo at early boot works on hardware (read-only flag may block the remount, `earlyguard.c:343`) |
| N15 | Whole-system updates stay computer-only: 4092 - 479 = 3613 MiB, two systems of ≤ 1806 MiB do not fit. Resizing the GPT is rejected | | Tablet explains it clearly |

## C. Identity, keys, sharing
| ID | Do | Done when |
|---|---|---|
| N16 | Private phase: build without update keys, so the image accepts no feed. Later identity `go103` in `release_names.py:17,19`, `patch-aosp17.py:1103,1124`, `bookedos_release.py:77,1039`. Turn off installer self-update (`selfupdate.py:29`) and log upload to the project's server (`sendlog.py:14`) | Never offered a Go 7 image; nothing sent |
| N17 | **Before G3**, choose platform, APK, APEX and update keys. Changing signers without a wipe can boot-loop (`shared_uid_inventory.py:5`). Moving from base A to base B is declared a wipe | Key list with location of each |
| N18 | Shared packages contain only our system image. Vendor, waveform, `.idc` and loader come from the user's own tablet or their own download | Package scan |
| N19 | Base A states no licence: never share it. For anything shared publish exact source, patches and scripts (AGPL) | Rebuilt from the published source |
| N20 | Own name; no robot logo, wordmark, boot animation, setup animation, `branding/` | Checklist against TRADEMARKS.md |
| N21 | Upstream: list files derived from the fork, keep its notices, get its author's agreement first (the CLA asks for original work and allows relicensing). Then one change per PR: capabilities → rotated panel → Wacom → UFS → profile | Owner approves each PR |
