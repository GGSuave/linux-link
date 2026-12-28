package com.linuxlink.app

import android.content.Intent
import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.compose.foundation.Image
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.dp
import androidx.core.graphics.drawable.toBitmap

private class AppItem(val pkg: String, val label: String, val icon: ImageBitmap)

/** Escolhe quais notificações vão ao PC (todas, todas menos alguns apps, ou só alguns) e quando. */
class NotifSettingsActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()
        setContent { LinkTheme { Surface(Modifier.fillMaxSize()) { Screen() } } }
    }

    @OptIn(ExperimentalMaterial3Api::class)
    @Composable
    private fun Screen() {
        val ctx = LocalContext.current
        val prefs = remember { Prefs(ctx) }
        var mode by remember { mutableStateOf(prefs.notifMode) }
        var chosen by remember { mutableStateOf(prefs.notifApps) }
        var screenOff by remember { mutableStateOf(prefs.notifScreenOff) }
        var followDnd by remember { mutableStateOf(prefs.notifFollowDnd) }
        var query by remember { mutableStateOf("") }
        var apps by remember { mutableStateOf<List<AppItem>>(emptyList()) }

        LaunchedEffect(Unit) {
            apps = kotlinx.coroutines.withContext(kotlinx.coroutines.Dispatchers.Default) {
                val pm = packageManager
                pm.queryIntentActivities(Intent(Intent.ACTION_MAIN).addCategory(Intent.CATEGORY_LAUNCHER), 0)
                    .map { it.activityInfo.packageName to it }.distinctBy { it.first }
                    .filter { it.first != packageName }
                    .map { (pkg, ri) -> AppItem(pkg, ri.loadLabel(pm).toString(), ri.loadIcon(pm).toBitmap(72, 72).asImageBitmap()) }
                    .sortedBy { it.label.lowercase() }
            }
        }

        fun setMode(m: String) { mode = m; prefs.notifMode = m }
        fun toggle(pkg: String) {
            chosen = if (pkg in chosen) chosen - pkg else chosen + pkg
            prefs.notifApps = chosen
        }

        Scaffold(topBar = { TopAppBar(title = { Text(stringResource(R.string.notif_settings)) }) }) { inner ->
            LazyColumn(Modifier.fillMaxSize().padding(inner), contentPadding = PaddingValues(horizontal = 20.dp, vertical = 8.dp),
                verticalArrangement = Arrangement.spacedBy(4.dp)) {
                item { Section(stringResource(R.string.notif_which)) }
                items(listOf("all" to R.string.notif_all, "except" to R.string.notif_except, "only" to R.string.notif_only)) { (m, label) ->
                    Row(Modifier.fillMaxWidth().clickable { setMode(m) }, verticalAlignment = Alignment.CenterVertically) {
                        RadioButton(selected = mode == m, onClick = { setMode(m) })
                        Text(stringResource(label))
                    }
                }
                item { Section(stringResource(R.string.notif_when)) }
                item {
                    Row(Modifier.fillMaxWidth().clickable { screenOff = !screenOff; prefs.notifScreenOff = screenOff },
                        verticalAlignment = Alignment.CenterVertically) {
                        Text(stringResource(R.string.notif_screen_off), Modifier.weight(1f).padding(vertical = 8.dp))
                        Switch(checked = screenOff, onCheckedChange = { screenOff = it; prefs.notifScreenOff = it })
                    }
                }
                item {
                    Row(Modifier.fillMaxWidth().clickable { followDnd = !followDnd; prefs.notifFollowDnd = followDnd },
                        verticalAlignment = Alignment.CenterVertically) {
                        Column(Modifier.weight(1f).padding(vertical = 8.dp)) {
                            Text(stringResource(R.string.notif_dnd))
                            Text(stringResource(R.string.notif_dnd_sub), style = MaterialTheme.typography.bodySmall)
                        }
                        Switch(checked = followDnd, onCheckedChange = { followDnd = it; prefs.notifFollowDnd = it })
                    }
                }
                if (mode != "all") {
                    item {
                        OutlinedTextField(query, { query = it }, Modifier.fillMaxWidth().padding(top = 12.dp), singleLine = true,
                            placeholder = { Text(stringResource(R.string.notif_search)) })
                    }
                    val q = query.trim().lowercase()
                    // marcados primeiro, para ver o que já está escolhido
                    val shown = apps.filter { q.isEmpty() || it.label.lowercase().contains(q) }
                        .sortedByDescending { it.pkg in chosen }
                    if (chosen.isEmpty() && mode == "only") item { Text(stringResource(R.string.notif_none), style = MaterialTheme.typography.bodySmall) }
                    items(shown, key = { it.pkg }) { a ->
                        Row(Modifier.fillMaxWidth().clickable { toggle(a.pkg) }.padding(vertical = 4.dp),
                            verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(12.dp)) {
                            Image(a.icon, null, Modifier.size(36.dp))
                            Text(a.label, Modifier.weight(1f))
                            Checkbox(checked = a.pkg in chosen, onCheckedChange = { toggle(a.pkg) })
                        }
                    }
                }
            }
        }
    }

    @Composable
    private fun Section(text: String) {
        Text(text, Modifier.padding(top = 12.dp), style = MaterialTheme.typography.titleSmall, color = MaterialTheme.colorScheme.primary)
    }
}
