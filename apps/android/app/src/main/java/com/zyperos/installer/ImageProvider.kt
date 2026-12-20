package com.zyperos.installer

import android.content.ContentProvider
import android.content.ContentValues
import android.content.Context
import android.database.Cursor
import android.database.MatrixCursor
import android.net.Uri
import android.os.ParcelFileDescriptor
import android.provider.OpenableColumns
import android.system.ErrnoException
import android.system.OsConstants
import android.util.Log
import java.io.File
import java.io.FileInputStream
import java.io.FileNotFoundException
import java.io.FileOutputStream
import java.io.IOException

/**
 * The image the writer reads, as a plain image of a known size: its first bytes from the head
 * Preparer made (the boot partition with the closed files and the board line in it), then the
 * rest read from its source, an .img.xz unpacked on the way or the player's .img, from the byte
 * after the head. Nothing past the boot partition is unpacked on the phone. Each open is a
 * stream of its own: the writer opens it once to write the card and once to read it back.
 */
class ImageProvider : ContentProvider() {

    data class Served(val head: File, val headLen: Long, val size: Long, val name: String, val source: SourceRef)

    companion object {
        private const val TAG = "ZyperImageProvider"
        private const val PREFS = "zyper_served"

        fun authority(ctx: Context) = ctx.packageName + ".zyperimage"

        /** Makes [s] the image the writer reads, and gives the URI to hand it */
        fun serve(ctx: Context, s: Served): Uri {
            ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit()
                .putString("head", s.head.path).putLong("headLen", s.headLen).putLong("size", s.size)
                .putString("name", s.name).putString("source", s.source.save())
                .commit()
            return Uri.Builder().scheme("content").authority(authority(ctx)).appendPath(s.name).build()
        }

        /** The image is handed to no one: a card was written and read back with it */
        fun clear(ctx: Context) {
            ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit().clear().commit()
        }

        fun served(ctx: Context): Served? {
            val p = ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
            val head = File(p.getString("head", null) ?: return null)
            val source = SourceRef.load(p.getString("source", null) ?: return null) ?: return null
            val s = Served(head, p.getLong("headLen", -1), p.getLong("size", -1), p.getString("name", null) ?: return null, source)
            return s.takeIf { it.headLen in 1..it.size && head.isFile && head.length() == it.headLen }
        }
    }

    override fun onCreate() = true

    private fun current(): Served = served(context!!) ?: throw FileNotFoundException("No image to serve")

    override fun query(uri: Uri, projection: Array<out String>?, selection: String?, args: Array<out String>?, sort: String?): Cursor {
        val s = current()
        val cols = projection?.filter { it == OpenableColumns.DISPLAY_NAME || it == OpenableColumns.SIZE }?.toTypedArray()
            ?.takeIf { it.isNotEmpty() } ?: arrayOf(OpenableColumns.DISPLAY_NAME, OpenableColumns.SIZE)
        return MatrixCursor(cols, 1).apply {
            addRow(cols.map { if (it == OpenableColumns.SIZE) s.size else s.name })
        }
    }

    override fun getType(uri: Uri) = "application/octet-stream"

    /** Whether [e] is the reader having closed its end: the writer stopped reading (a cancel, a reader pulled out) */
    private fun readerGone(e: IOException): Boolean =
        generateSequence<Throwable>(e) { it.cause }.any { it is ErrnoException && it.errno == OsConstants.EPIPE }

    override fun openFile(uri: Uri, mode: String): ParcelFileDescriptor {
        if (mode != "r") throw FileNotFoundException("Read only")
        val s = current()
        val ctx = context!!.applicationContext
        val (read, write) = ParcelFileDescriptor.createReliablePipe()
        Thread({
            // null when the whole image went out, or the reader stopped reading it (a cancel, a
            // reader pulled out); else why it couldn't, for the reader to see
            val failed: String? = try {
                stream(s, ctx, FileOutputStream(write.fileDescriptor))
                null
            } catch (e: IOException) {
                if (readerGone(e)) {
                    Log.i(TAG, "The writer stopped reading the image")
                    null
                } else {
                    Log.w(TAG, "Serving the image failed", e)
                    e.message ?: "The image can't be read"
                }
            } catch (e: OutOfMemoryError) {
                Log.e(TAG, "Out of memory while unpacking the image", e)
                "Not enough memory to unpack this image on the phone"
            }
            try {
                if (failed == null) write.close() else write.closeWithError(failed)
            } catch (e: IOException) {
                Log.w(TAG, "Closing the image's stream failed; its reader has gone", e)
            }
        }, "ZyperOS image stream").start()
        return read
    }

    /** The head, then the rest from its source, every byte of the image */
    private fun stream(s: Served, ctx: Context, out: FileOutputStream) {
        val buf = ByteArray(1 shl 20)
        var sent = 0L
        FileInputStream(s.head).use { h ->
            while (true) {
                val n = h.read(buf)
                if (n < 0) break
                out.write(buf, 0, n)
                sent += n
            }
        }
        s.source.open(ctx).openAt(s.headLen).use { rest ->
            while (true) {
                val n = rest.read(buf)
                if (n < 0) break
                out.write(buf, 0, n)
                sent += n
            }
        }
        if (sent != s.size) throw IOException("The image is $sent bytes, not ${s.size}")
    }

    override fun insert(uri: Uri, values: ContentValues?): Uri? = null
    override fun delete(uri: Uri, selection: String?, selectionArgs: Array<out String>?) = 0
    override fun update(uri: Uri, values: ContentValues?, selection: String?, selectionArgs: Array<out String>?) = 0
}
