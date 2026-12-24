// SPDX-License-Identifier: AGPL-3.0-only
package com.bookedos.epdsettings

import android.content.ComponentName
import android.content.Context
import android.content.pm.PackageManager

/** The device the bridge runs on: the word in its device file, "" when there is none. */
private val deviceName: String by lazy { try { java.io.File("/system/etc/epdbridge.device").readText().trim() } catch (_: Exception) { "" } }

val palmaDevice: Boolean get() = deviceName == "palma1"

/**
 * The Boox Go 10.3 (2026-12-24): no front light and no side buttons. Android keeps the power key, the cover, the lock screen
 * and the wallpaper, so the pages for those would change nothing; the bridge does what the Quick Panel and the tiles ask
 * (go103_event_kind in the daemon).
 */
val go103Device: Boolean get() = deviceName == "go103"

/** The panel entries this device has no hardware for: never shown, not even from a saved list. */
fun absentPanelItems(go103: Boolean): Set<String> = if (go103) setOf(PanelItem.BRIGHTNESS.key, PanelItem.WARMTH.key) else emptySet()

/**
 * What a swipe down on the status bar asks for. The Go 10.3: the Quick Panel from its whole width (notifications are the panel's
 * own button), and nothing again within 1.5 s: the panel takes a moment to draw, and a second swipe laid Android's list over it
 * (2026-12-24). Elsewhere: the right half the Quick Panel, the left half notifications.
 */
fun stripSwipe(go103: Boolean, right: Boolean, sincePanelMs: Long): String? = when {
    go103 -> if (sincePanelMs < 1500) null else "OPEN_PANEL"
    right -> "OPEN_PANEL"
    else -> "OPEN_SHADE"
}

/**
 * Android took a touch away from the strip: was it a swipe down? The Go 10.3: yes, unless the finger went up. Its status bar takes a finger's
 * swipe before the strip has seen it move (2026-12-24: 17 of the owner's 24 swipes were lost). Elsewhere: once it has moved 6 dp.
 */
fun takenSwipe(go103: Boolean, down: Float, density: Float, across: Float = 0f, heldMs: Long = 0, finger: Boolean = true): Boolean =
    if (!go103) down > 6f * density
    else finger && heldMs < 600 && down > -2f * density && kotlin.math.abs(across) <= maxOf(down, 24f * density)   // not a resting hand, not a swipe to the side

/**
 * The launcher's task bar, not its home screen: the Go 10.3 has one, it changes over any app when a keyboard comes up, and its
 * window event made the home screen the app in front for this app and the display service (2026-12-24, found on the tablet).
 */
fun launcherBar(go103: Boolean, launcher: Boolean, cls: String): Boolean = go103 && launcher && cls.startsWith("android.")

/** A keyboard's window, by the display service's own rule: it is never the app in front. */
fun imeWindow(pkg: String, cls: String): Boolean = ("inputmethod" in pkg || ".ime" in pkg || "keyboard" in pkg) && "Activity" !in cls

/** Android's notifications came up on the Go 10.3: is the Quick Panel to take their place? Over the home screen, not asked for with Alerts, not at a wake. */
fun replaceShade(overHome: Boolean, sinceAlertsMs: Long, sinceScreenMs: Long): Boolean = overHome && sinceAlertsMs > 3000 && sinceScreenMs > 2000

/** Left, top, right, bottom of the "Close all" pill: 24 dp under the lowest card, centred, never into the 72 dp of the task bar. */
fun closeAllUnder(cardsBottom: Int, w: Int, h: Int, density: Float): IntArray {
    val pw = (160 * density).toInt(); val ph = (48 * density).toInt()
    val top = minOf(cardsBottom + (24 * density).toInt(), h - (72 * density).toInt() - ph)
    return intArrayOf((w - pw) / 2, top, (w + pw) / 2, top + ph)
}

/** The Go 10.3: the light tiles and the wallpaper are taken out of Android's lists; the other tiles, off in the first builds, are back. */
fun hideAbsentParts(ctx: Context) {
    if (!go103Device) return
    val off = listOf(WarmTile::class.java, BrightTile::class.java, BooxWallpaper::class.java)
    for (c in off + listOf(ModeTile::class.java, SleepTile::class.java, ScreenshotTile::class.java, PowerTile::class.java)) try {
        ctx.packageManager.setComponentEnabledSetting(ComponentName(ctx, c), if (c in off) PackageManager.COMPONENT_ENABLED_STATE_DISABLED else PackageManager.COMPONENT_ENABLED_STATE_DEFAULT, PackageManager.DONT_KILL_APP)
    } catch (_: Exception) {}
}
