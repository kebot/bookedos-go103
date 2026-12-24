// SPDX-License-Identifier: AGPL-3.0-only
package com.bookedos.epdsettings

import android.content.ComponentName
import android.content.Context
import android.content.pm.PackageManager

/** The device the bridge runs on: the word in its device file, "" when there is none. */
private val deviceName: String by lazy { try { java.io.File("/system/etc/epdbridge.device").readText().trim() } catch (_: Exception) { "" } }

val palmaDevice: Boolean get() = deviceName == "palma1"

/**
 * The Boox Go 10.3 (2026-12-24): no front light, and the bridge drives only the panel there. Android keeps the power key,
 * the cover, the lock screen and the wallpaper, so the pages and tiles for those would change nothing.
 */
val go103Device: Boolean get() = deviceName == "go103"

/** The panel entries this device has no hardware for: never shown, not even from a saved list. */
fun absentPanelItems(go103: Boolean): Set<String> = if (go103) setOf(PanelItem.BRIGHTNESS.key, PanelItem.WARMTH.key) else emptySet()

/** The Go 10.3: only the Clean screen tile works there. The others are taken out of Android's tile list. */
fun hideAbsentParts(ctx: Context) {
    if (!go103Device) return
    for (c in listOf(ModeTile::class.java, WarmTile::class.java, BrightTile::class.java, SleepTile::class.java, ScreenshotTile::class.java, PowerTile::class.java, BooxWallpaper::class.java)) try {
        ctx.packageManager.setComponentEnabledSetting(ComponentName(ctx, c), PackageManager.COMPONENT_ENABLED_STATE_DISABLED, PackageManager.DONT_KILL_APP)
    } catch (_: Exception) {}
}
