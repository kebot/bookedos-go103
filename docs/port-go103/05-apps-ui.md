# 05 Apps and interface

Reviewed 2026-12-24; what the review changed is in [07](07-review-log.md).

## Facts
- 1860x2480 is 992 x 1323 dp at density 300, or 875 x 1167 dp at 340. The Go 7 is 595 x 791 dp at 340. Either way it crosses Android's 600 and 840 dp breakpoints.
- Apps already draw in plain dp; there is no scaling to remove [R]. At 300 everything is **12 % smaller** than on the Go 7; at 340 it is the same physical size.
- `dp()` truncates: a 1 dp line is 2 px at 340 but 1 px at 300 [R].
- Reader and Notes send **pixels** (`epd_page`, `epd_dry`) as well as rectangles [R].
- All of this assumes Android reports a portrait 1860x2480 natural display. Check `dumpsys display` on the new system first.

## Tasks, in order
| ID | Do | Where | Done when |
|---|---|---|---|
| U1 | **Choose density** (300 or 340) from two mock-ups on the panel; 02 I8 and 03 E18 follow it. Start at stock's 300 | owner looks at both | One number, used everywhere |
| U2 | One small dependency-free module for device facts (light, page keys, pen, name). Size comes from the display, not a file. Agree the file format with E1/E2; the first word stays readable by today's daemon | new module used by E-Ink Settings, Reader, Notes, Clock; replaces `palma1` checks in `EinkEventService.kt:327`, `MainActivity.kt:841`, `QuickPanelActivity.kt:284` | No device-name checks left in apps |
| U3 | Panel requests: shared test vectors for 4 rotations, including `pad_rect` and a small asymmetric bitmap | 4 copies: reader `EpdBridgeBackend.kt:434`, `NoteCanvasView.kt:1165`, clock `Panel.kt:157`, `DaemonRegion.kt:172`; plus Notes `requestScreenClean` | Same vectors pass in Kotlin and in the C host tests (E3) |
| U4 | Overlay audit against the **new base**: target packages, resource names, IDs. Relink each overlay with that base's own APKs; generate overlay config from what is installed | `overlays/`, `tools/a17-overlay-build.sh`, `overlays/config` | Boots with zero overlays, then each added alone. An immutable overlay listed but missing kills zygote [R] |
| U5 | Art: 6 PNGs, 2 PGMs, `WALLPAPER_MAX` 2048 → 2480, square wallpapers 2480x2480. Ship together with E16, because the daemon compares the screen with its own copy | `UserPictures.kt:26-28`, `WallpaperReceiver.kt:37`, epdsettings `res/raw` | Sleep, power-off and restart pictures full screen, upright, not upscaled |
| U6 | Hide absent hardware in the panel layout **and in saved layouts**: brightness, warmth, side-button settings, button diagram, alarm page buttons, their Quick Settings tiles, Go 7 drawings. Keep key handlers for Bluetooth page-turners | `PanelLayout.kt:13`, `Tiles.kt:78,101`, `MainActivity.kt:416,474,844`, `QuickAdjustActivity.kt:49`, `SettingsSheet.kt:61`, daemon first-boot tiles `epdbridge.c:6885` | No dead control |
| U7 | Large-screen behaviour: taskbar on/off, two-pane Settings on/off, launcher workspace for the grid actually chosen (only 4x5, 5x5, 5x6, 5x7 are overlaid today), "Close all" position, shade, rotation, one portrait-only third-party app | launcher and SystemUI overlays, `EinkEventService.kt` | Written decision and a photo of each on the panel |
| U8 | Wide layouts: shelf columns (fixed at 3), settings width, line length | `LibraryActivity.kt:910` and others | Mock approved, then built |
| U9 | Screenshot tests also at the new size | 37 files under `apps/` use `w595dp`; E-Ink Settings, Files and Keyboard have none, so write them | Both sizes pass |
| U10 | Notes: **keep 1264x1680 page units** so old notes stay in proportion (they already scale to the view, 1.47x). Native units only after page size is stored per notebook, missing = 1264x1680 | `Page.kt:279`, `NoteCanvasView.kt:326`, `PageExport.kt` | Go 7 note and new note both open full width; ink width and `epd_dry` alignment right at 1.47x |
| U11 | Keyboard: full width gives about 15.7 mm keys (Go 7: 10.6). Accept for the first version, then cap at 1100-1400 px, centred, docked or split | `Geometry.kt` (`place` has no maximum width) | Keys 9-12 mm after the second step |
| U12 | Line weight if density 300 is chosen: minimum 2 px for rules | `Design.kt:179` reader, `:113` notes | Hairlines visible on the panel |
| U13 | Move the owner's BOOX notes and books in | appsetup, files | Owner's own files open |
| U14 | Two-page landscape, large PDF pages, margins | reader | Mock approved first |
| U15 | Cosmetic: cover thumbnail size, Feeds image width 1200 → panel width, toast band above a taskbar | `Importer.kt:219`, `Sanitize.kt:514`, `PanelClean.kt:70` | Looks right |
| U16 | Google sign-in and store, only if D4 = yes | image | Works; memory use recorded on 4 GB |

### The look (2026-12-24, on trial 2)

`scripts/go103/files/go103-look.sh` sets it at the first start; `go103-look.sh off` takes the colours and the launcher overlay away again.

- Colours: 15 fabricated overlays (`com.android.shell:bk_*`), white backgrounds for Settings, app list, shade and Recents, menu
  buttons #e6e6e6, app symbols black on white. They live on /data and can be switched off while Android runs. No framework
  overlay is in the image (U4). The app list's grey was `system_accent2_200`, the shade's `shade_panel_fallback`.
- Icons: the launcher's own settings (`content://com.android.launcher3.grid_control`: `shape`, `icon_themed`) and
  `pref_allapps_themed_icons` in its preferences.
- `overlays/booxos-launcher-go103` (shapes of the Go 7 overlay, a six-app bottom row for the 6x5 grid) is in the image but not
  static; the script enables it after the start. Seen working in trial 3. (An overlay installed later needs the base's own signature.)
