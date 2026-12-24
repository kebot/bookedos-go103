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

## Progress, 2026-12-24
In `tools/epdbridge/cleanbuild` (`epdbridge.c`, new `panel_geom.h`, `test/panel_geom_test.c`). Builds with the NDK; not run on the tablet yet.

| ID | State |
|---|---|
| E1 | Done, changed: the tablet is identified by `/proc/device-tree/model` (`BOOXGo103`), because the DRM mode is the packed link mode (360x1965). Wrong or missing profile: nothing is sent |
| E2 | Partly: every "Go 7 hardware only" path, night mode, stylus enable, forced density and keyboard scale are off. `write_str` refuses all `/sys` on this device |
| E4 | Done: pixels are turned before they are grouped into blocks; equal to the old code on Go 7 and Palma sizes |
| E3 | Done: ring requests, `pad_rect` and app pictures are turned on entry (`natural_to_panel`, `pic_turn`) |
| E5 | Done: typing caret on its side, launcher top strip. Gesture zones were already turned; sizes stay the Go 7's (340 dpi here 300) |
| E6 | Done for the first run: frames per wave and temperature, 1/85 s a frame, 0.20 s start, margins. E14 replaces them |
| E7 | Done from the `.wbf`: 9 modes, 14 temperatures; the 24 C column equals the driver's boot log; the trial's frame counter rose 29 per GC16 |
| E8 | `--panel-only` done: shell commands pass one gate (`shell_is_query`), no key grab, uinput, theme or `/metadata` write. `--observe` and `--probe-send` are `go103-panel`'s |
| E9 | Done: waves 1, 2, 4, flags 0, clipping, stop file, one lock shared with `go103-panel`, new marker range |
| E20 | Done through `write_str` |
| P1 | Pen found by its reports, `BTN_TOOL_BRUSH` as hover; no recorded replay yet |
| Open | E10, rest of E2 (named list), P5 (what each side button does), all of stages B and C |

### First run on the glass (2026-12-24, trial v1, battery 23 C)

| What | Before | Now |
|---|---|---|
| Label | `phhsu_daemon`: `screencap` hangs, SurfaceFlinger may not call back | `u:r:su:s0`, as on the Go 7 |
| Pen, last send after pen-up | 300-550 ms (two passes a tile, 151 ms gate) | 20-76 ms (`go103_flight_ms=60`, `go103_passes=1`) |
| Pen, first send / first panel frame after pen-down | 8-14 ms / 87-99 ms | 7-20 ms / 95-146 ms: the driver's own start, open |
| Flash after a writing pause | GC16 full | off (`pen_pause_full=0`, also after a config reload since epd-16) |
| Caret | every blink a GC16, 0.5 s, keys queued behind it | skipped (`caret_like_box` turned) |
| Keys, tap to send | 300-640 ms, then GC16 | 140-230 ms, DU; needs BookedKeyboard (`files/shown`) |
| Pen, ink finished on the panel after pen-up | 440-470 ms in request 4 | 290-310 ms in request 1 |
| Scroll, first send after the finger lands | 180-500 ms | 160-195 ms (6 of 6) |
| Scroll, updates while dragging | 2.8 a second, uneven | 4.7 a second, one every 160-190 ms |
| Page change (Settings), last large paint after the tap | 0.9-2.1 s | 0.6-0.9 s |
| Display on, seen by the engine after the wake key | 0.9-2.0 s (`dumpsys` poll) | 0.07-0.2 s (`debug.tracing.screen_state`) |
| Asleep, picture sent after the sleep key | none: the last page stayed | 0.3-0.7 s, one GC16 full |
| Keyboard, first paint / first letter's paint after its tap | | 0.28 s / 0.2-0.3 s, no letter lost |

**Request 1 (DU) is the fast wave here, not 4.** Both drive 13 frames for one box, but a second box sent while the first
drives finishes after about 250 ms in 1 and 500-600 ms in 4. Eight DU boxes in a row: every 150 ms or slower drew all
eight; every 130 ms six; 110 ms or faster only four, with the last one late. So the pace is one DU, not faster.

| Key | Default | Meaning |
|---|---|---|
| `go103_du` | 1 | live paints in request 1 |
| `go103_gate_ms` | 115 | wait after a DU, from its send; with the capture about 170 ms between pictures |
| `go103_free` | 1 | live paints do not wait for the driver's busy flag (stays set 100 ms too long) |
| `go103_poll_ms` | 10 | how often that flag is read |
| `go103_hold_ms` | 600 | motion must rest this long before the GC16 that sharpens the text |
| `go103_row_ms` | 250 | a tapped row's highlight waits this long for the page it opens |
| `go103_page_flash` | 0 | our apps' and E-Ink Settings' whole-page cleans go as one GC16 partial; 1 = flash (was two GC16 full, 1.5 s late) |
| `go103_sleep_pic` | 1 | picture at screen off: `/data/local/onyx/sleep.gray`, else `/system/etc/go103-sleep.gray` (2480x1860 grey bytes, turned as the panel); 0 = the last page stays |
| `go103_plane` | 1 | no screenshot (380 ms, blocks the loop) within 6 s of a touch; one after that |

The sleep picture is drawn with the display already off: the driver takes the update and drives it (58 frames, no error, 6 of 6),
because it still reads the last buffer. The buffer gets its own content back right after the request.
Open: a wake makes 6 to 7 whole-screen paints in 3 s, most of them the swipe lock screen; the lock screen is sometimes painted
once before the picture.

The GC16 after a scroll drove its 29 frames in 10 of 10. It is a partial: pixels that stay pure black or white are not
driven again, so ghosting after long scrolling is for the owner's eye to judge.
Android's three animation scales are 0: each animation frame cost a GC16.

Waveform 255 is still sent as GC16. Waves 1 and 4 outside the pen get a black and white box (`bw_put`), because flags stay 0.
The driver logs `cant get free waveform buf` 0-3 times a stroke; no missing ink seen. `cut_frame_num` reads 3 and was not written.

At 24 C the panel needs as many frames as the Go 7 (DU 16, GC16 29, A2 8); at 0 C 53, 103 and 28.

The engine already sends `service call SurfaceFlinger 1008 i32 1`, which this panel needs.

## Hard limits
Never write `erase`, `force_update_fw`, `reset_test`; never read `panel_init/clean/last`.

**Black screen after a wake (2026-12-24, found by the owner on trial 3, fixed in the engine).** Android's first frames after a wake are
black, and a repaint left over from the sleep put one on the panel. Opening the cover also started the Go 7's own wake, which waited up
to 20 s for a lock page this tablet does not show. Now: nothing is sent until the picture is no longer mostly black (1.5 s at most), the
cover is left to Android (it gets the sensor's POWER and WAKEUP keys), one GC16 flash per wake instead of two, and the grey lock screen
is painted in GC16, not DU. Six rounds (power key events and the sensor's events injected): picture up 0.5 to 0.9 s after the display, no
driver error. Trial 3's image still holds the older engine: load `out/epdbridge` again after each start of that trial.

**Sleep picture sometimes missing (2026-12-24, reported by the owner, fixed in the engine).** With the display off the plane names no buffer
any more, and the engine drew into the last one it had mapped, which could be the one before the last commit: the likely cause (the wrong
buffer was not caught in the act). The picture now goes into every screen buffer held (two here), and is drawn again, twice at most, if
the panel's frame counter has not moved by 20 within a second. 8 of 8 sleeps with a swipe running, no driver error. The swipe-up lock
screen is off on the owner's word (`locksettings set-disabled true`): Android put the untouched lock screen back to sleep after 4 to 10 s.
