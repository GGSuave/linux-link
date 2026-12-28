package com.linuxlink.app

import android.Manifest
import androidx.compose.foundation.Image
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.layout.ContentScale
import androidx.activity.compose.BackHandler
import androidx.compose.foundation.clickable
import androidx.compose.material.icons.filled.Home
import androidx.compose.material.icons.filled.KeyboardArrowRight
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.ui.graphics.painter.Painter
import androidx.compose.ui.graphics.vector.rememberVectorPainter
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import android.app.StatusBarManager
import android.content.ComponentName
import android.service.notification.NotificationListenerService
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.os.PowerManager
import android.provider.Settings
import androidx.activity.ComponentActivity
import androidx.activity.result.PickVisualMediaRequest
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.compose.foundation.background
import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Call
import androidx.compose.material.icons.filled.Email
import androidx.compose.material.icons.filled.Face
import androidx.compose.material.icons.filled.Share
import androidx.compose.material.icons.filled.Notifications
import androidx.compose.material.icons.filled.Phone
import androidx.compose.material.icons.filled.Settings
import androidx.compose.material.icons.filled.Warning
import androidx.compose.ui.Alignment
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.text.style.TextAlign
import androidx.activity.result.contract.ActivityResultContracts
import androidx.camera.core.CameraSelector
import androidx.camera.core.ImageAnalysis
import androidx.camera.core.Preview
import androidx.camera.lifecycle.ProcessCameraProvider
import androidx.camera.view.PreviewView
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.dp
import androidx.compose.ui.viewinterop.AndroidView
import androidx.core.content.ContextCompat
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.LifecycleEventObserver
import com.google.zxing.BinaryBitmap
import com.google.zxing.PlanarYUVLuminanceSource
import com.google.zxing.common.HybridBinarizer
import com.google.zxing.qrcode.QRCodeReader
import java.util.concurrent.Executors

class MainActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        Sync.ensure(this)
        enableEdgeToEdge()
        setContent { LinkTheme { Surface(Modifier.fillMaxSize()) { App() } } }
    }

    companion object { @Volatile var visible = false }

    override fun onStart() { super.onStart(); visible = true }
    override fun onStop() { super.onStop(); visible = false }

    override fun onResume() {
        super.onResume()
        Sync.ensure(this)
        if (hasListenerAccess(this))
            NotificationListenerService.requestRebind(ComponentName(this, NotifListener::class.java))
    }

    override fun onWindowFocusChanged(hasFocus: Boolean) {
        super.onWindowFocusChanged(hasFocus)
        if (hasFocus) { ClipSync.startWatcher(this); ClipSync.sendCurrent(this) }
    }
}

/** Material You: usa a paleta do papel de parede (Android 12+) e segue o tema claro/escuro. */
@Composable
fun LinkTheme(content: @Composable () -> Unit) {
    val ctx = LocalContext.current
    val dark = isSystemInDarkTheme()
    val colors = when {
        Build.VERSION.SDK_INT >= 31 -> if (dark) dynamicDarkColorScheme(ctx) else dynamicLightColorScheme(ctx)
        dark -> darkColorScheme()
        else -> lightColorScheme()
    }
    MaterialTheme(colorScheme = colors, content = content)
}

private fun hasListenerAccess(c: Context) =
    Settings.Secure.getString(c.contentResolver, "enabled_notification_listeners")?.contains(c.packageName) == true

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun App() {
    val ctx = LocalContext.current
    var scanning by remember { mutableStateOf(false) }
    var listenerOk by remember { mutableStateOf(hasListenerAccess(ctx)) }
    var batteryOk by remember { mutableStateOf(ctx.getSystemService(PowerManager::class.java).isIgnoringBatteryOptimizations(ctx.packageName)) }
    var msg by remember { mutableStateOf("") }

    // Reavalia permissões ao voltar das configurações ou de um pedido de permissão.
    var refresh by remember { mutableIntStateOf(0) }
    var enabledTick by remember { mutableIntStateOf(0) }
    val owner = androidx.compose.ui.platform.LocalLifecycleOwner.current
    DisposableEffect(owner) {
        val ob = LifecycleEventObserver { _, e ->
            if (e == Lifecycle.Event.ON_RESUME) {
                listenerOk = hasListenerAccess(ctx)
                batteryOk = ctx.getSystemService(PowerManager::class.java).isIgnoringBatteryOptimizations(ctx.packageName)
                enabledTick++
                refresh++
            }
        }
        owner.lifecycle.addObserver(ob); onDispose { owner.lifecycle.removeObserver(ob) }
    }

    val perms = rememberLauncherForActivityResult(ActivityResultContracts.RequestMultiplePermissions()) { result ->
        refresh++
        Sync.ensure(ctx)
        if (result.values.any { !it }) msg = ctx.getString(R.string.restricted_hint)
    }
    val picker = rememberLauncherForActivityResult(ActivityResultContracts.OpenMultipleDocuments()) { uris ->
        uris.forEach { Transfers.sendUri(ctx, it) }
    }
    var hasPicture by remember { mutableStateOf(CardPicture.has(ctx)) }
    val picture = rememberLauncherForActivityResult(ActivityResultContracts.PickVisualMedia()) { uri ->
        if (uri == null) return@rememberLauncherForActivityResult
        if (CardPicture.set(ctx, uri)) hasPicture = true else msg = ctx.getString(R.string.read_failed)
    }
    fun allGranted(list: Array<String>) = list.all { PhoneData.has(ctx, it) }
    val photoPerms = arrayOf(PhoneData.photoPermission())
    val smsPerms = arrayOf(Manifest.permission.READ_SMS, Manifest.permission.SEND_SMS,
        Manifest.permission.RECEIVE_SMS, Manifest.permission.READ_CONTACTS)
    val callPerms = arrayOf(Manifest.permission.READ_PHONE_STATE, Manifest.permission.READ_CALL_LOG,
        Manifest.permission.CALL_PHONE, Manifest.permission.ANSWER_PHONE_CALLS)
    val telephony = ctx.packageManager.hasSystemFeature(PackageManager.FEATURE_TELEPHONY)
    var enabled by remember { mutableStateOf(Prefs(ctx).enabled) }
    var controlHelp by remember { mutableStateOf(false) }

    if (scanning) {
        QrScanner(onResult = { text ->
            scanning = false
            if (LinkClient.parsePairingUri(text)) { Prefs(ctx).enabled = true; enabled = true; Sync.ensure(ctx); msg = "" }
            else msg = ctx.getString(R.string.bad_qr)
        }, onCancel = { scanning = false })
        return
    }

    LaunchedEffect(enabledTick) { enabled = Prefs(ctx).enabled }
    val snackbar = remember { SnackbarHostState() }
    LaunchedEffect(msg) { if (msg.isNotEmpty()) { snackbar.showSnackbar(msg); msg = "" } }
    var confirmUnpair by remember { mutableStateOf(false) }
    var removePc by remember { mutableStateOf<SavedPc?>(null) }
    val paired = LinkClient.pcName.isNotEmpty() || LinkClient.connected
    var tab by rememberSaveable { mutableIntStateOf(0) }
    BackHandler(enabled = tab != 0) { tab = 0 }

    // o que ainda falta liberar no Android; `refresh` obriga a reavaliar ao voltar das configurações
    val pending: List<Perm> = key(refresh) {
        val notifOk = Build.VERSION.SDK_INT < 33 || PhoneData.has(ctx, Manifest.permission.POST_NOTIFICATIONS)
        // o controle só se oferece durante o espelhamento: fora dele o serviço se desliga
        val controlOk = !CastService.active || ControlAccess.enabled(ctx)
        buildList {
            if (!listenerOk) add(Perm(R.string.perm_notif, R.string.perm_notif_sub, Icons.Filled.Notifications) {
                ctx.startActivity(Intent(Settings.ACTION_NOTIFICATION_LISTENER_SETTINGS)) })
            if (!batteryOk) add(Perm(R.string.perm_background, R.string.perm_background_sub, Icons.Filled.Settings) {
                ctx.startActivity(Intent(Settings.ACTION_REQUEST_IGNORE_BATTERY_OPTIMIZATIONS, Uri.parse("package:${ctx.packageName}"))) })
            if (!notifOk) add(Perm(R.string.perm_alerts, R.string.perm_alerts_sub, Icons.Filled.Warning) {
                perms.launch(arrayOf(Manifest.permission.POST_NOTIFICATIONS)) })
            if (!Settings.canDrawOverlays(ctx)) add(Perm(R.string.perm_overlay, R.string.perm_overlay_sub, Icons.Filled.Share) {
                ctx.startActivity(Intent(Settings.ACTION_MANAGE_OVERLAY_PERMISSION, Uri.parse("package:${ctx.packageName}"))) })
            if (!controlOk) add(Perm(R.string.perm_control, R.string.perm_control_sub, Icons.Filled.Phone) {
                if (ControlAccess.canToggle(ctx)) { ControlAccess.set(ctx, true); refresh++ } else controlHelp = true })
            if (!allGranted(photoPerms)) add(Perm(R.string.perm_photos, R.string.perm_photos_sub, Icons.Filled.Face) { perms.launch(photoPerms) })
            if (telephony && !allGranted(smsPerms)) add(Perm(R.string.perm_sms, R.string.perm_sms_sub, Icons.Filled.Email) { perms.launch(smsPerms) })
            if (telephony && !allGranted(callPerms)) add(Perm(R.string.perm_calls, R.string.perm_calls_sub, Icons.Filled.Call) { perms.launch(callPerms) })
        }
    }

    Scaffold(
        topBar = { TopAppBar(title = { Text(if (tab == 0) "LinuxLink" else stringResource(if (tab == 1) R.string.tab_pcs else R.string.tab_settings)) }) },
        snackbarHost = { SnackbarHost(snackbar) },
        bottomBar = {
            NavigationBar {
                NavigationBarItem(selected = tab == 0, onClick = { tab = 0 },
                    icon = { Icon(Icons.Filled.Home, null) }, label = { Text(stringResource(R.string.tab_home)) })
                NavigationBarItem(selected = tab == 1, onClick = { tab = 1 },
                    icon = { Icon(painterResource(R.drawable.ic_pc), null) }, label = { Text(stringResource(R.string.tab_pcs)) })
                NavigationBarItem(selected = tab == 2, onClick = { tab = 2 },
                    icon = { BadgedBox(badge = { if (pending.isNotEmpty()) Badge { Text("${pending.size}") } }) { Icon(Icons.Filled.Settings, null) } },
                    label = { Text(stringResource(R.string.tab_settings)) })
            }
        },
    ) { inner ->
        key(tab) {   // cada aba com a própria rolagem
            Column(
                Modifier.fillMaxSize().padding(inner).verticalScroll(rememberScrollState())
                    .padding(horizontal = 16.dp, vertical = 8.dp),
                verticalArrangement = Arrangement.spacedBy(12.dp),
            ) {
                when (tab) {
                    0 -> {
                        StatusCard(paired, enabled) { enabled = it; Sync.setEnabled(ctx, it) }

                        if (LinkClient.problem.isNotEmpty() && !LinkClient.connected)
                            Card(Modifier.fillMaxWidth(), shape = RoundedCornerShape(20.dp),
                                colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.errorContainer)) {
                                Row(Modifier.padding(16.dp), horizontalArrangement = Arrangement.spacedBy(12.dp)) {
                                    Icon(Icons.Filled.Warning, null)
                                    Text(LinkClient.problem, style = MaterialTheme.typography.bodyMedium)
                                }
                            }

                        if (pending.isNotEmpty()) Card(onClick = { tab = 2 }, modifier = Modifier.fillMaxWidth(), shape = RoundedCornerShape(20.dp),
                            colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.tertiaryContainer)) {
                            Row(Modifier.padding(16.dp), verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(12.dp)) {
                                Icon(Icons.Filled.Warning, null)
                                Text(stringResource(R.string.pending_perms, pending.size), Modifier.weight(1f), style = MaterialTheme.typography.bodyMedium)
                                Icon(Icons.Filled.KeyboardArrowRight, null)
                            }
                        }

                        if (Transfers.label.isNotEmpty()) Card(Modifier.fillMaxWidth(), shape = RoundedCornerShape(20.dp)) {
                            Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                                Text(Transfers.label, style = MaterialTheme.typography.bodyMedium, maxLines = 1)
                                LinearProgressIndicator(progress = { Transfers.progress }, modifier = Modifier.fillMaxWidth())
                                if (Transfers.sending)
                                    TextButton(onClick = { Transfers.cancelSending() }, Modifier.align(Alignment.End)) { Text(stringResource(R.string.cancel)) }
                            }
                        }

                        if (paired) {
                            Row(horizontalArrangement = Arrangement.spacedBy(12.dp)) {
                                Tile(stringResource(R.string.tile_send), painterResource(R.drawable.ic_send), LinkClient.connected) { picker.launch(arrayOf("*/*")) }
                                Tile(stringResource(R.string.tile_monitor), painterResource(R.drawable.ic_monitor), LinkClient.connected) {
                                    ctx.startActivity(Intent(ctx, MonitorActivity::class.java)) }
                            }
                            Row(horizontalArrangement = Arrangement.spacedBy(12.dp)) {
                                Tile(stringResource(R.string.tile_cast), painterResource(R.drawable.ic_cast_screen), LinkClient.connected) {
                                    ctx.startActivity(Intent(ctx, CastRequestActivity::class.java)) }
                                Tile(stringResource(R.string.tile_notif), rememberVectorPainter(Icons.Filled.Notifications), true) {
                                    ctx.startActivity(Intent(ctx, NotifSettingsActivity::class.java)) }
                            }
                        } else Button(onClick = { scanning = true }, Modifier.fillMaxWidth().height(56.dp)) { Text(stringResource(R.string.scan_pc)) }
                    }

                    1 -> {
                        if (paired) Card(Modifier.fillMaxWidth(), shape = RoundedCornerShape(20.dp),
                            colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.secondaryContainer)) {
                            Row(Modifier.padding(start = 16.dp, top = 8.dp, bottom = 8.dp, end = 8.dp), verticalAlignment = Alignment.CenterVertically,
                                horizontalArrangement = Arrangement.spacedBy(12.dp)) {
                                Icon(painterResource(R.drawable.ic_pc), null)
                                Column(Modifier.weight(1f)) {
                                    Text(LinkClient.pcName.ifEmpty { stringResource(R.string.your_pc) }, style = MaterialTheme.typography.titleMedium)
                                    Text(stringResource(R.string.in_use), style = MaterialTheme.typography.bodySmall)
                                }
                                TextButton(onClick = { confirmUnpair = true }) { Text(stringResource(R.string.unpair)) }
                            }
                        }
                        if (LinkClient.saved.isNotEmpty()) SectionTitle(stringResource(R.string.other_pcs))
                        LinkClient.saved.forEach { pc ->
                            Card(Modifier.fillMaxWidth(), shape = RoundedCornerShape(20.dp)) {
                                Row(Modifier.padding(start = 16.dp, top = 8.dp, bottom = 8.dp, end = 8.dp), verticalAlignment = Alignment.CenterVertically,
                                    horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                                    Text(pc.name.ifEmpty { stringResource(R.string.your_pc) }, Modifier.weight(1f), style = MaterialTheme.typography.titleMedium)
                                    FilledTonalButton(onClick = { LinkClient.switchTo(pc.fp); enabled = true; Sync.ensure(ctx) }) { Text(stringResource(R.string.switch_pc)) }
                                    TextButton(onClick = { removePc = pc }) { Text(stringResource(R.string.remove)) }
                                }
                            }
                        }
                        Button(onClick = { scanning = true }, Modifier.fillMaxWidth().height(52.dp)) {
                            Text(stringResource(if (paired) R.string.add_pc else R.string.scan_pc)) }
                    }

                    else -> {
                        if (pending.isNotEmpty()) SectionTitle(stringResource(R.string.to_enable))
                        pending.forEach { PermCard(stringResource(it.title), stringResource(it.sub), it.icon, it.enable) }

                        SectionTitle(stringResource(R.string.settings_general))
                        Card(Modifier.fillMaxWidth(), shape = RoundedCornerShape(20.dp)) {
                            SettingRow(stringResource(R.string.notif_settings), null) {
                                ctx.startActivity(Intent(ctx, NotifSettingsActivity::class.java)) }
                            if (paired) {
                                HorizontalDivider()
                                SettingRow(stringResource(R.string.card_picture), null) {
                                    picture.launch(PickVisualMediaRequest(ActivityResultContracts.PickVisualMedia.ImageOnly)) }
                                if (hasPicture) SettingRow(stringResource(R.string.card_picture_remove), null) { CardPicture.clear(ctx); hasPicture = false }
                            }
                            if (Build.VERSION.SDK_INT >= 33) {
                                HorizontalDivider()
                                SettingRow(stringResource(R.string.add_tile), null) {
                                    ctx.getSystemService(StatusBarManager::class.java).requestAddTileService(
                                        ComponentName(ctx, LinkTile::class.java), "LinuxLink",
                                        android.graphics.drawable.Icon.createWithResource(ctx, R.drawable.ic_stat), ctx.mainExecutor) {}
                                }
                            }
                        }
                        SectionTitle(stringResource(R.string.clipboard))
                        Text(stringResource(R.string.clipboard_sub), Modifier.padding(horizontal = 4.dp), style = MaterialTheme.typography.bodySmall)
                    }
                }
                Spacer(Modifier.height(8.dp))
            }
        }
    }

    if (controlHelp) AlertDialog(
        onDismissRequest = { controlHelp = false },
        title = { Text(stringResource(R.string.acc_title)) },
        text = { Text(stringResource(R.string.acc_steps)) },
        confirmButton = { TextButton(onClick = {
            controlHelp = false; ctx.startActivity(Intent(Settings.ACTION_ACCESSIBILITY_SETTINGS))
        }) { Text(stringResource(R.string.acc_open)) } },
        dismissButton = { TextButton(onClick = {
            ctx.startActivity(Intent(Settings.ACTION_APPLICATION_DETAILS_SETTINGS, Uri.parse("package:${ctx.packageName}")))
        }) { Text(stringResource(R.string.app_info)) } },
    )

    removePc?.let { pc -> AlertDialog(
        onDismissRequest = { removePc = null },
        title = { Text(stringResource(R.string.remove_pc_q, pc.name.ifEmpty { stringResource(R.string.your_pc) })) },
        text = { Text(stringResource(R.string.remove_pc_text)) },
        confirmButton = { TextButton(onClick = { LinkClient.forgetSaved(pc.fp); removePc = null }) { Text(stringResource(R.string.remove)) } },
        dismissButton = { TextButton(onClick = { removePc = null }) { Text(stringResource(R.string.cancel)) } },
    ) }

    if (confirmUnpair) AlertDialog(
        onDismissRequest = { confirmUnpair = false },
        title = { Text(stringResource(R.string.unpair_q)) },
        text = { Text(stringResource(R.string.unpair_text)) },
        confirmButton = { TextButton(onClick = {
            confirmUnpair = false; Sync.forget(ctx)
        }) { Text(stringResource(R.string.unpair)) } },
        dismissButton = { TextButton(onClick = { confirmUnpair = false }) { Text(stringResource(R.string.cancel)) } },
    )
}

@Composable
private fun StatusCard(paired: Boolean, enabled: Boolean, onToggle: (Boolean) -> Unit) {
    val c = MaterialTheme.colorScheme
    val ctx = LocalContext.current
    val on = LinkClient.connected
    val wall = remember(LinkClient.pcName, PcWallpaper.version) { if (paired) PcWallpaper.load(ctx) else null }
    // sobre a imagem o texto é sempre branco; sem ela, as cores do tema
    val text = if (wall != null) Color.White else LocalContentColor.current
    Card(Modifier.fillMaxWidth(), shape = RoundedCornerShape(28.dp),
        colors = CardDefaults.cardColors(containerColor = if (on) c.primaryContainer else c.surfaceVariant)) {
        Box(Modifier.fillMaxWidth()) {
            if (wall != null) {
                Image(wall, null, Modifier.matchParentSize(), contentScale = ContentScale.Crop)
                Box(Modifier.matchParentSize().background(Brush.verticalGradient(
                    listOf(Color.Black.copy(alpha = 0.15f), Color.Black.copy(alpha = 0.8f)))))
            }
            Column(Modifier.fillMaxWidth().heightIn(min = if (wall != null) 170.dp else 0.dp), verticalArrangement = Arrangement.Bottom) {
                Row(Modifier.fillMaxWidth().padding(20.dp), verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(16.dp)) {
                    Box(Modifier.size(52.dp).clip(CircleShape).background(if (on) c.primary else c.outline), contentAlignment = Alignment.Center) {
                        Icon(painterResource(R.drawable.ic_pc), null, Modifier.size(28.dp), tint = c.surface)
                    }
                    Column(Modifier.weight(1f)) {
                        Text(if (paired) LinkClient.pcName.ifEmpty { stringResource(R.string.your_pc) } else stringResource(R.string.no_pc),
                            style = MaterialTheme.typography.titleLarge, color = text)
                        Text(if (!paired) stringResource(R.string.no_pc_sub) else if (!enabled) stringResource(R.string.off) else LinkClient.state,
                            style = MaterialTheme.typography.bodyMedium, color = text)
                    }
                    // o interruptor pausa tudo (era a linha "Conexão com o PC")
                    if (paired) {
                        val label = stringResource(R.string.pc_connection)
                        Switch(checked = enabled, onCheckedChange = onToggle, modifier = Modifier.semantics { contentDescription = label })
                    }
                }
                if (paired && enabled && !on && LinkClient.state != stringResource(R.string.pairing_refused))
                    LinearProgressIndicator(Modifier.fillMaxWidth().padding(start = 20.dp, end = 20.dp, bottom = 16.dp))
            }
        }
    }
}

/** Bloco quadrado de ação; dois por linha. */
@Composable
private fun RowScope.Tile(label: String, icon: Painter, enabled: Boolean, onClick: () -> Unit) {
    val c = MaterialTheme.colorScheme
    Card(onClick = onClick, enabled = enabled, modifier = Modifier.weight(1f).height(112.dp), shape = RoundedCornerShape(24.dp),
        colors = CardDefaults.cardColors(containerColor = c.secondaryContainer)) {
        Column(Modifier.fillMaxSize().padding(16.dp), verticalArrangement = Arrangement.SpaceBetween) {
            Icon(icon, null, Modifier.size(28.dp), tint = if (enabled) c.primary else c.outline)
            Text(label, style = MaterialTheme.typography.titleSmall)
        }
    }
}

@Composable
private fun SettingRow(title: String, subtitle: String?, onClick: () -> Unit) {
    Row(Modifier.fillMaxWidth().clickable(onClick = onClick).padding(horizontal = 16.dp, vertical = 16.dp),
        verticalAlignment = Alignment.CenterVertically) {
        Column(Modifier.weight(1f)) {
            Text(title, style = MaterialTheme.typography.bodyLarge)
            if (subtitle != null) Text(subtitle, style = MaterialTheme.typography.bodySmall)
        }
        Icon(Icons.Filled.KeyboardArrowRight, null, tint = MaterialTheme.colorScheme.outline)
    }
}

private class Perm(val title: Int, val sub: Int, val icon: ImageVector, val enable: () -> Unit)

@Composable
private fun SectionTitle(text: String) {
    Text(text, Modifier.padding(top = 8.dp, start = 4.dp), style = MaterialTheme.typography.titleSmall,
        color = MaterialTheme.colorScheme.primary)
}

@Composable
private fun PermCard(title: String, subtitle: String, icon: ImageVector, onClick: () -> Unit) {
    Card(Modifier.fillMaxWidth(), shape = RoundedCornerShape(20.dp)) {
        Row(Modifier.padding(16.dp), verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(12.dp)) {
            Icon(icon, null, tint = MaterialTheme.colorScheme.primary)
            Column(Modifier.weight(1f)) {
                Text(title, style = MaterialTheme.typography.titleMedium)
                Text(subtitle, style = MaterialTheme.typography.bodySmall)
            }
            FilledTonalButton(onClick = onClick) { Text(stringResource(R.string.enable)) }
        }
    }
}

@Composable
fun QrScanner(onResult: (String) -> Unit, onCancel: () -> Unit) {
    val ctx = LocalContext.current
    val owner = androidx.compose.ui.platform.LocalLifecycleOwner.current
    var granted by remember { mutableStateOf(ctx.checkSelfPermission(Manifest.permission.CAMERA) == PackageManager.PERMISSION_GRANTED) }
    val req = rememberLauncherForActivityResult(ActivityResultContracts.RequestPermission()) { granted = it }
    LaunchedEffect(Unit) { if (!granted) req.launch(Manifest.permission.CAMERA) }

    Box(Modifier.fillMaxSize()) {
        if (granted) {
            val executor = remember { Executors.newSingleThreadExecutor() }
            var done by remember { mutableStateOf(false) }
            AndroidView(modifier = Modifier.fillMaxSize(), factory = { c ->
                val pv = PreviewView(c)
                val fut = ProcessCameraProvider.getInstance(c)
                fut.addListener({
                    val provider = fut.get()
                    val preview = Preview.Builder().build().also { it.setSurfaceProvider(pv.surfaceProvider) }
                    val analysis = ImageAnalysis.Builder().setTargetResolution(android.util.Size(1280, 720)).setBackpressureStrategy(ImageAnalysis.STRATEGY_KEEP_ONLY_LATEST).build()
                    analysis.setAnalyzer(executor) { proxy ->
                        val v = if (done) null else readQr(proxy)
                        proxy.close()
                        if (v != null && !done) { done = true; pv.post { onResult(v) } }
                    }
                    provider.unbindAll()
                    provider.bindToLifecycle(owner, CameraSelector.DEFAULT_BACK_CAMERA, preview, analysis)
                }, ContextCompat.getMainExecutor(c))
                pv
            })
        } else {
            Text(stringResource(R.string.camera_needed), Modifier.padding(24.dp))
        }
        Button(onClick = onCancel, Modifier.align(Alignment.BottomCenter).navigationBarsPadding().padding(32.dp)) { Text(stringResource(R.string.cancel)) }
    }
}

/** Lê um QR do plano de luminância do quadro (ZXing, sem bibliotecas nativas). */
private fun readQr(proxy: androidx.camera.core.ImageProxy): String? = try {
    val plane = proxy.planes[0]
    val buf = plane.buffer
    val data = ByteArray(buf.remaining()).also { buf.get(it) }
    val source = PlanarYUVLuminanceSource(data, plane.rowStride, proxy.height, 0, 0, proxy.width, proxy.height, false)
    QRCodeReader().decode(BinaryBitmap(HybridBinarizer(source))).text
} catch (e: Exception) { null }   // quadro sem QR legível
