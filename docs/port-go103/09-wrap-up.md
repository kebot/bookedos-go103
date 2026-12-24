# Wrap-up: BookedOS on the BOOX Go 10.3 (Gen 1), 2026-12-24

The port runs as the only system on one Go 10.3 (`Go103`), installed over USB in place of BOOX. This is source and notes for that tablet. **No system image is
published here, and nobody else has tried it: do not treat it as an installer for your own tablet.** Installing erases the tablet, and a mistake can leave it unable to start.
Go 10.3 Gen 2 and Lumi are different hardware. The name BookedOS is not free for modified builds: see `TRADEMARKS.md` before sharing one.

## What was done

- **System:** a LineageOS 24 (Android 17) base that runs on this older processor, with BOOX's own kernel, drivers and calibration kept as they were.
- **Installer** (`scripts/go103/install.py`): writes only its own ranges, reads everything back, and updates without erasing data. A third start in a row that
  does not confirm itself, or one that takes over 10 minutes, puts the tablet into EDL, a black screen that only a computer with the loader can use. `scripts/go103/test/install_sim.py` tries it on images first.
- **Display engine** (`tools/epdbridge`): a Go 10.3 profile for the 2480x1860 landscape panel, its waveforms and timing, sleep picture and wake.
- **Pen and touch:** pressure, eraser and the fast wet line in Notes.
- **Apps:** Notes, Reader, Feeds, Keyboard, Settings, Clock, Calculator, Files, Weather and Blocker, with layouts for the larger screen.
- **Quick Panel:** opens from the whole status bar and from a swipe down on the home screen; Alerts in it leads to Android's notifications. First drawing 0.3 to 0.6 s after the swipe, 0.7 to 1.0 s before.

On the tablet: build `go103-install-20261224-222926`. Three updates kept all 37 note files; sleep and wake 16 of 16 in the last run; Power off and starting again work.

## Open

| | State |
|---|---|
| Battery | Not measured. `scripts/go103/battery.sh start` in the evening, `stop` in the morning |
| Deep sleep (W10) | Not built; the battery result decides whether it is needed |
| Quick Panel now and then a little late | Fixed in commit 3148743, passes the engine tests, not yet run on the tablet |
| Blocker | Installed; blocking not tested (needs the owner's VPN permission) |
| Reader covers, 5 to a row | Tested without a tablet only |
| Start | The screen stays white for part of the start (about 85 s in all); no picture is shown |
| Display off after 10 s | Android's face-down detector, switched off. Whether this sensor's direction is turned round is not known |
| Engine tests, old suite | 4 of 215 cases fail, the same 4 as before the port |

Left out on purpose: Google services, the online updater, App Setup. Front light and page keys do not exist on this tablet.

Details, measurements and mistakes: [README](README.md) and [08](08-system-layer.md).
