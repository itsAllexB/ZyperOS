package com.zyperos.installer

import android.content.Context
import eu.depau.etchdroid.R
import eu.depau.etchdroid.utils.exception.base.FatalException
import kotlinx.parcelize.Parcelize

/**
 * An Update card for the writer (WorkerService, same process): the image is written from [skip]
 * (its bootloader) through partition [through] (its root), only after the card's own table and
 * boot label say the card is this handheld's ZyperOS card. Known by the image's name: only the
 * image prepared for the update is written this way.
 */
data class UpdateJob(val fileName: String, val skip: Long, val through: Int, val bootLabel: String)

object UpdateRegistry {
    @Volatile
    private var job: UpdateJob? = null

    fun arm(job: UpdateJob) {
        this.job = job
    }

    fun clear() {
        job = null
    }

    fun forFile(fileName: String?): UpdateJob? = job?.takeIf { it.fileName == fileName }
}

/** The card isn't this handheld's ZyperOS card, laid out as the image is: nothing was written */
@Parcelize
class UpdateRefusedException(override val message: String) : FatalException(message) {
    override fun getUiMessage(context: Context): String =
        context.getString(R.string.zy_err_update_refused, message)
}

/** The USB drive is a ZyperOS handheld's Flash Drive, not a card: nothing was written */
@Parcelize
class FlashDriveRefusedException : FatalException("A handheld's Flash Drive") {
    override fun getUiMessage(context: Context): String =
        context.getString(R.string.zy_err_flash_drive)
}
