# Porting BookedOS to the BOOX Go 10.3 (Gen 1, `Go103`)

Status, 2026-12-24: **installed permanently on the owner's tablet**, in place of BOOX, after three one-shot trials. Display, touch, pen, Wi-Fi, sleep and all
apps work. `boot_a`, `vendor_a` and every calibration partition are still stock. Results are in 01 (builds, install) and 03 (display).

Evidence tags: **[M]** measured on the owner's Go 10.3 · **[I]** measured on a downloaded image · **[R]** this
repository · **[F]** the Go Color 7 Gen 1 fork's notes (another person's hardware) · **[W]** web · **[?]** inference,
must be tested before anything relies on it.

## Verdict

Feasible, but not by installing the existing release. **The published Go 7 image cannot boot on this tablet.** The
port needs a different Android base, a new display profile, and a different installer.

| Question | Answer | Evidence |
|---|---|---|
| Can we write to it? | Bootloader is already unlocked; an EDL loader is reported to work on this model | [M], [W] |
| Will the Go 7 image run? | **No.** CPU is Armv8.0 (no `atomics`, no `lrcpc`). The 1.1.11 bootstrap linker has 188 CAS-type and 213 LDAPR instructions | [M], [I] |
| Is there a base that can run? | Probably. `eyzner/LineageOS-GSI` 2026-12-10 EXT4 is clean in its core binaries, includes VNDK 30, SELinux 30.0 and most old-kernel fixes. Never shown to boot on this SoC. Two EROFS modules, its self-modifying boot scripts and a missing compatibility file need fixing first (plan 02) | [I], [M] |
| Has a close relative worked? | Yes: Go Color 7 Gen 1 runs Android 17 with display, touch, Wi-Fi and sleep art. Same SoC (SM6225), same firmware build number (9661), **same panel controller version and chip ID** | [F], [M] |
| Hardest part | The display engine: twice the pixels, landscape-native panel, unmeasured waveform timing, Wacom pen |  |

## The device compared

| | Go 7 (supported) | Go Color 7 Gen 1 (fork) | **Go 10.3 Gen 1 (target)** |
|---|---|---|---|
| SoC | SM6350, Armv8.2 [R] | SM6225, Armv8.0 [F] | **SM6225, Armv8.0** [M] |
| Vendor / kernel | Android 11, VNDK 30, 4.19.157 | same | **same** [M] |
| Storage | eMMC, 512-byte sectors, one disk | eMMC | **UFS, several LUNs, each with a GPT** [M] |
| `super` | 6 GiB | 4 GiB | **4 GiB, group cap 4092 MiB** [M] |
| `odm` partition | yes | no | **no** [M] |
| Panel buffer | 1264x1680 portrait | 1264x1680 portrait | **2480x1860 landscape, UI rotated 270** [M] |
| Controller | sepdc | `mxo1300-0x1e81978`, chip `0x43202b41` | **identical to Color 7** [M] |
| Pen | "pen", 6760x9100 | none | **Wacom EMR, 20832x15624, 4096 levels, tilt, eraser** [M] |
| Front light / page keys | yes / yes | yes / yes | **none / none** [M] |

Go 10.3 **Gen 2 and Lumi** are different hardware and are out of scope.

## Plan set

1. [Safety, backup and access](01-safety-backup-access.md)
2. [System image](02-system-image.md)
3. [Display engine](03-display-engine.md)
4. [Pen, touch, power](04-pen-touch-power.md)
5. [Apps and interface](05-apps-ui.md)
6. [Installer, updates, release](06-installer-updates-release.md)
7. [Review log: gaps found and what changed](07-review-log.md)
8. [System layer: what is left, in order](08-system-layer.md) (**the current work list**)
9. [Wrap-up: what was done, what is open](09-wrap-up.md) (**start here**)

Two later reviews of the whole set (Fable, then Astra) are applied; the text after Astra's review has not been reviewed again.

## Order and gates

```mermaid
flowchart TD
  A[P0 Updates off, firmware and loader checked] --> B[P1 DSU check C0, EDL read test, full backup]
  B --> D[P2 DSU trial beside stock: system and engine]
  D --> E{G2: whole screen, corners, pen correct?}
  E -- yes --> C{G1: way back without Android proven?}
  C -- no --> X[Stock stays the daily system; more one-shot trials]
  C -- yes --> F[P3 Real install, erases the tablet]
  F --> G{G3: adb, touch, panel, Wi-Fi}
  G --> H[P4 Apps, pen, sleep]
  H --> I{G4: 7 days of daily use}
  I --> J[P5 Installer, updates, release]
  K[Offline: image, engine tests, app layouts] --> D
  K --> F
```

| Gate | Pass means | If it fails |
|---|---|---|
| **G1 way back** (before C6) | EDL reached without Android (S5b); checked backup (S6); no pending merge (S7); changed bytes written, seen and undone on both storage units (S9) | Do not write anything else |
| **G2 display and pen** | Pen and touch correct (P2-P4); correct rotation and all four corners; no controller errors; waveform times measured; stock partitions and files unchanged after the trial | Back to stock, fix, repeat the trial |
| **G3 first boot** | `sys.boot_completed`, adb, panel, touch, Wi-Fi, 3 reboots, power key wakes it 20 of 20 times (W2), signing keys chosen (N17) | Full stock restore, plan 01 recovery ladder step 4 |
| **G4 daily use** | 7 days: sleep drain and pen latency against the stock numbers (C4c), no data loss, no stuck panel | Fix before any release work |

On the cable-free route the engine is first tested inside the trial, because stock has no root. System and engine are therefore new together, so
root adb and logs must work before the first panel test. The special test modes in 03 E8 stay mandatory.

## Decisions only the owner can make

**Decided by the owner, 2026-12-24:** D1: use this tablet (no export needed: nothing important on it, notes are PDFs on the owner's NAS; each write still needs its own yes). D2: private, just
for the owner, for now. D4: no Google services for now. D5 is not needed while private. Open: D3, D6, and whether the case may be opened if
the EDL cable does not work (S5b). The owner wants to avoid the cable: see "Route without
an EDL cable" in plan 01.

| | Decision | Recommendation |
|---|---|---|
| D1 | This is a tablet in daily use with 15 GB of data; installing erases it | Export files, accept the wipe, or use a second unit |
| D2 | Private build, contribute upstream, or join the Go Color 7 fork | Contact the fork first; most work is shared |
| D3 | Base: public GSI, or build LineageOS from source | GSI for first boot, source build for anything shared. Changing base later erases the tablet again |
| D4 | Google apps or not | Without, for first boot |
| D5 | Name, if ever shared: TRADEMARKS.md forbids calling a modified build BookedOS | Decide before P5 |
| D6 | Text size: density 300 (stock, more on screen) or 340 (same size as Go 7) | Start at 300, compare on the panel |

## Sources

[BookedOS #10](https://github.com/bookedos/bookedos-go7/issues/10) ·
[BookedOS #16](https://github.com/bookedos/bookedos-go7/issues/16) ·
[Go Color 7 fork](https://github.com/CathalOConnorRH/bookedos-go7) ·
[LineageOS 24 GSI](https://github.com/eyzner/LineageOS-GSI) ·
[Google Android 17 GSI](https://developer.android.com/about/versions/17/gsi-release-notes) ·
[SM6225 loader](https://github.com/bkerler/Loaders/issues/97) ·
[temblast loader table](https://www.temblast.com/ref/onyxldr.htm) ·
[Go 10.3 rooting notes](https://gist.github.com/carlosonunez/a0ec3f02576867329bc313bae889563d) ·
[Go 10.3 teardown blog](https://clifford.ressel.fyi/blog/eink-tablet-part1/) ·
[MobileRead 364838](https://www.mobileread.com/forums/showthread.php?t=364838) ·
[Go 10.3 Gen 2](https://ewritable.net/brands/boox/tablets/boox-go-10-3-gen-2/)
