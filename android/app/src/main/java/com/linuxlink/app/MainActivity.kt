package com.linuxlink.app

import android.Manifest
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
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.compose.foundation.background
import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Call
import androidx.compose.material.icons.filled.Check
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
        if (result.values.any { !it }) msg = "Se o Android bloqueou: Configurações › Apps › LinuxLink › ⋮ › Permitir configurações restritas"
    }
    val picker = rememberLauncherForActivityResult(ActivityResultContracts.OpenMultipleDocuments()) { uris ->
        uris.forEach { Transfers.sendUri(ctx, it) }
    }
    fun allGranted(list: Array<String>) = list.all { PhoneData.has(ctx, it) }
    val photoPerms = arrayOf(PhoneData.photoPermission())
    val smsPerms = arrayOf(Manifest.permission.READ_SMS, Manifest.permission.SEND_SMS,
        Manifest.permission.RECEIVE_SMS, Manifest.permission.READ_CONTACTS)
    val callPerms = arrayOf(Manifest.permission.READ_PHONE_STATE, Manifest.permission.READ_CALL_LOG,
        Manifest.permission.CALL_PHONE, Manifest.permission.ANSWER_PHONE_CALLS)
    val telephony = ctx.packageManager.hasSystemFeature(PackageManager.FEATURE_TELEPHONY)
    var enabled by remember { mutableStateOf(Prefs(ctx).enabled) }
    var clipByAccess by remember { mutableStateOf(Prefs(ctx).clipByAccess) }
    var controlHelp by remember { mutableStateOf(false) }

    if (scanning) {
        QrScanner(onResult = { text ->
            scanning = false
            if (LinkClient.parsePairingUri(text)) { Prefs(ctx).enabled = true; enabled = true; Sync.ensure(ctx); msg = "" }
            else msg = "Esse QR code não é do LinuxLink"
        }, onCancel = { scanning = false })
        return
    }

    LaunchedEffect(enabledTick) { enabled = Prefs(ctx).enabled }
    val snackbar = remember { SnackbarHostState() }
    LaunchedEffect(msg) { if (msg.isNotEmpty()) { snackbar.showSnackbar(msg); msg = "" } }
    var confirmUnpair by remember { mutableStateOf(false) }
    val paired = LinkClient.pcName.isNotEmpty() || LinkClient.connected

    Scaffold(
        topBar = { CenterAlignedTopAppBar(title = { Text("LinuxLink") }) },
        snackbarHost = { SnackbarHost(snackbar) },
    ) { inner ->
        Column(
            Modifier.fillMaxSize().padding(inner).verticalScroll(rememberScrollState())
                .padding(horizontal = 20.dp, vertical = 8.dp),
            verticalArrangement = Arrangement.spacedBy(12.dp),
        ) {
            StatusCard(paired, enabled)

            if (paired) SwitchRow("Conexão com o PC", "Desligue para pausar tudo", enabled) {
                enabled = it; Sync.setEnabled(ctx, it)
            }

            if (Transfers.label.isNotEmpty()) Card(Modifier.fillMaxWidth(), shape = RoundedCornerShape(20.dp)) {
                Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                    Text(Transfers.label, style = MaterialTheme.typography.bodyMedium, maxLines = 1)
                    LinearProgressIndicator(progress = { Transfers.progress }, modifier = Modifier.fillMaxWidth())
                    if (Transfers.label.startsWith("Enviando"))
                        TextButton(onClick = { Transfers.cancelSending() }, Modifier.align(Alignment.End)) { Text("Cancelar") }
                }
            }

            if (LinkClient.problem.isNotEmpty() && !LinkClient.connected) {
                Card(Modifier.fillMaxWidth(), shape = RoundedCornerShape(20.dp),
                    colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.errorContainer)) {
                    Row(Modifier.padding(16.dp), horizontalArrangement = Arrangement.spacedBy(12.dp)) {
                        Icon(Icons.Filled.Warning, null)
                        Text(LinkClient.problem, style = MaterialTheme.typography.bodyMedium)
                    }
                }
            }

            if (paired) OutlinedButton(onClick = { scanning = true }, Modifier.fillMaxWidth().height(52.dp)) { Text("Ler outro QR code") }
            else Button(onClick = { scanning = true }, Modifier.fillMaxWidth().height(56.dp)) { Text("Ler QR code do PC") }

            if (paired) {
                Button(enabled = LinkClient.connected, onClick = { picker.launch(arrayOf("*/*")) },
                    modifier = Modifier.fillMaxWidth().height(52.dp)) { Text("Enviar arquivos ao PC") }
                FilledTonalButton(enabled = LinkClient.connected, onClick = { ctx.startActivity(Intent(ctx, MonitorActivity::class.java)) },
                    modifier = Modifier.fillMaxWidth().height(52.dp)) { Text("Usar como segunda tela do PC") }
                FilledTonalButton(enabled = LinkClient.connected, onClick = { ctx.startActivity(Intent(ctx, CastRequestActivity::class.java)) },
                    modifier = Modifier.fillMaxWidth().height(52.dp)) { Text("Mostrar minha tela no PC") }
            }

            key(refresh) {
                val notifOk = Build.VERSION.SDK_INT < 33 || PhoneData.has(ctx, Manifest.permission.POST_NOTIFICATIONS)
                val overlayOk = Settings.canDrawOverlays(ctx)
                val controlOk = ControlAccess.canToggle(ctx) || ControlAccess.enabled(ctx)
                val pending = !listenerOk || !batteryOk || !notifOk || !overlayOk || !controlOk || !allGranted(photoPerms) ||
                    (telephony && (!allGranted(smsPerms) || !allGranted(callPerms)))
                if (pending) SectionTitle("Para ativar")
                if (!listenerOk) PermCard("Notificações", "Necessário também para ficar conectado em segundo plano", Icons.Filled.Notifications) {
                    ctx.startActivity(Intent(Settings.ACTION_NOTIFICATION_LISTENER_SETTINGS))
                }
                if (!batteryOk) PermCard("Segundo plano", "Para a conexão não cair com a tela apagada", Icons.Filled.Settings) {
                    ctx.startActivity(Intent(Settings.ACTION_REQUEST_IGNORE_BATTERY_OPTIMIZATIONS, Uri.parse("package:${ctx.packageName}")))
                }
                if (!notifOk) PermCard("Avisos do app", "Botão para parar o espelhamento e pedidos do PC", Icons.Filled.Warning) {
                    perms.launch(arrayOf(Manifest.permission.POST_NOTIFICATIONS))
                }
                if (!overlayOk) PermCard("Abrir pelo PC", "Abrir o espelhamento e a segunda tela sem tocar no aparelho", Icons.Filled.Share) {
                    ctx.startActivity(Intent(Settings.ACTION_MANAGE_OVERLAY_PERMISSION, Uri.parse("package:${ctx.packageName}")))
                }
                if (!controlOk) PermCard("Controle pelo PC", "Clicar e digitar durante o espelhamento", Icons.Filled.Phone) { controlHelp = true }
                if (!allGranted(photoPerms)) PermCard("Fotos", "Ver suas fotos no PC", Icons.Filled.Face) { perms.launch(photoPerms) }
                if (telephony && !allGranted(smsPerms)) PermCard("SMS e contatos", "Ler e enviar SMS pelo PC", Icons.Filled.Email) { perms.launch(smsPerms) }
                if (telephony && !allGranted(callPerms)) PermCard("Chamadas", "Atender, recusar e ligar pelo PC", Icons.Filled.Call) { perms.launch(callPerms) }

                if (paired) {
                    SectionTitle("Área de transferência")
                    Text("O que você copia no PC chega aqui sozinho. Daqui para o PC: selecione um texto e toque em “Enviar para o PC”, use o botão dos Ajustes rápidos ou ative a opção abaixo.",
                        style = MaterialTheme.typography.bodySmall)
                    if (!ClipSync.canAuto(ctx)) SwitchRow("Cópia automática", "Envia ao tocar em “Copiar”. Usa a Acessibilidade, sempre ligada", clipByAccess) {
                        clipByAccess = it; Prefs(ctx).clipByAccess = it
                        if (it && !ControlAccess.enabled(ctx)) {
                            if (ControlAccess.canToggle(ctx)) ControlAccess.set(ctx, true) else controlHelp = true
                        }
                        refresh++
                    }
                    if (Build.VERSION.SDK_INT >= 33) OutlinedButton(onClick = {
                        ctx.getSystemService(StatusBarManager::class.java).requestAddTileService(
                            ComponentName(ctx, ClipTile::class.java), "Enviar cópia",
                            android.graphics.drawable.Icon.createWithResource(ctx, R.drawable.ic_stat), ctx.mainExecutor) {}
                    }, Modifier.fillMaxWidth()) { Text("Adicionar botão “Enviar cópia”") }

                    if (!clipByAccess) {
                        var off by remember { mutableStateOf(ControlAccess.offAfterUse(ctx)) }
                        SwitchRow("Desligar o controle depois de usar", "Para apps de banco. Sem isto ele fica ligado", off) {
                            off = it; Prefs(ctx).setOffAfterUse(it)
                        }
                    }
                }
            }

            if (paired) {
                if (Build.VERSION.SDK_INT >= 33) OutlinedButton(onClick = {
                    ctx.getSystemService(StatusBarManager::class.java).requestAddTileService(
                        ComponentName(ctx, LinkTile::class.java), "LinuxLink",
                        android.graphics.drawable.Icon.createWithResource(ctx, R.drawable.ic_stat), ctx.mainExecutor) {}
                }, Modifier.fillMaxWidth()) { Text("Adicionar botão aos Ajustes rápidos") }
                TextButton(onClick = { confirmUnpair = true }, Modifier.align(Alignment.CenterHorizontally)) { Text("Desparear") }
            }
            Spacer(Modifier.height(16.dp))
        }
    }

    if (controlHelp) AlertDialog(
        onDismissRequest = { controlHelp = false },
        title = { Text("Ativar a Acessibilidade") },
        text = { Text("1. Toque em “Abrir Acessibilidade”, entre em “Apps instalados” e ligue “LinuxLink (controle pelo PC)”.\n\n2. Se o Android disser que a configuração é restrita: toque em “Dados do app”, depois em ⋮ › “Permitir configurações restritas”, e repita o passo 1.\n\nNão precisa de computador nem de depuração.") },
        confirmButton = { TextButton(onClick = {
            controlHelp = false; ctx.startActivity(Intent(Settings.ACTION_ACCESSIBILITY_SETTINGS))
        }) { Text("Abrir Acessibilidade") } },
        dismissButton = { TextButton(onClick = {
            ctx.startActivity(Intent(Settings.ACTION_APPLICATION_DETAILS_SETTINGS, Uri.parse("package:${ctx.packageName}")))
        }) { Text("Dados do app") } },
    )

    if (confirmUnpair) AlertDialog(
        onDismissRequest = { confirmUnpair = false },
        title = { Text("Desparear?") },
        text = { Text("Você vai precisar ler um QR code novo para reconectar.") },
        confirmButton = { TextButton(onClick = {
            confirmUnpair = false; Sync.forget(ctx)
        }) { Text("Desparear") } },
        dismissButton = { TextButton(onClick = { confirmUnpair = false }) { Text("Cancelar") } },
    )
}

@Composable
private fun StatusCard(paired: Boolean, enabled: Boolean) {
    val c = MaterialTheme.colorScheme
    val on = LinkClient.connected
    Card(Modifier.fillMaxWidth(), shape = RoundedCornerShape(28.dp),
        colors = CardDefaults.cardColors(containerColor = if (on) c.primaryContainer else c.surfaceVariant)) {
        Column(Modifier.fillMaxWidth().padding(28.dp), horizontalAlignment = Alignment.CenterHorizontally,
            verticalArrangement = Arrangement.spacedBy(8.dp)) {
            Box(Modifier.size(80.dp).clip(CircleShape).background(if (on) c.primary else c.outline), contentAlignment = Alignment.Center) {
                Icon(if (on) Icons.Filled.Check else Icons.Filled.Phone, null, Modifier.size(40.dp), tint = c.surface)
            }
            Text(if (paired) LinkClient.pcName.ifEmpty { "Seu PC" } else "Nenhum PC pareado",
                style = MaterialTheme.typography.headlineSmall, textAlign = TextAlign.Center)
            Text(if (!paired) "Abra o LinuxLink no PC e clique em “Adicionar celular”." else if (!enabled) "Desligado" else LinkClient.state,
                style = MaterialTheme.typography.bodyMedium, textAlign = TextAlign.Center)
            if (paired && enabled && !on && LinkClient.state != "Pareamento recusado")
                LinearProgressIndicator(Modifier.padding(top = 8.dp).fillMaxWidth(0.6f))
        }
    }
}

@Composable
private fun SwitchRow(title: String, subtitle: String, checked: Boolean, onChange: (Boolean) -> Unit) {
    Row(Modifier.fillMaxWidth().padding(horizontal = 4.dp), verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(12.dp)) {
        Column(Modifier.weight(1f)) {
            Text(title, style = MaterialTheme.typography.titleMedium)
            Text(subtitle, style = MaterialTheme.typography.bodySmall)
        }
        Switch(checked = checked, onCheckedChange = onChange)
    }
}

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
            FilledTonalButton(onClick = onClick) { Text("Ativar") }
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
            Text("Permita o acesso à câmera para ler o QR code.", Modifier.padding(24.dp))
        }
        Button(onClick = onCancel, Modifier.align(Alignment.BottomCenter).navigationBarsPadding().padding(32.dp)) { Text("Cancelar") }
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
