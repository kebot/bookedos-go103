# 08 System layer: what `--panel-only` left out

Written 2026-12-24 after the permanent install, from a comparison of the repository, plans 01-07 and the running tablet. It replaces the
order of the remaining work in the README; the task IDs of 04, 05 and 06 stay valid.

## Finding [M]

`--panel-only` holds every shell command except `getprop` and `settings get`, so on the installed system:
- E-Ink Settings' helper (`EinkEventService`) is off. The engine asks for it about every 25 s and refuses its own command each time.
- No `OPEN_PANEL`, `SET`, `REBOOT`, `POWER_OFF`, `CLOSE_ALL`, `QS_*`; no tiles, no Bluetooth permission for the panel.
- What works without it: E-Ink Settings' file (`epd.conf`), modes per app (from a `dumpsys window` poll), pen, sleep picture.
- Left over from the trials: time zone Asia/Shanghai (vendor default), screen timeout 30 min, `adb root`, duplicate and unused apps.

**Turning the helper on with the installed engine is not safe [R]:** `SHUTDOWN`, `LOCK_IDLE`, `SLEEP_REQUEST` start the Go 7's own sleep, whose last
step is a held command, and `WINDOW ... keyguard=1` sets `sleeping`, which freezes the panel until a wake that never comes.

## Rules

- R1. `--panel-only` stays. A Go 10.3 event passes a **list of allowed events** first; what is not on it does nothing. Android keeps the power key, the
  cover, the lock screen, the screen timeout and the charger.
- R2. Commands leave the gate only through one function with fixed command texts, called from those events. No general opening of the gate.
- R3. Each stage has an off switch on the running tablet, and is tried from `/data` (engine by hand, app by `adb install`) before it goes into an image.
- R4. Every write to a partition still needs the owner's yes.

## Stages

| ID | Do | Done when |
|---|---|---|
| **Y0** | On the tablet: owner's time zone, screen timeout 5 min | Clock right; sleeps by itself |
| **Y1** | Event list for the Go 10.3, as a pure function with host tests. Allowed: `WINDOW` (its `keyguard=` updates `in_keyguard`, never `sleeping`), `ROTATION`, `ROTATED`, `NIGHT`, `STOCK_TEMP`, `SCROLL_GESTURE`, `DRAG`, `STATUS_ICONS`, `HEARTBEAT`, `SERVICE_UP`. Not allowed: `SCREEN_ON/OFF` (the property poll must see the change first, or the sleep picture is lost), `SHUTDOWN`, `LOCK_*`, `UNLOCKED`, `COVER_*`, `ANIM_BOX`, `AUTO_ROTATE`, `TOUCH_LOCK`, `SLEEP_SCREEN_SHOWN`, `POWERED_OFF_SHOWN` | Every event any app sends is in one of the two lists, checked by the test |
| **Y2** | Helper on: the engine may run the one command that enables it. No retry storm: at most 5 tries, then once an hour | Service bound after a restart; 20 sleeps and wakes, 3 restarts, no frozen or black screen, no driver error |
| **Y3** | Quick Panel: `OPEN_PANEL`, `OPEN_SHADE`, `SET` (wifi, bt, airplane, dark, dnd, saver, location, rotate, rotation), `LAUNCH`, `CLOSE_ALL`. Not `QS_*` (it shuts Android's own pull-down). Rotation by the plain lock only. Brightness, warmth and Quick adjustments stay hidden. **Ships together with Y2**: the helper covers the whole status bar | Each tile changes what it names and back, in both halves of the status bar; panel up in under 1 s; no whole-screen flash |
| **Y4** | Power menu from the Quick Panel. Sleep, Restart and Power off go to Android (`input keyevent SLEEP`, `svc power reboot`, `svc power shutdown`), not to the Go 7's sleep | All three work. Holding the power key keeps Android's own menu, which needs no engine |
| **Y5** | Quick adjustments: the page can only be worked with side buttons; needs a touch version | Ink, refresh and style change and can be cancelled |
| **Y6** | **Updates that keep `/data` (N13):** `install.py update` writes only `system` (with the marker of the install), same checks, same read-back. `metadata` and `userdata` are not touched | Simulator: nothing outside `system` and the marker changes. Then once on the tablet, with notes copied to the Mac first: all notes identical |
| **Y7** | Leftovers in the image: helper, tiles and timeout set at the first start **and** once on an updated system; unused apps switched off, not removed (Calculator, Clock, Phone, Messages, Contacts, camera, gallery, music, recorder, audio effects); fingerprint service left alone | Listed apps gone from the app list; can be switched on again |
| **Y8** | Note backup from the Mac: one command, copies and compares | A copy made and verified |
| **Y9** | Look: `settings`, `systemui`, `rotation` overlays checked against this base (U4) and tried one at a time as fabricated or mutable overlays, never as immutable ones | Settings and panels black and white; restart safe with each |
| **Y10** | Blocker; App Setup only if the owner asks for stores | Blocks a known tracker name; browsing works |
| **Y11** | Sleep: W6 battery first (3 nights), then deep sleep pieces one by one (W10); own sleep picture; Sleep and wake page with only the options that work | Numbers against W7 |
| **Y12** | Keyboard width (U11), wide layouts (U8), dark mode on the panel, updater with this tablet's own feed name and key (06) | As in 05 and 06 |

**Not planned:** light, warmth, side buttons, touch lock (no buttons to leave it with), our own lock screen (Android's stays).
**The official Go 7 updater must never be installed here:** its images cannot start on this processor.

| | |
|---|---|
| **Order after the review** | Y0, Y1 with Y2 to Y4 tried by hand, Y8, the image, **Y6, and only then the helper for good**; then the rest |

## Review, 2026-12-24 (a second agent, against the code): 12 findings, what changed

1. The helper setting outlives a restart, and **the engine of build 200620 freezes the panel with it** (`SCREEN_OFF` sets `sleeping`). In trials from `/data`: helper off
   before every restart; before going back to 200620: `settings put secure enabled_accessibility_services null` and `pm uninstall-system-updates com.bookedos.epdsettings`.
2. Way back that keeps `/data`: every build is kept in `go103-files/out/builds` and `install.py update IMAGE` takes any of them.
3. The self-check counted adb: **with USB debugging off, build 200620 goes to EDL 10 min after each start.** Fixed in the next build; until then leave it on.
4. to 6. `in_keyguard` is polled while it is set; `SCREEN_*` refused; only the helper's own words (`HEARTBEAT`, `SERVICE_UP`) slow the polls, and 120 s of silence brings them back.
7. No `fixed-to-user-rotation` and no sensor restriction here: nothing would undo them. 8. Y2 ships with the panel and the notifications swipe.
9. `go103-steps.sh`: numbered steps, each once, after the storage is open, never clearing an app's data. 10. Version code raised; after an update check `pm path`.
11. `update` refuses an older security patch than the tablet has run. 12. The owner's other accessibility services are kept.

## Tried on the tablet from `/data`, 2026-12-24 [M]

- Helper bound by the engine itself; swipe right half = Quick Panel, left half = notifications; airplane, rotation, Sleep tile and power menu work.
  Restart and Power off in that menu not pressed yet. "Close all" does not appear: this wide launcher has no Screenshot button to stand on.
- 20 of 20 and 16 of 16 sleeps with picture and wake, 0 driver errors.
- Found on the way: the engine tried to save its state **on every pass of its loop** (no `/data/local/onyx`) and looked up colours it may not change. Both fixed.
  Idle, 15 s: engine and system_server 146 ticks before, 63 after. The battery measurement (W6) should start on the new build.
- `backup-notes.sh`: 37 note files identical. `install_sim.py`: 19 checks, with old to new to old on the real images.
- Build go103-install-20261224-211419 **went on the tablet the same evening with `install.py update`** (owner's yes): first real update, `/data` kept, 37 note files identical,
  helper on, start confirmed at 85 s; a restart from our power menu was confirmed at 69 s.

## Second batch, 2026-12-24: state of the stages

| Stage | State |
|---|---|
| Y0 to Y4, Y6 to Y8 | On the tablet. Power off in our menu not pressed yet; Restart works |
| Y3 "Close all" | Done: this wide switcher has no Screenshot button, so the pill stands under the cards (`closeAllUnder`); 17 recent apps to 2 [M] |
| Y5 | Done: − and + on each row; Cancel gives back the same `epd.conf`, byte for byte [M] |
| Y9 | Colours done and live (white shade, black status icons, black dark theme) as fabricated overlays. The Settings icons need `BooxOsSettingsOverlay.apk`: in the next build, off, switched on by step 2; seen on the tablet, black on white [M]. `systemui`'s drawables and scrim value left out: they crash LineageOS's KeyguardService (`tools/a17-overlay-build.sh`). `rotation` not needed: all apps turn |
| Y10 | Blocker is on the tablet; Android's VPN question is the owner's to answer, so blocking is **not tested**. App Setup left out: no stores asked for |
| Y11 | Sleep picture page done: on or off, own picture through the photo picker, turned as the panel is [M]; needs the next build's engine. Battery (W6) and the deep sleep pieces (W10) wait for measured nights |
| Y12 | Keyboard: 693 dp board in the middle, 11 mm keys [M]. Reader: 5 covers to a row, 6 on its side (tests only: no books on the tablet). Dark theme black [M]. Updater left out: one private tablet, updated over USB |

Build **go103-install-20261224-214102** holds all of this and **is on the tablet since 2026-12-24** (second `update`, owner's yes): start confirmed at 85 s, 37 note files identical,
sleep picture of the owner's and the built-in one drawn by the image's own engine, apps run from `/system/product`.
Open: Blocker's blocking (after the owner's VPN permission), Power off in our menu, measured nights (`scripts/go103/battery.sh`), then W10.

Found by the owner the same evening: the display went off about 10 s after a wake. Android's face-down detector (`onFlip(): Face down`, accelerometer z = -9.88) did it, not the
timeout. Off with `device_config put attention_manager_service enable_flip_to_screen_off false`, on the tablet and as step 3 for later images. Whether the tablet lay on its
screen or this sensor's z is turned round is not known yet.

Same evening, asked by the owner ("why I still see the android native dropdown"): the whole status bar opens the Quick Panel (`stripSwipe`), a second swipe within 1.5 s is dropped,
Alerts is always in the panel and is the way to Android's notifications. A swipe down on the home screen opened them too and Launcher3 has no switch for it: the helper closes them
and opens the panel (`homeShade`), not over apps, not after Alerts, not at a wake [M]. epdsettings 28 runs from `/data` until the next image. The owner has allowed installs of
app and system updates without asking each time.

"The quick setting takes ages to appear" (the owner): 0.95 s from the swipe to the first drawing, that one in GC16. Now the helper starts the panel itself (`OPEN_PANEL started`) and
the engine shows it in DU as soon as its window is up, the quality paint after it: 0.37 to 0.58 s in five of six tries, 0.77 s in one where the DU step was skipped (not looked into) [M].
In build **go103-install-20261224-221421** (epdsettings 29, `go103-steps.sh` step 3), not on the tablet yet.

"It does not working all the time" (the owner, with the above by hand): about 24 swipes on the status bar in the log, 7 opened the panel [M]. In the rest Android's status bar took the touch
before the strip had seen it move 6 dp; now a touch it takes counts as a swipe down unless it went up (`takenSwipe`). Not reproduced with made touches, so **to be confirmed by the owner's finger**
(the strip logs each one: `edge strip: taken away`). And a real finger's panel came 0.4 s later than `input swipe`'s: a screencap for a finger lifted on our own page, here lifted before the page
was there; skipped. Through the touch sensor's node: 18 of 18 opened, first drawing 0.31 to 0.57 s after the engine heard of the swipe (was 0.71 to 1.02 s by the owner's hand) [M]. Sleep and wake 16 of 16. epdsettings 30; the build
221421 lacks this and is not to be installed.

Build **go103-install-20261224-222926** (both Quick Panel fixes, epdsettings 30 from the image, step 3) is installed: every range verified, start confirmed at 85 s [M].
The owner on the panel: "much better"; their two logged swipes were both taken at 0 px and opened it, which confirms the cause of the lost ones.
One swipe in five after that update was drawn without the DU step: the launcher reported itself in front once more in between, and the step gave up. Now it waits that out. Built and
passes the engine tests, **not yet run on the tablet**; for the next build (`out/epdbridge`).

Power off in our menu works, and the tablet starts again after it (the owner). Work stops here for now: [09](09-wrap-up.md).

Build **go103-install-20261224-235701** (all fixes of the review, the new start guard; epdsettings 31, keyboard and reader 6) went on with `install.py edl` and `update`: every range verified,
start confirmed at 86 s, 37 note files identical [M]. Charging while powered off is not tried on the tablet yet.
