package com.zyperos.installer

import android.content.Context
import com.zyperos.installer.core.InstallerData

/**
 * The installers' shared data, installer-data.json in the app's assets (tools/installer-data.py
 * writes it from the repository's sources), read once.
 */
object ZyperData {
    private const val FILE = "installer-data.json"

    @Volatile
    private var data: InstallerData? = null

    fun get(context: Context): InstallerData =
        data ?: synchronized(this) {
            data ?: InstallerData.parse(
                context.applicationContext.assets.open(FILE).bufferedReader(Charsets.UTF_8).use { it.readText() }
            ).also { data = it }
        }
}
