# 07 Review log

Each plan was reviewed on 2026-12-24 by a separate agent that had not written it, read-only, against this repository, the Go Color 7 fork and the
downloaded images. "Checked" means the author confirmed it afterwards in the code or on the tablet; the rest is taken from the reviewer.

## Most important corrections
| Plan | The draft said | Now | Checked |
|---|---|---|---|
| README, 03 | Testing the engine on stock is safe; a reboot fixes it | The normal engine rewrites density, volumes, accessibility and tiles for good. Special test modes are required (E8) | yes, code |
| 01 | Prove writes by writing back the same bytes | That passes even if nothing is written. Write a changed pattern, on both storage units (S9) | logic |
| 01 | "Find out how" to reach EDL without Android | A blocking task (S5b): no install without it; the trial is allowed | logic |
| 01 | Fall back to slot `_b` | Removed: flags live in the GPT, `_b` has no full system | reviewer |
| 01 | List of forbidden partitions | Default deny; a short list of allowed ones | reviewer |
| 02 | Port the BookedOS networking and kernel fixes onto the public base | It already has them; adding ours would make core services abort | partly, image |
| 02 | (missing) | The base resizes and rewrites its own system partition at each boot | yes, image |
| 02 | Leaving out `booxboot.sh` avoids `resetprop` | The base calls its own version at every boot | yes, image |
| 02 | One EROFS module | Two; the second is Google's | yes, image |
| 02 | Space is fine | 352 free inodes: grow the file system first | yes, image |
| 01 | Untouched `boot_a` means we can always get back through fastboot (C2) | Present is not reachable, and it probably has no way to EDL. DSU trial is now the main road; the real install needs a cable or accepted risk | partly: upstream bootloader, repo notes (Fable) |
| 01, 03, 04 | Root on stock | Not on this route; root adb in the trial | logic (Fable) |
| 01 | A trial left enabled falls back to stock (C5b) | Only until its first good start. Stay one-shot | yes, AOSP 11 (Astra) |
| 01 | A good trial plus accepted risk can replace a way back | No: S9 and C6 now need S5b | logic (Astra) |
| 01 | Restore old `metadata` with wiped `userdata` | Fresh pair only | partly, repo notes (Astra) |
| 06 | Reuse the `trial` mark in the guard; test real cable cuts | The mark rewrites the partition table; cuts are simulator only | yes, code (Astra) |
| 03 | A one-pixel test proves both detectors | Neither can see one pixel | yes, code (Astra) |
| 03 | E9 blocked what E13 had to test | Separate `--experiment` mode | yes, text (Astra) |
| 02 | Trial image can be edited freely | DSU needs a valid AVB footer after the last edit | partly, AOSP 11 (Fable) |
| 02 | Trial leaves `super` alone | `phh-ota` runs at every boot | yes, image (Fable) |
| 06 | Failures stop in bootloader | That strands this tablet; send them to EDL | yes, repo (Fable) |
| 03 | Convert coordinates once | Three input spaces, and pictures need their pixels rotated too | partly, code |
| 03 | Marker echo shows an update has finished | It shows only that it was accepted | reviewer |
| 03 | (missing) | 1860 is not divisible by 8: rows lost and a 4 px shift | yes, arithmetic and code |
| 03 | (missing) | A missing device file would drive this panel as a Go 7 | reviewer |
| 04 | Rotate the pen mapping | Pen mapping is right as it is; app requests need converting | reviewer |
| 04 | `.idc` handling uncertain | Both stock files are one standard line | yes, tablet |
| 04 | Overnight drain in percent | 1 % is 38 mAh, too coarse; measure mAh per hour | yes, tablet (3829 mAh) |
| 05 | Apps scale a drawing up by 1.5 | They do not. At density 300 things get 12 % smaller | yes, code |
| 05 | Change the Notes page size | That would shrink old notes; keep the units | yes, code |
| 06 | Go 7 installer may write to this tablet | It refuses first, but only after EDL and the wrong loader; Heal has no model check | reviewer |
| 06 | Clear `metadata` and let Android format it | A blank one ends in recovery; write a prepared image | reviewer, from repo notes |
| 06 | Reuse the restore job | It rewrites partition tables and `persist` | reviewer |
| 06 | Reuse the boot guard | It ignores computer installs and can loop forever | reviewer |

## Still open, needs hardware
S5b route into EDL · loader behaviour on UFS · merge state · panel turn direction · flags and return value · waveform times · power-key wake ·
real suspend · natural display orientation on the new system.
