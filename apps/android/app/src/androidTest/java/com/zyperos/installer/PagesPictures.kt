package com.zyperos.installer

import android.graphics.Bitmap
import androidx.compose.material3.MaterialTheme
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.graphics.asAndroidBitmap
import androidx.compose.ui.test.captureToImage
import androidx.compose.ui.test.junit4.createComposeRule
import androidx.compose.ui.test.onRoot
import androidx.test.platform.app.InstrumentationRegistry
import com.zyperos.installer.ui.Actions
import com.zyperos.installer.ui.FinishedPage
import com.zyperos.installer.ui.InstallerScreen
import com.zyperos.installer.ui.Posters
import com.zyperos.installer.ui.Working
import com.zyperos.installer.ui.WorkingView
import com.zyperos.installer.ui.WriteStep
import com.zyperos.installer.ui.ZyColors
import com.zyperos.installer.ui.finishedOf
import com.zyperos.installer.ui.stepsOf
import com.zyperos.installer.ui.subOf
import com.zyperos.installer.ui.titleOf
import com.zyperos.installer.ui.zyColorScheme
import com.zyperos.installer.ui.zyTypography
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.safeDrawingPadding
import androidx.compose.ui.Modifier
import com.zyperos.installer.ui.Header
import com.zyperos.installer.ui.WriteTrack
import eu.depau.etchdroid.R
import org.junit.Rule
import org.junit.Test
import java.io.File

/**
 * Pictures of every page, from made-up states as the desktop page's demo() has them (its cards,
 * its release), for a look at the pages beside the desktop's: each one a PNG in the test's
 * additional output, which Gradle copies to
 * app/build/outputs/connected_android_test_additional_output/ when the test ends. Nothing is
 * checked here; the pages' rules are PagesTest's.
 */
class PagesPictures {
    @get:Rule
    val compose = createComposeRule()

    private val context = InstrumentationRegistry.getInstrumentation().targetContext
    private val data = ZyperData.get(context)
    private val pages = Pages(data)

    private val reader = Reader("usb1", "USB3.0 CRW -SD", allowed = true,
        card = CardInfo(31_914_983_424, device = "pixel2", started = true, label = "ZYPEROS"))
    private val other = Reader("usb2", "Generic USB Reader")
    private val release = ReleaseInfo("0.1.0", data.handhelds.map { it.id }.toSet(), Release("v0.1.0", emptyList()))

    private fun base(device: String = "pixel2", r: Reader = reader): UiState {
        val s = pages.setDevice(UiState(release = release), device)
        return pages.cardChanged(pages.readersChanged(s.copy(step = Step.CARD), listOf(r, other)).copy(cardKey = r.key))
    }

    /** On [step], having come to it through the steps before it, as the desktop page's walk-through does */
    private fun on(s: UiState, step: Step) = s.copy(step = step, reached = step.ordinal)

    private fun save(name: String) {
        val bitmap: Bitmap = compose.onRoot().captureToImage().asAndroidBitmap()
        val out = InstrumentationRegistry.getArguments().getString("additionalTestOutputDir")
            ?: context.externalMediaDirs.first().path
        val dir = File(out, "pictures").apply { mkdirs() }
        File(dir, "$name.png").outputStream().use { bitmap.compress(Bitmap.CompressFormat.PNG, 100, it) }
    }

    @Test
    fun everyPage() {
        val posters = Posters.load(context)
        var state by mutableStateOf(UiState())
        var dark by mutableStateOf(false)
        var writer by mutableStateOf<WorkingView?>(null)
        var writerEnd by mutableStateOf<Finished?>(null)
        var updateChip by mutableStateOf<UpdateView?>(null)
        compose.setContent {
            val z = if (dark) ZyColors.Dark else ZyColors.Light
            MaterialTheme(colorScheme = zyColorScheme(dark), typography = zyTypography()) {
              Box(Modifier.fillMaxSize().background(z.ground).safeDrawingPadding()) {
                val w = writer
                val e = writerEnd
                if (w != null || e != null) {
                    // The writer's screen, as ProgressActivity draws it
                    Column(Modifier.fillMaxSize().background(z.ground)) {
                        Header(z, "1.1.2", object : Actions {})
                        WriteTrack(z, pages.flow(state))
                        if (w != null) Working(z, w, object : Actions {}) else FinishedPage(z, finishedOf(e!!), object : Actions {})
                    }
                } else {
                    InstallerScreen(state, pages, z, object : Actions {}, "1.1.2", posters, updateChip)
                }
              }
            }
        }
        fun shot(name: String, s: UiState) {
            writer = null
            writerEnd = null
            state = s
            compose.waitForIdle()
            save(name)
        }

        val update = base()
        shot("01-device", UiState(release = release, readers = listOf(reader, other)))
        shot("01-device-chosen", on(update, Step.DEVICE))
        shot("02-card", on(update, Step.CARD))
        shot("02-card-none", on(update.copy(readers = emptyList(), cardKey = null), Step.CARD))
        shot("03-action", on(update, Step.ACTION))
        val fresh = update.copy(action = Action.FRESH)
        shot("03-action-erase", on(fresh, Step.ACTION))
        val r36s = base("r36s", reader.copy(card = CardInfo(31_914_983_424, device = "r36s", started = false))).copy(action = Action.FRESH)
        shot("04-board", on(r36s, Step.BOARD))
        shot("05-source", on(update, Step.SOURCE))
        shot("06-extras", on(update, Step.EXTRAS))
        shot("07-systems", on(fresh.copy(systemsOff = setOf("N64", "PSP", "DC")), Step.SYSTEMS))
        shot("08-review-update", on(update, Step.REVIEW))
        val erase = on(fresh, Step.REVIEW)
        shot("08-review-erase", erase.copy(eraseFor = pages.eraseKey(pages.selected(erase))))
        val plan = pages.plan(update)!!
        shot("09-working", on(update, Step.REVIEW).copy(screen = Screen.WORKING, work = Work(plan, Stage.DOWNLOAD, 30_000_000, 74_000_000)))
        // The writer's screen, writing
        state = on(update, Step.REVIEW)
        writer = WorkingView(
            titleOf(plan), subOf(plan), stepsOf(plan), WriteStep.WRITE, 0.42f,
            Joined(listOf(Res(R.string.zy_phase_bytes, Res(R.string.zy_phase_writing), "148", "352"),
                Res(R.string.zy_phase_speed, "12.4"), Res(R.string.zy_eta_s, 20))),
            Res(R.string.zy_detail_write_update),
        )
        compose.waitForIdle()
        save("09-working-write")
        writer = null
        writerEnd = Finished(true, plan = plan)
        compose.waitForIdle()
        save("10-finished")
        writerEnd = Finished(false, wrote = false, plan = plan, message = Raw("The card stopped answering while it was written (Input/output error). Try another reader or card."))
        compose.waitForIdle()
        save("10-finished-failed")
        // The app's own update: the header's chip in each of its states
        val chips = listOf(
            "11-update-available" to UpdateView(UpdateKind.AVAILABLE, "1.1.3"),
            "11-update-downloading" to UpdateView(UpdateKind.DOWNLOADING, "1.1.3", part = 0.42f),
            "11-update-ready" to UpdateView(UpdateKind.READY, "1.1.3"),
            "11-update-busy" to UpdateView(UpdateKind.READY, "1.1.3", note = Res(R.string.zy_update_busy)),
            "11-update-failed" to UpdateView(UpdateKind.FAILED, "1.1.3", note = Res(R.string.zy_update_other_key, "1.1.3")),
            "11-update-page" to UpdateView(UpdateKind.PAGE, "1.1.3", note = Res(R.string.zy_update_test_build, "1.1.3")),
        )
        for ((name, chip) in chips) {
            updateChip = chip
            shot(name, on(update, Step.CARD))
        }
        updateChip = null
        dark = true
        shot("dark-01-device", on(update, Step.DEVICE))
        shot("dark-08-review-erase", erase.copy(eraseFor = pages.eraseKey(pages.selected(erase))))
    }
}
