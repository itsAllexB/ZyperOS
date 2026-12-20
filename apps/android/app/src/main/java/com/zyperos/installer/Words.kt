package com.zyperos.installer

import android.content.res.Resources
import java.util.Locale

/**
 * Words for the screen, in the player's language once they are drawn: a string resource and its
 * arguments (which may be words too), a text as it is (a file's name, an error's own message), or
 * words joined with the page's " · ". The pages' rules say what to show with these, so they can
 * be checked without a screen.
 */
sealed interface Words {
    fun resolve(r: Resources): String
}

data class Res(val id: Int, val args: List<Any>) : Words {
    constructor(id: Int, vararg args: Any) : this(id, args.toList())

    override fun resolve(r: Resources): String =
        if (args.isEmpty()) r.getString(id)
        else r.getString(id, *args.map { if (it is Words) it.resolve(r) else it }.toTypedArray())
}

data class Raw(val text: String) : Words {
    override fun resolve(r: Resources) = text
}

data class Joined(val parts: List<Words>) : Words {
    override fun resolve(r: Resources) = parts.joinToString(" · ") { it.resolve(r) }
}

/** Sentences one after another, a space between */
data class Sentences(val parts: List<Words>) : Words {
    override fun resolve(r: Resources) = parts.joinToString(" ") { it.resolve(r) }
}

/** What keeps a step from being complete, as the note under it says it; [warn] in warning's color */
data class Note(val text: Words, val warn: Boolean = false)

/** Decimal, as a card's label is: a 64 GB card reads 64.0 GB, not 59.6 */
fun size(bytes: Long): String = when {
    bytes >= 1_000_000_000_000 -> String.format(Locale.getDefault(), "%.2f TB", bytes / 1e12)
    bytes >= 1_000_000_000 -> String.format(Locale.getDefault(), "%.1f GB", bytes / 1e9)
    else -> String.format(Locale.getDefault(), "%d MB", Math.round(bytes / 1e6))
}

/** Megabytes, whole: the write's "120 of 352 MB" */
fun megabytes(bytes: Long): String = String.format(Locale.getDefault(), "%,d", Math.round(bytes / 1e6))
