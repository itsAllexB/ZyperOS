package com.zyperos.installer

import android.app.PendingIntent
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.pm.PackageInfo
import android.content.pm.PackageInstaller
import android.content.pm.PackageManager
import android.content.pm.Signature
import android.os.Build
import android.util.Log
import androidx.core.content.IntentCompat
import androidx.core.content.pm.PackageInfoCompat
import com.zyperos.installer.core.AppUpdate
import com.zyperos.installer.core.CoreException
import com.zyperos.installer.core.InstallerData
import com.zyperos.installer.core.Json
import eu.depau.etchdroid.BuildConfig
import eu.depau.etchdroid.R
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update
import java.io.File
import java.io.IOException
import java.security.MessageDigest

/** Where a newer app is: the header's chip, as the desktop installer's is (app.js, renderUpdate) */
enum class UpdateKind {
    /** A newer app is out, and this one can put it in its own place: Update to 1.1.3 */
    AVAILABLE,

    /** Downloading it, then checking it */
    DOWNLOADING,

    /** Downloaded and checked: Install 1.1.3, and Android asks */
    READY,

    /** Handed to Android, which asks, then puts it in place and ends this app */
    INSTALLING,

    /** It didn't work: the releases page */
    FAILED,

    /** A newer app is out, and this copy can't take it in place: the releases page */
    PAGE,
}

/** What the chip shows: its state, the version, the download's part, and a line under it when that helps */
data class UpdateView(val kind: UpdateKind, val version: String, val part: Float? = null, val note: Words? = null)

/** The chip's words, the desktop's (app.js, renderUpdate) */
fun chipOf(v: UpdateView): Words = when (v.kind) {
    UpdateKind.AVAILABLE -> Res(R.string.zy_update_available, v.version)
    UpdateKind.DOWNLOADING -> {
        val words = Res(R.string.zy_update_downloading, v.version)
        if (v.part == null) words else Joined(listOf(words, Raw("${(v.part * 100).toInt()}%")))
    }
    UpdateKind.READY -> Res(R.string.zy_update_ready, v.version)
    UpdateKind.INSTALLING -> Res(R.string.zy_update_installing, v.version)
    UpdateKind.FAILED -> Res(R.string.zy_update_failed, v.version)
    UpdateKind.PAGE -> Res(R.string.zy_update_page, v.version)
}

/**
 * The app's own updates, as the desktop installer's (apps/installer/src-tauri/src/selfupdate.rs): one
 * look at the repository's latest release on open, and a chip in the header when it carries a
 * newer app ([AppUpdate]). A tap downloads it, checks it against the release's SHA256SUMS, then
 * checks it is this app at that version, signed with this copy's key: Android puts an update in
 * place only over an app signed with the same key, so one that isn't is never handed to it.
 * Then "Install 1.1.3": a tap hands it to Android's PackageInstaller in a session, Android asks
 * whether to update the app (and, the first time, whether this app may install apps), then puts
 * the new one in place, which ends this one. Never while a card is being written, which that
 * would end too.
 *
 * Nothing shows while it looks, when this is the newest app, or when GitHub can't be asked: a
 * notice, never in the way. A test build (signed with a debug key) can't take the release's app
 * in place, so its chip is the releases page.
 */
object SelfUpdate {
    private const val TAG = "ZyperOS"

    private val _view = MutableStateFlow<UpdateView?>(null)
    val view: StateFlow<UpdateView?> = _view.asStateFlow()

    /** Android's question before it puts the new app in place, for the home on screen to show */
    private val _confirm = MutableStateFlow<Intent?>(null)
    val confirm: StateFlow<Intent?> = _confirm.asStateFlow()

    private class Found(val version: String, val release: Release, val asset: ReleaseAsset)

    @Volatile
    private var found: Found? = null

    /** The downloaded app, checked */
    @Volatile
    private var apk: File? = null

    /** The session it was handed to Android in; its answers name it */
    @Volatile
    private var session = -1

    @Volatile
    private var looked = false

    /** Where the download goes: not in the images' folder, which the write's cleaning empties */
    private fun dir(context: Context) = File(context.cacheDir, "app-update")

    fun releasesPage(data: InstallerData) = "https://github.com/${data.repo}/releases/latest"

    /**
     * The look on open, once per start of the app: the repository's latest release, the one
     * System Update and the desktop installer read, whatever release this app writes. An app
     * left from an earlier start is deleted
     */
    fun look(context: Context, data: InstallerData) {
        if (looked) return
        looked = true
        dir(context).listFiles()?.forEach { it.delete() }
        val f = try {
            latest(data)
        } catch (e: Exception) {
            Log.i(TAG, "No look at the latest release: $e")
            null
        } ?: return
        found = f
        _view.value = if (BuildConfig.DEBUG) {
            UpdateView(UpdateKind.PAGE, f.version, note = Res(R.string.zy_update_test_build, f.version))
        } else {
            UpdateView(UpdateKind.AVAILABLE, f.version)
        }
    }

    private fun latest(data: InstallerData): Found? {
        val text = String(
            Releases.fetchBytes("https://api.github.com/repos/${data.repo}/releases/latest", 4L shl 20, "application/vnd.github+json"),
            Charsets.UTF_8,
        )
        val json = Json.obj(Json.parse(text), "the release")
        val assets = Json.list(json["assets"], "assets").map {
            val a = Json.obj(it, "an asset")
            ReleaseAsset(Json.str(a, "name"), Json.str(a, "browser_download_url"), Json.num(a, "size"))
        }
        val tag = Json.str(json, "tag_name")
        val version = AppUpdate.offer(
            data.repo, BuildConfig.VERSION_NAME, tag, json["draft"] == true, json["prerelease"] == true,
            Json.strOrNull(json, "html_url"), assets.map { it.name },
        ) ?: return null
        val asset = assets.first { it.name == AppUpdate.apkName(version) }
        return Found(version, Release(tag, assets), asset)
    }

    /**
     * The new app downloaded against the release's SHA256SUMS, then checked: this app, at that
     * version, newer than this one, signed with this copy's key. Then the chip offers to install
     * it. A download stopped (the app closed meanwhile) leaves the chip as it was
     */
    fun download(context: Context, data: InstallerData) {
        val f = found ?: return
        val v = _view.value ?: return
        // One download at a time: a second tap finds it started
        if (v.kind != UpdateKind.AVAILABLE || !_view.compareAndSet(v, UpdateView(UpdateKind.DOWNLOADING, f.version))) return
        val file = File(dir(context), f.asset.name)
        try {
            val sum = Releases.sumFor(data, f.release, f.asset)
            Releases.download(f.asset, sum, file) { done, total ->
                _view.update { it?.copy(part = if (total > 0) (done.toFloat() / total).coerceIn(0f, 1f) else null) }
            }
            check(context, file, f.version)
            apk = file
            _view.value = UpdateView(UpdateKind.READY, f.version)
        } catch (e: CancellationException) {
            file.delete()
            _view.value = UpdateView(UpdateKind.AVAILABLE, f.version)
            throw e
        } catch (e: Exception) {
            // One that isn't it is never kept
            file.delete()
            Log.w(TAG, "The app's update didn't download: $e")
            _view.value = UpdateView(UpdateKind.FAILED, f.version, note = why(e, f.version))
        }
    }

    /** A check of the download that failed, and its words */
    private class NotIt(val words: Words) : IOException(words.toString())

    private fun why(e: Exception, version: String): Words = when (e) {
        is NotIt -> e.words
        is CoreException -> Res(R.string.zy_update_err_sum, e.detail)
        else -> Raw(e.message ?: e.javaClass.simpleName)
    }

    /**
     * Whether [apk] is this app at [version], newer than this copy and signed with its key, as
     * Android itself reads it. One Android can't read, or whose signers it can't say, is refused
     */
    private fun check(context: Context, apk: File, version: String) {
        val pm = context.packageManager
        // GET_SIGNATURES too: Android 9 reads an archive's certificates only with it
        @Suppress("DEPRECATION")
        var flags = PackageManager.GET_SIGNATURES
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) flags = flags or PackageManager.GET_SIGNING_CERTIFICATES
        val notIt = NotIt(Res(R.string.zy_update_not_it, version))
        val theirs = archiveInfo(pm, apk, flags) ?: throw notIt
        val mine = installedInfo(pm, context.packageName, flags)
        if (theirs.packageName != context.packageName || theirs.versionName != version) throw notIt
        if (PackageInfoCompat.getLongVersionCode(theirs) <= PackageInfoCompat.getLongVersionCode(mine)) throw notIt
        val signers = signersOf(theirs)
        if (signers.isEmpty() || signers != signersOf(mine)) throw NotIt(Res(R.string.zy_update_other_key, version))
    }

    private fun archiveInfo(pm: PackageManager, apk: File, flags: Int): PackageInfo? =
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            pm.getPackageArchiveInfo(apk.path, PackageManager.PackageInfoFlags.of(flags.toLong()))
        } else {
            @Suppress("DEPRECATION")
            pm.getPackageArchiveInfo(apk.path, flags)
        }

    private fun installedInfo(pm: PackageManager, name: String, flags: Int): PackageInfo =
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            pm.getPackageInfo(name, PackageManager.PackageInfoFlags.of(flags.toLong()))
        } else {
            @Suppress("DEPRECATION")
            pm.getPackageInfo(name, flags)
        }

    /** The certificates an app is signed with now, as SHA-256 sums: its current signers, never past ones */
    private fun signersOf(info: PackageInfo): Set<String> {
        val current: Array<Signature>? =
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) info.signingInfo?.apkContentsSigners else null
        @Suppress("DEPRECATION")
        val now = current ?: info.signatures
        return now.orEmpty().map { s ->
            MessageDigest.getInstance("SHA-256").digest(s.toByteArray()).joinToString("") { "%02x".format(it) }
        }.toSet()
    }

    /**
     * The checked app handed to Android in an install session. Android answers [SelfUpdateReceiver]:
     * first its question for the player, which the home shows ([confirm]), then how it ended.
     * Refused while a card is being written: putting the app in place ends it, and the write
     */
    fun install(context: Context) {
        val f = found ?: return
        val file = apk ?: return
        val v = _view.value ?: return
        if (v.kind != UpdateKind.READY) return
        if (Writes.busy.get()) {
            _view.value = UpdateView(UpdateKind.READY, f.version, note = Res(R.string.zy_update_busy))
            return
        }
        // One session at a time: a second tap finds it handed over
        if (!_view.compareAndSet(v, UpdateView(UpdateKind.INSTALLING, f.version))) return
        val installer = context.packageManager.packageInstaller
        val params = PackageInstaller.SessionParams(PackageInstaller.SessionParams.MODE_FULL_INSTALL).apply {
            setAppPackageName(context.packageName)
            setSize(file.length())
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) setInstallReason(PackageManager.INSTALL_REASON_USER)
        }
        var id = -1
        try {
            id = installer.createSession(params)
            installer.openSession(id).use { s ->
                file.inputStream().use { input ->
                    s.openWrite("base.apk", 0, file.length()).use { out ->
                        input.copyTo(out, 1 shl 16)
                        s.fsync(out)
                    }
                }
                // Explicit, to a receiver no other app can reach; mutable, for Android's answer
                val answer = Intent(context, SelfUpdateReceiver::class.java).setPackage(context.packageName)
                val mutable = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) PendingIntent.FLAG_MUTABLE else 0
                val sender = PendingIntent.getBroadcast(context, id, answer, PendingIntent.FLAG_UPDATE_CURRENT or mutable).intentSender
                session = id
                s.commit(sender)
            }
        } catch (e: Exception) {
            Log.w(TAG, "The app's update couldn't be handed to Android: $e")
            if (id >= 0) runCatching { installer.abandonSession(id) }
            session = -1
            _view.value = UpdateView(UpdateKind.FAILED, f.version, note = why(e, f.version))
        }
    }

    /** Android's answer for the session ([SelfUpdateReceiver]) */
    fun answer(intent: Intent) {
        if (intent.getIntExtra(PackageInstaller.EXTRA_SESSION_ID, -1) != session || session < 0) return
        val f = found ?: return
        when (val status = intent.getIntExtra(PackageInstaller.EXTRA_STATUS, PackageInstaller.STATUS_FAILURE)) {
            PackageInstaller.STATUS_PENDING_USER_ACTION -> {
                val ask = IntentCompat.getParcelableExtra(intent, Intent.EXTRA_INTENT, Intent::class.java)
                if (ask != null) {
                    _confirm.value = ask
                } else {
                    session = -1
                    _view.value = UpdateView(UpdateKind.FAILED, f.version, note = Raw("PackageInstaller asked nothing"))
                }
            }
            // Put in place: Android ends this app as it does, so this is seldom seen
            PackageInstaller.STATUS_SUCCESS -> {
                session = -1
                _view.value = null
            }
            // The player said no to Android's question: still offered
            PackageInstaller.STATUS_FAILURE_ABORTED -> {
                session = -1
                _view.value = UpdateView(UpdateKind.READY, f.version)
            }
            else -> {
                session = -1
                val said = intent.getStringExtra(PackageInstaller.EXTRA_STATUS_MESSAGE) ?: "PackageInstaller status $status"
                Log.w(TAG, "The app's update wasn't put in place: $said")
                _view.value = UpdateView(UpdateKind.FAILED, f.version, note = Raw(said))
            }
        }
    }

    /** The home showed Android's question */
    fun asked() {
        _confirm.value = null
    }

    /**
     * A card began to be written before Android's question was shown: the session is dropped,
     * and the install offered again for after the write
     */
    fun hold(context: Context) {
        val f = found ?: return
        _confirm.value = null
        if (session >= 0) runCatching { context.packageManager.packageInstaller.abandonSession(session) }
        session = -1
        _view.value = UpdateView(UpdateKind.READY, f.version, note = Res(R.string.zy_update_busy))
    }

    /**
     * The home on screen again: a session Android dropped without an answer (its question
     * closed some way that says nothing) is offered again
     */
    fun resumed(context: Context) {
        val f = found ?: return
        if (_view.value?.kind != UpdateKind.INSTALLING || _confirm.value != null || session < 0) return
        if (context.packageManager.packageInstaller.getSessionInfo(session) == null) {
            session = -1
            _view.value = UpdateView(UpdateKind.READY, f.version)
        }
    }
}

/**
 * Android's answers for the app's own update session (SelfUpdate.install). Not exported: only
 * Android, through the session's PendingIntent, and this app reach it, so the question it passes
 * on to the home is always Android's own.
 */
class SelfUpdateReceiver : BroadcastReceiver() {
    override fun onReceive(context: Context, intent: Intent) = SelfUpdate.answer(intent)
}
