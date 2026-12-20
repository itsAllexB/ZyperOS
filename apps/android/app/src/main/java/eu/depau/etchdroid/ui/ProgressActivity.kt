package eu.depau.etchdroid.ui

import android.Manifest.permission
import android.app.NotificationManager
import android.app.PendingIntent
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.hardware.usb.UsbDevice
import android.hardware.usb.UsbManager
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.provider.Settings
import android.util.Log
import android.widget.Toast
import androidx.activity.compose.BackHandler
import androidx.activity.compose.setContent
import androidx.activity.result.contract.ActivityResultContracts
import androidx.activity.viewModels
import androidx.compose.foundation.background
import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.safeDrawingPadding
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.dp
import androidx.lifecycle.LifecycleOwner
import androidx.lifecycle.withStarted
import androidx.localbroadcastmanager.content.LocalBroadcastManager
import com.zyperos.installer.Action
import com.zyperos.installer.Finished
import com.zyperos.installer.Raw
import com.zyperos.installer.Res
import com.zyperos.installer.Writes
import com.zyperos.installer.ZyperHomeActivity
import com.zyperos.installer.megabytes
import com.zyperos.installer.ui.Actions
import com.zyperos.installer.ui.FinishedPage
import com.zyperos.installer.ui.FinishedView
import com.zyperos.installer.ui.Header
import com.zyperos.installer.ui.Link
import com.zyperos.installer.ui.Working
import com.zyperos.installer.ui.WorkingView
import com.zyperos.installer.ui.WriteStep
import com.zyperos.installer.ui.WriteTrack
import com.zyperos.installer.ui.ZyColors
import com.zyperos.installer.ui.bytesPhase
import com.zyperos.installer.ui.finishedOf
import com.zyperos.installer.ui.stepsOf
import com.zyperos.installer.ui.subOf
import com.zyperos.installer.ui.titleOf
import com.zyperos.installer.ui.zyColorScheme
import com.zyperos.installer.ui.zyTypography
import androidx.compose.material3.MaterialTheme
import eu.depau.etchdroid.AppSettings
import eu.depau.etchdroid.BuildConfig
import eu.depau.etchdroid.Intents
import eu.depau.etchdroid.R
import eu.depau.etchdroid.getStartJobIntent
import eu.depau.etchdroid.massstorage.EtchDroidUsbMassStorageDevice.Companion.isMassStorageDevice
import eu.depau.etchdroid.massstorage.UsbMassStorageDeviceDescriptor
import eu.depau.etchdroid.massstorage.doesNotMatch
import eu.depau.etchdroid.plugins.telemetry.Telemetry
import eu.depau.etchdroid.service.WorkerService
import eu.depau.etchdroid.ui.composables.KeepScreenOn
import eu.depau.etchdroid.ui.composables.ReconnectUsbDriveDialog
import eu.depau.etchdroid.utils.broadcastReceiver
import eu.depau.etchdroid.utils.exception.base.FatalException
import eu.depau.etchdroid.utils.exception.base.RecoverableException
import eu.depau.etchdroid.utils.ktexts.activity
import eu.depau.etchdroid.utils.ktexts.registerExportedReceiver
import eu.depau.etchdroid.utils.ktexts.requestUsbPermission
import eu.depau.etchdroid.utils.ktexts.startForegroundServiceCompat
import eu.depau.etchdroid.utils.ktexts.toast
import eu.depau.etchdroid.utils.ktexts.usbDevice
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import java.util.Locale

private const val TAG = "ProgressActivity"
private const val LAST_NOTIFICATION_TIMEOUT = 11 * 1000L

// Matches the empirical settle time the e2e suite uses before touching a freshly
// re-attached QEMU drive (it reports Unit Attention if poked too early).
private const val RESTART_SETTLE_DELAY_MS = 3 * 1000L

/**
 * The writer's screen: the write and its read-back as the installer's working screen shows
 * them, then how it ended on the finished screen, in the words of the write the home handed
 * over (Writes.handed). The job's state comes from the writer's broadcasts; a card reader that
 * stops answering is waited for and the job goes on from where it stopped (AutoJobRestarter).
 */
class ProgressActivity : ActivityBase() {
    private lateinit var mSettings: AppSettings
    private val mViewModel: ProgressActivityViewModel by viewModels()

    private val mNotificationManager by lazy {
        getSystemService(NOTIFICATION_SERVICE) as NotificationManager
    }

    private var mPermissionAsked = false
    private val mNotificationPermissionRequester =
        registerForActivityResult(ActivityResultContracts.RequestPermission()) { granted ->
            Telemetry.addBreadcrumb {
                message = "Notifications permission granted: $granted"
                category = "notifications"
                data["notifications.granted"] = granted
            }
            mViewModel.setNotificationsPermission(granted)
        }

    private val mBroadcastReceiver = broadcastReceiver { intent ->
        mViewModel.updateFromIntent(intent)
    }

    override fun onResume() {
        super.onResume()
        refreshNotificationsPermission()
        mViewModel.setForeground(true)
    }

    override fun onPause() {
        super.onPause()
        mViewModel.setForeground(false)
    }

    override fun onDestroy() {
        LocalBroadcastManager.getInstance(this).unregisterReceiver(mBroadcastReceiver)
        super.onDestroy()
    }

    private fun refreshNotificationsPermission() {
        mViewModel.setNotificationsPermission(
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.N) mNotificationManager.areNotificationsEnabled()
            else true
        )
    }

    private fun requestNotificationsPermission() {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.N) return
        if (mNotificationManager.areNotificationsEnabled()) return refreshNotificationsPermission()
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU && !mPermissionAsked) {
            mPermissionAsked = true
            Telemetry.addBreadcrumb("Requesting notifications runtime permission", "notifications")
            return mNotificationPermissionRequester.launch(permission.POST_NOTIFICATIONS)
        }

        Telemetry.addBreadcrumb("Opening system settings to enable notifications", "notifications")
        startActivity(Intent().apply {
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
                action = Settings.ACTION_APP_NOTIFICATION_SETTINGS
                putExtra(Settings.EXTRA_APP_PACKAGE, packageName)
            } else {
                action = "android.settings.APP_NOTIFICATION_SETTINGS"
                putExtra("app_package", packageName)
                putExtra("app_uid", applicationInfo.uid)
            }
        })
    }

    /** Back to the installer: Done is the next card, Back the review again */
    private fun home(ok: Boolean) {
        startActivity(ZyperHomeActivity.intent(this, ok))
        finish()
        @Suppress("DEPRECATION")
        overridePendingTransition(0, 0)
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        // Registered for the whole life of the activity, not just while resumed: job
        // updates are not replayed, so a screen that stops listening while the user is in
        // a dialog or another app misses them for good -- including FINISHED, which left
        // the progress screen claiming the write was still running once it was over.
        LocalBroadcastManager.getInstance(this)
            .registerReceiver(mBroadcastReceiver, IntentFilter().apply {
                addAction(Intents.JOB_PROGRESS)
                addAction(Intents.ERROR)
                addAction(Intents.FINISHED)
            })

        mSettings = AppSettings(this).apply {
            mViewModel.refreshSettings(this)
        }
        refreshNotificationsPermission()
        mViewModel.initializeFromIntent(intent)

        Telemetry.configureScope {
            val state = mViewModel.state.value
            setTag("job.id", state.jobId.toString())
            setTag("job.isVerifying", state.isVerifying.toString())
            setTag("usb.device", state.destDevice?.name ?: "null")
            setTag("usb.vidpid", state.destDevice?.vidpid ?: "null")
        }

        setContent {
            val dark = isSystemInDarkTheme()
            val z = if (dark) ZyColors.Dark else ZyColors.Light
            MaterialTheme(colorScheme = zyColorScheme(dark), typography = zyTypography()) {
                val appState by mViewModel.state.collectAsState()
                // Stop: the writer is told to end, and nothing more comes from it
                var stopped by rememberSaveable { mutableStateOf(false) }
                val handed = Writes.handed

                if (appState.jobState == JobState.IN_PROGRESS && appState.isForeground && !stopped) {
                    LaunchedEffect(key1 = appState.lastNotificationTime) {
                        delay(LAST_NOTIFICATION_TIMEOUT)
                        if (System.currentTimeMillis() - appState.lastNotificationTime >= LAST_NOTIFICATION_TIMEOUT) {
                            mViewModel.setTimeoutError()
                        }
                    }
                }

                val wrote = appState.processedBytes > 0 || appState.isVerifying
                val ended: Finished? = when {
                    stopped -> Finished(false, cancelled = true, wrote = wrote, plan = handed?.plan)
                    appState.jobState == JobState.SUCCESS -> Finished(true, plan = handed?.plan)
                    appState.jobState == JobState.FATAL_ERROR -> Finished(
                        false, wrote = wrote, plan = handed?.plan,
                        message = Raw((appState.exception as FatalException).getUiMessage(this@ProgressActivity)),
                    )
                    else -> null
                }
                val actions = object : Actions {
                    override fun stop() {
                        stopped = true
                        stopService(Intent(this@ProgressActivity, WorkerService::class.java))
                    }

                    override fun finished(ok: Boolean) = home(ok)
                    override fun about() = startActivity(Intent(this@ProgressActivity, AboutActivity::class.java))
                }
                Column(Modifier.fillMaxSize().background(z.ground).safeDrawingPadding()) {
                    Header(z, BuildConfig.VERSION_NAME, actions)
                    WriteTrack(z, handed?.flow ?: emptyList())
                    if (ended == null) {
                        BackHandler { Log.d(TAG, "Ignoring back button") }
                        KeepScreenOn()
                        Working(z, workingView(appState, handed?.plan), actions) {
                            if (appState.showNotificationsBanner && !appState.notificationsPermission) {
                                Row(Modifier.padding(top = 16.dp), verticalAlignment = Alignment.CenterVertically) {
                                    Link(z, stringResource(R.string.zy_notify)) { requestNotificationsPermission() }
                                    Link(z, stringResource(R.string.no_thanks)) { mSettings.showNotificationsBanner = false }
                                }
                            }
                        }
                        if (appState.jobState == JobState.RECOVERABLE_ERROR && appState.exception is RecoverableException) {
                            AutoJobRestarter(
                                appState.sourceUri!!,
                                appState.jobId,
                                appState.isVerifying,
                                appState.destDevice!!,
                                appState.processedBytes
                            )
                            ReconnectUsbDriveDialog(exception = appState.exception as RecoverableException)
                        }
                    } else {
                        BackHandler { home(ended.ok) }
                        FinishedPage(z, finishedView(ended), actions)
                    }
                }
            }
        }
    }
}

/** The write as the working screen shows it: written, then read back, with its speed and time left */
private fun workingView(s: ProgressActivityState, plan: com.zyperos.installer.Plan?): WorkingView {
    val steps = if (plan != null) stepsOf(plan) else listOf(WriteStep.GET, WriteStep.WRITE, WriteStep.READ_BACK)
    val now = if (s.isVerifying) WriteStep.READ_BACK else WriteStep.WRITE
    val verb = Res(if (s.isVerifying) R.string.zy_phase_reading_back else R.string.zy_phase_writing)
    val phase = if (s.percent < 0 || s.totalBytes <= 0) Res(R.string.zy_phase_starting) else {
        val parts = mutableListOf<com.zyperos.installer.Words>(bytesPhase(verb, s.processedBytes, s.totalBytes))
        if (s.speed > 0) {
            parts += Res(R.string.zy_phase_speed, String.format(Locale.getDefault(), "%.1f", s.speed / 1e6))
            val left = (s.totalBytes - s.processedBytes) / s.speed
            if (left >= 60) parts += Res(R.string.zy_eta_min, Math.round(left / 60).toInt())
            else if (left > 0) parts += Res(R.string.zy_eta_s, maxOf(5, Math.round(left / 5).toInt() * 5))
        }
        com.zyperos.installer.Joined(parts)
    }
    val detail = when {
        s.isVerifying -> Res(R.string.zy_detail_read_back)
        plan?.action == Action.UPDATE -> Res(R.string.zy_detail_write_update)
        else -> Res(R.string.zy_detail_write_fresh)
    }
    return WorkingView(
        title = plan?.let { titleOf(it) } ?: Res(R.string.zy_working_card_only),
        sub = plan?.let { subOf(it) } ?: Raw(s.destDevice?.name ?: ""),
        steps = steps, now = now,
        part = if (s.percent >= 0) s.percent / 100f else null,
        phase = phase, detail = detail,
    )
}

/** How the write ended; with no plan (the app started again meanwhile), in fewer words */
private fun finishedView(f: Finished): FinishedView =
    if (f.ok && f.plan == null) FinishedView(true, Res(R.string.zy_finished_written), Res(R.string.zy_finished_held), false, Res(R.string.zy_finished_put_in))
    else finishedOf(f)

@Composable
fun AutoJobRestarter(
    imageUri: Uri,
    jobId: Int,
    isVerifying: Boolean,
    expectedDevice: UsbMassStorageDeviceDescriptor,
    resumeOffset: Long,
) {
    val context = LocalContext.current
    val activity = remember { context.activity } ?: run {
        Log.e(TAG, "AutoJobRestarter: activity not found")
        return
    }
    val usbManager = remember { context.getSystemService(Context.USB_SERVICE) as UsbManager }
    val forceFlag = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.UPSIDE_DOWN_CAKE) {
        PendingIntent.FLAG_ALLOW_UNSAFE_IMPLICIT_INTENT
    } else {
        0
    }
    val pendingIntentFlags =
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) PendingIntent.FLAG_MUTABLE or forceFlag
        else 0
    val pendingIntent = remember {
        PendingIntent.getBroadcast(
            activity, 0, Intent(Intents.USB_PERMISSION), pendingIntentFlags
        )
    }

    // The receiver stays registered while the screen is backgrounded, but a foreground service
    // can't be started from the background (Android 12+): hold the restart until visible.
    val scope = rememberCoroutineScope()
    val lifecycle = (activity as LifecycleOwner).lifecycle

    fun onUsbAttached(usbDevice: UsbDevice) {
        expectedDevice.findMatchingForNew(usbDevice) ?: return
        activity.requestUsbPermission(usbDevice, pendingIntent)
    }

    val broadcastReceiver = remember {
        broadcastReceiver { intent ->
            when (intent.action) {
                UsbManager.ACTION_USB_DEVICE_ATTACHED -> {
                    val usbDevice = intent.usbDevice ?: return@broadcastReceiver
                    if (!usbDevice.isMassStorageDevice) return@broadcastReceiver
                    if (usbDevice doesNotMatch expectedDevice.usbDevice) {
                        activity.toast(
                            context.getString(R.string.plug_in_the_same_usb), Toast.LENGTH_SHORT
                        )
                    } else {
                        onUsbAttached(usbDevice)
                    }
                }

                Intents.USB_PERMISSION -> {
                    // Other screens' requests share this action with no device extra; ignore them
                    val usbDevice = intent.usbDevice ?: return@broadcastReceiver
                    if (!usbDevice.isMassStorageDevice) return@broadcastReceiver
                    val msd = expectedDevice.findMatchingForNew(usbDevice)
                    if (msd == null) {
                        activity.toast(
                            context.getString(R.string.plug_in_the_same_usb), Toast.LENGTH_SHORT
                        )
                        return@broadcastReceiver
                    }

                    val granted = intent.getBooleanExtra(UsbManager.EXTRA_PERMISSION_GRANTED, false)
                    if (!granted) {
                        activity.toast(
                            context.getString(
                                R.string.permission_denied_for_usb_device, usbDevice.deviceName
                            )
                        )
                    } else {
                        activity.toast(context.getString(R.string.usb_device_reconnected_resuming))
                        val serviceIntent = getStartJobIntent(
                            imageUri,
                            msd,
                            jobId,
                            resumeOffset,
                            isVerifying,
                            activity,
                            WorkerService::class.java
                        )
                        Log.d(TAG, "Starting service with intent: $serviceIntent")
                        scope.launch {
                            lifecycle.withStarted {
                                activity.startForegroundServiceCompat(serviceIntent)
                            }
                        }
                    }
                }
            }
        }
    }

    DisposableEffect(Unit) {
        Log.d(TAG, "Registering broadcast receiver")
        activity.apply {
            registerExportedReceiver(broadcastReceiver, IntentFilter(Intents.USB_PERMISSION))
            registerExportedReceiver(
                broadcastReceiver,
                IntentFilter(UsbManager.ACTION_USB_DEVICE_ATTACHED)
            )
        }
        onDispose {
            Log.d(TAG, "Unregistering broadcast receiver")
            activity.unregisterReceiver(broadcastReceiver)
        }
    }

    // A drive that hiccups without disconnecting never emits ATTACHED, so probe the device
    // list too — but only after a settle delay: restarting the instant the error arrives
    // hammers a drive that is still choking, and since a failed restart re-enters this
    // composable, the delay also paces the retry loop.
    LaunchedEffect(Unit) {
        delay(RESTART_SETTLE_DELAY_MS)
        for (usbDevice in usbManager.deviceList.values) onUsbAttached(usbDevice)
    }
}
