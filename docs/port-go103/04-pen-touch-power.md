# 04 Pen, touch, power

Reviewed 2026-12-24; what the review changed is in [07](07-review-log.md).

## Facts
- Pen `onyx_emp_Wacom I2C Digitizer`: X 0-20832, Y 0-15624, pressure 4095, tilt ±63, `BTN_TOOL_BRUSH`, `BTN_TOOL_RUBBER`, two side-button codes, no `BTN_TOOL_PEN` [M].
- Pen (8.4 counts/px on both axes) and touch (1871x1403) are aligned with the **landscape panel**. The engine scales raw axes straight to the panel, so **the pen mapping needs no rotation**; what apps send does (03 E3).
- Both stock `.idc` files contain one line, `touch.orientation = ORIENTATION_270` [M]. That is a standard Android key, so they can be copied as they are.
- The engine finds pens by the text `pen`, which this name lacks, and ignores BRUSH [R].
- `qpnp_pon` declares POWER and BACK; `onyx-hall` LEFTALT/POWER/WAKEUP [M]. Battery 3829 mAh [M].
- The fork saw no suspend on the Color 7, but not in an unplugged overnight test [F].

## Pen
| ID | Do | Done when |
|---|---|---|
| P0 | On stock, as far as shell allows: list which processes hold the pen node; draw only in InkNotes or one named non-BOOX app (BOOX reads the pen itself) | No double ink |
| P1 | Pure function `classify_input(name, evbits, keybits, absbits)` in a `HOSTTEST` block, **with** BRUSH treated as hover (hover also drives palm guard and settle, 3433, 11912) | Go 7 and Go103: pen + touch; Color 7: touch only; recorded hover-touch-lift-leave replays right |
| P2 | Keep `pen_to_panel` scale-only; check mirror and offset | Ink within 0.5 mm at 9 points |
| P3 | `pad_rect` and ring converted on entry (E3) | Fast ink allowed exactly in the page in rotation 0; at 90/180/270 the app's own ink is right and the engine draws none (by design today) |
| P4 | Install both `.idc` files under the exact names | `dumpsys input`: file path, TOUCH_SCREEN, 270, internal display, for pen and touch. App stroke and engine ink agree within 2 px |
| P5 | Side buttons: two separate bits and one agreed action each. Today the engine erases on both, the app only on the first (`NoteCanvasView.kt:778`), so the second would write invisible ink | Each button, both, mid-stroke press, eraser end |
| P6 | Palm rejection by hover, **not** by grabbing touch | Palm first, pen first, palm stays after pen lifts; 5 min writing, no stray marks |
| P7 | Keep the nib table; compare force curve at three known weights; check the 12 px half-width limit when a page is scaled | Width matches stock |
| P8 | Latency: same pen, line, speed; 20 strokes each; 240 fps camera; first mark and trailing distance; named stock app | Median and p90 recorded; median no worse than stock within one camera frame |

## Touch and devices
| ID | Do | Done when |
|---|---|---|
| T1 | Gate all Go 7 paths (581-609, 631, 705, 11591) by capability; make `write_str` report failed writes | Clean log |
| T2 | Find what enables touch at cold boot (vendor init, `TouchMisc.sh`) | Works without stock scripts, or script ported |
| T3 | Rescan `/dev/input` (today scanned once) and reopen after errors; bounds check on `key_fds` | All four devices found in 10 of 10 cold boots |
| T4 | Edges, five fingers, after sleep, all rotations | Within 2 mm |

## Power
| ID | Do | Done when |
|---|---|---|
| W1 | `android_power` capability for the trial and first boot: leave `qpnp_pon` alone; still take the hall sensor (not in the E8 test modes) and turn it into sleep/wake, so LEFTALT never reaches apps | On by default until W3 |
| W2 | **Can Android 17 wake from the power key here?** On the Palma it ignored it while asleep [R] | 20 of 20 wakes, unplugged, after 5+ minutes asleep, before G3 passes |
| W3 | Engine takes the power key only when our sleep and lock screens resolve; forward BACK if any physical control produces it | Never needs a forced restart |
| W4 | Cover: remember the last hall state and apply it after waking (today a close during wake is lost, 5646); confirm this kernel prints the close line the code reads (5670) | Close 0.2/0.5/1/3 s after opening, reopen mid-draw, closed at boot, power while closed: final state always matches |
| W5 | Sleep picture stays | Photo after 1 h |
| W6 | Stock battery baseline first, then ours: cable out, cover closed, same Wi-Fi, ≥ 8 h, 3 nights each. Record `charge_counter`, suspend stats and wake sources (our system only; stock hides them without root), boottime minus monotonic | Compare **mAh per hour** and share of time suspended, not percent (1 % is 38 mAh) |
| W7 | Pass limit | ≤ 1.5 x stock mAh/h and ≥ 95 % suspended, or a written reason |
| W8 | Wake sources of Wacom and touch: off in deep sleep, restored on wake and on daemon start | Pen resting on closed tablet for 30 min adds no wakes |
| W9 | Clear and ignore hover when the screen is off; expire it after a few silent seconds (today a resting pen keeps the loop at 12 ms, 12878) | CPU idle with pen on glass |
| W10 | Decide each Go 7 battery feature by name: `sleep_fast`, forced doze, `gms_doze`, `sleep_alarm`, `cnss_diag` stop, RA filter (check this vendor's Wi-Fi config path) | Table: keep / adapt / drop |
| W11 | Charging, heat, empty-battery picture | Behaves like stock |
| W12 | Speaker, microphone, Bluetooth audio, USB-C, OTG | Checklist complete |
