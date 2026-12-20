package com.zyperos.installer

import android.content.Context
import android.hardware.usb.UsbManager
import com.zyperos.installer.core.Inquiry
import eu.depau.etchdroid.massstorage.UsbMassStorageDeviceDescriptor
import eu.depau.etchdroid.utils.exception.MissingPermissionException
import java.io.IOException
import kotlin.random.Random

/**
 * What a USB drive says it is: its SCSI INQUIRY's vendor, asked over its own bulk endpoints
 * before the write claims it (com.zyperos.installer.core.Inquiry). A ZyperOS handheld's Flash
 * Drive says ZyperOS, and the writer refuses it: an image written there lands inside the
 * card's ZYPEROS partition, and the card no longer starts.
 */
object FlashDrive {
    private const val TIMEOUT_MS = 5000

    fun vendorOf(context: Context, drive: UsbMassStorageDeviceDescriptor): String {
        val usb = context.getSystemService(Context.USB_SERVICE) as UsbManager
        val device = drive.usbDevice
        if (!usb.hasPermission(device)) throw MissingPermissionException()
        val itf = drive.usbInterface ?: throw IOException("The USB drive has no storage interface")
        val inEp = drive.inEndpoint ?: throw IOException("The USB drive has no endpoint in")
        val outEp = drive.outEndpoint ?: throw IOException("The USB drive has no endpoint out")
        val conn = usb.openDevice(device) ?: throw IOException("The USB drive can't be opened")
        try {
            if (!conn.claimInterface(itf, true)) throw IOException("The USB drive is in use")
            try {
                val tag = Random.nextInt()
                val cbw = Inquiry.commandBlock(tag, 0)
                if (conn.bulkTransfer(outEp, cbw, cbw.size, TIMEOUT_MS) != cbw.size) {
                    throw IOException("The USB drive didn't take the question what it is")
                }
                val answer = ByteArray(Inquiry.LENGTH)
                val got = conn.bulkTransfer(inEp, answer, answer.size, TIMEOUT_MS)
                val csw = ByteArray(Inquiry.CSW_LENGTH)
                val status = conn.bulkTransfer(inEp, csw, csw.size, TIMEOUT_MS)
                if (got < 0 || !Inquiry.passed(csw, status, tag)) throw IOException("The USB drive didn't say what it is")
                return Inquiry.vendor(answer, got) ?: throw IOException("The USB drive's answer is too short")
            } finally {
                conn.releaseInterface(itf)
            }
        } finally {
            conn.close()
        }
    }
}
