package eu.depau.etchdroid.ui

import android.content.Intent
import android.os.Bundle
import androidx.activity.compose.setContent
import androidx.activity.viewModels
import androidx.compose.foundation.Image
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.safeDrawingPadding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.core.net.toUri
import com.zyperos.installer.ZyperLinks
import eu.depau.etchdroid.AppSettings
import eu.depau.etchdroid.BuildConfig
import eu.depau.etchdroid.R
import eu.depau.etchdroid.ui.composables.MainView

/**
 * About: the app's Appropriate Legal Notices (GPL-3.0 section 0, NOTICE's section 7(b)): who made
 * it and what it is built on, its copyright, that it comes with no warranty, its license and the
 * terms with it, where to read them, and the source.
 */
class AboutActivity : ActivityBase() {
    private val mViewModel: ThemeViewModel by viewModels()

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        AppSettings(this).apply {
            addListener(mViewModel)
            mViewModel.refreshSettings(this)
        }
        setContent {
            MainView(viewModel = mViewModel) {
                AboutView()
            }
        }
    }
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
fun AboutView() {
    val context = LocalContext.current
    fun open(url: String) = context.startActivity(Intent(Intent.ACTION_VIEW, url.toUri()))
    Column(
        modifier = Modifier
            .fillMaxSize()
            .safeDrawingPadding()
            .verticalScroll(rememberScrollState())
            .padding(horizontal = 24.dp, vertical = 24.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.spacedBy(16.dp),
    ) {
        Image(
            painter = painterResource(R.drawable.zyper_lockup),
            contentDescription = "ZyperOS",
            contentScale = ContentScale.Fit,
            modifier = Modifier
                .fillMaxWidth()
                .height(56.dp),
        )
        Text(
            text = stringResource(R.string.app_name) + " " + BuildConfig.VERSION_NAME,
            style = MaterialTheme.typography.titleLarge,
            textAlign = TextAlign.Center,
        )
        for (res in listOf(
            R.string.zy_about_app, R.string.zy_about_copyright, R.string.zy_about_license,
            R.string.zy_about_marks, R.string.zy_about_libraries, R.string.zy_about_privacy,
        )) {
            Text(
                text = stringResource(res),
                style = MaterialTheme.typography.bodyMedium,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
                textAlign = TextAlign.Center,
                modifier = Modifier.fillMaxWidth(),
            )
        }
        FlowRow(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.spacedBy(8.dp, Alignment.CenterHorizontally),
        ) {
            OutlinedButton(onClick = { open(ZyperLinks.LICENSE) }) { Text(stringResource(R.string.zy_about_license_button)) }
            OutlinedButton(onClick = { open(ZyperLinks.NOTICE) }) { Text("NOTICE") }
            OutlinedButton(onClick = { open(ZyperLinks.THIRD_PARTY) }) { Text(stringResource(R.string.zy_about_notices_button)) }
            OutlinedButton(onClick = { open(ZyperLinks.SOURCE) }) { Text(stringResource(R.string.zy_about_source_button)) }
        }
    }
}
