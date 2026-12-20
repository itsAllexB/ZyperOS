package com.zyperos.installer

import android.content.Context
import android.net.Uri
import com.zyperos.installer.core.ImageSource
import org.tukaani.xz.SeekableFileInputStream
import org.tukaani.xz.SeekableXZInputStream
import java.io.File
import java.io.IOException
import java.io.InputStream

/**
 * Where a card image's bytes come from, and how to find it again from a saved string: the
 * provider that hands the image to the writer runs later than the screen that picked it.
 */
sealed class SourceRef {
    /** An .img.xz in the app's own cache: a download, or a copy of the player's file */
    data class Xz(val path: String) : SourceRef()

    /** A plain .img the player picked, read where it is */
    data class Plain(val uri: String, val size: Long) : SourceRef()

    fun open(context: Context): ImageSource = when (this) {
        is Xz -> XzFileSource(File(path))
        is Plain -> PlainUriSource(context.applicationContext, Uri.parse(uri), size)
    }

    fun save(): String = when (this) {
        is Xz -> "xz\n$path"
        is Plain -> "plain\n$size\n$uri"
    }

    companion object {
        fun load(saved: String): SourceRef? {
            val p = saved.split('\n', limit = 3)
            return when {
                p.size == 2 && p[0] == "xz" -> Xz(p[1])
                p.size == 3 && p[0] == "plain" -> p[1].toLongOrNull()?.let { Plain(p[2], it) }
                else -> null
            }
        }
    }
}

/**
 * An .img.xz, read from any byte: the release's are made with xz -T0, in blocks, so a read past
 * the first unpacks from the block that byte is in. Its size, unpacked, is in its index.
 */
class XzFileSource(private val file: File) : ImageSource {
    private val length: Long = SeekableXZInputStream(SeekableFileInputStream(file)).use { it.length() }

    override fun openAt(offset: Long): InputStream {
        val xz = SeekableXZInputStream(SeekableFileInputStream(file))
        try {
            xz.seek(offset)
        } catch (e: IOException) {
            xz.close()
            throw e
        }
        return xz
    }

    override fun size(): Long = length
}

/** A plain .img the player picked, read through its content URI and skipped to the byte */
class PlainUriSource(private val context: Context, private val uri: Uri, private val length: Long) : ImageSource {
    override fun openAt(offset: Long): InputStream {
        val input = context.contentResolver.openInputStream(uri)
            ?: throw IOException("The image file can't be opened")
        try {
            ImageSource.skipFully(input, offset)
        } catch (e: IOException) {
            input.close()
            throw e
        }
        return input
    }

    override fun size(): Long = length
}
