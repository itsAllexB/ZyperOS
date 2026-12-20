package com.zyperos.installer

import java.util.concurrent.atomic.AtomicBoolean

/**
 * The writer's state, in this process: WorkerService says when a write starts and ends, and
 * nothing outside the app can say it. While it is busy, no image is deleted and no other image is
 * handed to it (Preparer.clean, ZyperHomeActivity).
 */
object Writes {
    val busy = AtomicBoolean(false)

    /**
     * The write the home handed the writer: its words for the writer's screen (the working and
     * finished screens, as the home's), and the steps the track shows done. Null after the app
     * starts again, when the writer's screen says it in fewer words
     */
    @Volatile
    var handed: Handed? = null
}

data class Handed(val plan: Plan, val flow: List<Step>)
