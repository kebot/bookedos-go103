# 03 Display engine (`epdbridge`)

Reviewed 2026-12-24; what the review changed is in [07](07-review-log.md).

File: `tools/epdbridge/cleanbuild/epdbridge.c` unless noted. **Start from upstream** (it has the newer stock-refresh profile) and
bring over the fork's pieces: wave resolve, pacing, marker echo, `other_bridges`, `lamp_mine`. Line numbers are upstream at `ea49635`;
fork is `a239d79`.

## Facts
- Buffer 2480x1860, stride 2496 px, 40 Hz [M]. UI is portrait 1860x2480.
- Both `/sys/class/sepdc` and `/sys/class/ebc` exist [M], so neither class identifies the model.
- 4.61 M pixels against 2.12 M: 2.17 times the work, on slower cores. A full buffer is 18.6 MB against 8.6 MB.
- 1860 is **not** divisible by the engine's 8 px block (232.5).
- Color 7 findings [F]: unmapped waveform numbers succeed and paint nothing; `all_frames_completed` stays 0; a full pass took 58 frames in 854-1037 ms; `epdctask_status` is 11 while scrolling.
- **The daemon as it is must not run on the owner's stock Android.** First start rewrites density, animations, night mode, volumes, credential services, accessibility services and Quick Settings tiles, and takes the power button [R]. A reboot does not undo that.

## Coordinates
Natural portrait `(ux 0..1859, uy 0..2479)` → panel `px = uy`, `py = 1859 - ux`, `rot_off = 3`. The rule was derived independently by the
reviewer from four places in the code. Still unproven: that this panel turns the same way as the Palma. If the corner test is upside
down, `rot_off` is 1.

Inputs arrive in three spaces, so one conversion is not enough:

| Input | Space now | Convert |
|---|---|---|
| `epd_ring` slots (2910-2990), `pad_rect` (3300-3340) | natural portrait | `natural_to_panel`, **before** the bounds check |
| `epd_page`, `epd_dry` (2999, 3019, 3045) | natural, header **and pixels** | rectangle plus rotated copy of pixels |
| `ANIM_BOX` (5375), keyboard `shown` (3264), `screencap` (2778, 8373, 8509) | current screen, already converted | leave alone |
| `anim_box` config, pen, touch, framebuffer | panel | leave alone |

## Stage A: offline
| ID | Do | Done when |
|---|---|---|
| E1 | Profile `go103`. Before any ioctl, check the DRM mode: 2480x1860 for `go103`, 1264x1680 for `go7`/`gocolor7`, else pause. Today a **missing** file means Go 7 | Missing file, wrong word, wrong mode: each sends nothing |
| E2 | Capabilities, default **off** for Go103, each listed: `frontlight`, `touch_sleep`, `vol_sleep`, `stylus_enable`, `density_seed`, `wifi_bind`, `cut_frames`, `night_mode`, `scheme`, `vblank_write`, `src_probe`, `health_reset`, `deep_second_pass`, `supply_log`, `drm_frame`, `system_ui`, `android_power`. On: rotated strips (7998), `ANIM_BOX` swap (5383), clipping in `ebc_send` | Go 7, Palma, Color 7 behaviour unchanged in host tests |
| E3 | Coordinates: `natural_to_panel`, `screen_to_panel`, rotated picture copy, per the table above | Vectors shared with U3 pass, including a 3x2 asymmetric bitmap |
| E4 | `SCREEN_MAX` 2496; `BW/BH` rounded up with a clamped last block; screencap rotated to panel order before blocks are built | Pixel-to-block index tested alone, last four rows included; then an uneven patch of at least 16x16 at each corner gives the same **non-empty** box from both detectors (one pixel moves a block mean by 4, the limit is 6); no out-of-range reads |
| E5 | Caret, blink, edge and bar code assume user rows are panel rows and 340 dpi (503, 1078, 1807, 11742, 12503, 12606): swap when the turn is odd, sizes from density | Host tests for `PANEL_ROT` 0-3 with W > H |
| E6 | Timing in one struct per device: `frame_s`, start limit, idle window, cohort window, `{frames, ms}` per wave. Feeds `coord.h`, `wave_gate` (7920), `frames_for` (7295), 0.8 s wait, line 10828 | Coordinator host-tested at 40 Hz |
| E7 | Mode table from this tablet's `.wbf` **and its decompressed kernel** (`modemap.py` has the Color 7 kernel address fixed: find the table by content) | Valid modes listed; until then only 1, 2, 4 allowed |
| E8 | Safe tools: `--observe` (never opens `/dev/ebc`), `--probe-send` (exactly one update, explicit rectangle/wave/mode/flags, prints result, exits), `--panel-only` (no settings, services, theme, doze, power-off, bind mount, uinput or key grabs), `--experiment` (one named flag or scheme call, off unless compiled in). Normal autostart is off in the first trial | Test proves each skips what it claims |
| E9 | Guards inside `ebc_send`: kill file, lock file for a single daemon, rectangle, allowed modes, flags 0 and scheme/Regal calls refused except in `--experiment`; every ioctl path guarded; random marker start | Kill file stops sends within one loop, without a screen |
| E10 | Log width, height, pitch; skew pattern. Readers already use pitch | No skew |

## Stage B: in the DSU trial, plan 01 C5, with root adb (gate G2)
Not on stock: there is no root there on the cable-free route. A blank panel can now mean system or engine: check adb and the logs first.

Before: save `settings list system|secure|global`, density and tiles. After: no difference. Stock keeps driving the panel, so use a still
screen, one send, then wait. Overlap with stock's own refreshes cannot be fully controlled.

| ID | Do | Done when |
|---|---|---|
| E11 | One GC16 partial of a small corner mark; then all four corners, then a 1 px border | Photo matches; rotation settled |
| E12 | DU, then A2, one at a time, flags 0 | `update_err` stays 0; stop at first anomaly |
| E13 | Flags `0x10000`, `0x200000`, `0x8000`, scheme and return value, through `--experiment`, **one per run, before timing** (`stress_waveform` always adds `0x10000`, line 7686) | Each marked safe or unsafe here |
| E14 | Time each mode, small and full, at cool, room, warm | E6 struct filled; ceiling = slowest + margin |
| E15 | Completion: marker echo proves only **accepted**. Finished = E14 ceiling, shortened by status leaving 11 only if proven | No overlap of our own sends in a stress run |

## Stage C: on Android 17
| ID | Do | Done when |
|---|---|---|
| E16 | Art: build-time files stored pre-rotated at 2480x1860 (`load_pgm` 3733, `read_pgm_grey` 3784, `draw_sleep_image` 8822 reject anything else); user pictures rotated at run time; charging band and digits moved and rotated (11077-11160) | Sleep, off, charging pictures upright and full |
| E17 | Speed: measure cache flush, read and compare separately; then tiles/NEON | Under half a 40 Hz frame, or a written budget; memory for five 18.5 MB side buffers accounted for |
| E18 | Density follows U1; no forced 340 (6844), no 0.65 keyboard scale (6894) | Settings unchanged at first boot |
| E19 | Dark mode, stock-style modes, Regal | Ghosting no worse than stock, side by side |
| E20 | No front-light writes at all, including key handlers (5597, 5710, 6126, 7885) | None in trace |

## Hard limits
Never write `erase`, `force_update_fw`, `reset_test`; never read `panel_init/clean/last`.
