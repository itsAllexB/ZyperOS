package com.zyperos.installer

import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.hardware.usb.UsbDevice
import android.hardware.usb.UsbManager
import androidx.core.content.ContextCompat
import eu.depau.etchdroid.massstorage.EtchDroidUsbMassStorageDevice
import eu.depau.etchdroid.utils.ktexts.usbDevice

/**
 * The card reader a write used, kept claimed by the app after the write instead of let go:
 * while its interface is claimed, Android doesn't take the card back, so it doesn't mount it,
 * check it or say it is damaged, and the player can unplug it as it is. The writer hands it over
 * when it is done ([keep]); the next write, or the reader unplugged, lets it go ([release]).
 * The desktop installer ejects the card for the same reason (device.rs).
 */
object CardHold {
    private val held = mutableListOf<EtchDroidUsbMassStorageDevice>()
    private var receiver: BroadcastReceiver? = null
    private var app: Context? = null

    val active: Boolean get() = synchronized(held) { held.isNotEmpty() }

    /** Whether the app keeps the reader of this USB device name */
    fun holds(deviceName: String): Boolean = synchronized(held) { held.any { it.usbDevice.deviceName == deviceName } }

    /** Keeps [device], which the write just used and still holds, claimed */
    fun keep(context: Context, device: EtchDroidUsbMassStorageDevice) {
        val ctx = context.applicationContext
        synchronized(held) {
            held += device
            if (receiver == null) {
                val r = object : BroadcastReceiver() {
                    override fun onReceive(c: Context, i: Intent) {
                        i.usbDevice?.let { gone(it) }
                    }
                }
                ContextCompat.registerReceiver(
                    ctx, r, IntentFilter(UsbManager.ACTION_USB_DEVICE_DETACHED), ContextCompat.RECEIVER_NOT_EXPORTED
                )
                receiver = r
                app = ctx
            }
        }
    }

    private fun gone(device: UsbDevice) {
        val left = synchronized(held) {
            held.filter { it.usbDevice.deviceName == device.deviceName }.forEach {
                it.close()
                held.remove(it)
            }
            held.isNotEmpty()
        }
        if (!left) unregister()
    }

    /** Lets every kept reader go: before another write, which claims its reader itself */
    fun release() {
        synchronized(held) {
            held.forEach { it.close() }
            held.clear()
        }
        unregister()
    }

    private fun unregister() {
        synchronized(held) {
            val r = receiver ?: return
            app?.unregisterReceiver(r)
            receiver = null
            app = null
        }
    }
}
