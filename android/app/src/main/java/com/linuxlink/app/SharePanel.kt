package com.linuxlink.app

import android.content.Context
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.net.Uri
import android.provider.OpenableColumns
import androidx.compose.foundation.Image
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.selection.selectable
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

/** Tela do "Compartilhar": o que vai, para qual PC, e se é para salvar ou só copiar. */
@Composable
fun SharePanel(uris: List<Uri>, close: () -> Unit) {
    val ctx = LocalContext.current
    val scope = rememberCoroutineScope()
    var preview by remember { mutableStateOf<Bitmap?>(null) }
    var name by remember { mutableStateOf("") }
    var target by remember { mutableStateOf(Prefs(ctx).fingerprint) }
    var busy by remember { mutableStateOf(false) }
    var failed by remember { mutableStateOf(false) }
    LaunchedEffect(uris) {
        withContext(Dispatchers.IO) {
            name = displayName(ctx, uris.first())
            preview = thumbnail(ctx, uris.first())
        }
    }

    // o PC ativo mais os outros já pareados; a troca de PC atualiza a lista
    val active = remember(LinkClient.pcName, LinkClient.saved) { Prefs(ctx).fingerprint }
    val pcs = listOf(active to LinkClient.pcName) + LinkClient.saved.map { it.fp to it.name }

    fun send(purpose: String) {
        busy = true; failed = false
        scope.launch {
            if (target != Prefs(ctx).fingerprint) {   // fica no PC escolhido depois do envio
                LinkClient.switchTo(target)
            }
            Sync.ensure(ctx)
            var wait = 0
            while (!LinkClient.connected && wait++ < 150) delay(100)
            if (!LinkClient.connected) { busy = false; failed = true; return@launch }
            val batch = if (purpose == "copy") System.currentTimeMillis() else null
            uris.forEach { Transfers.sendUri(ctx, it, purpose, batch) }
            close()
        }
    }

    Column(Modifier.safeDrawingPadding().padding(20.dp).verticalScroll(rememberScrollState()),
        verticalArrangement = Arrangement.spacedBy(12.dp)) {
        Text(stringResource(R.string.share_title), style = MaterialTheme.typography.headlineSmall)
        preview?.let { Image(it.asImageBitmap(), null, Modifier.fillMaxWidth().heightIn(max = 260.dp)) }
        Text(if (uris.size == 1) name else stringResource(R.string.share_count, uris.size))
        Text(stringResource(R.string.share_pc), style = MaterialTheme.typography.titleSmall)
        pcs.forEach { (fp, pc) ->
            Row(Modifier.fillMaxWidth().selectable(fp == target, enabled = !busy) { target = fp }.padding(vertical = 6.dp),
                verticalAlignment = Alignment.CenterVertically) {
                RadioButton(fp == target, null, enabled = !busy)
                Spacer(Modifier.width(12.dp))
                Text(pc)
            }
        }
        if (failed) Text(stringResource(R.string.pc_not_connected), color = MaterialTheme.colorScheme.error)
        if (busy) LinearProgressIndicator(Modifier.fillMaxWidth())
        Button({ send("file") }, Modifier.fillMaxWidth(), enabled = !busy) { Text(stringResource(R.string.share_save)) }
        FilledTonalButton({ send("copy") }, Modifier.fillMaxWidth(), enabled = !busy) { Text(stringResource(R.string.share_copy)) }
        TextButton(close, Modifier.fillMaxWidth()) { Text(stringResource(R.string.share_cancel)) }
    }
}

private fun displayName(c: Context, uri: Uri): String = try {
    c.contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use {
        if (it.moveToFirst()) it.getString(0) else null
    }
} catch (e: Exception) { null } ?: uri.lastPathSegment ?: ""

/** Miniatura da imagem, reduzida para não carregar uma foto inteira na memória. */
private fun thumbnail(c: Context, uri: Uri): Bitmap? = try {
    if (c.contentResolver.getType(uri)?.startsWith("image/") != true) null else {
        val o = BitmapFactory.Options().apply { inJustDecodeBounds = true }
        c.contentResolver.openInputStream(uri)?.use { BitmapFactory.decodeStream(it, null, o) }
        o.inSampleSize = 1
        while (maxOf(o.outWidth, o.outHeight) / o.inSampleSize > 1600) o.inSampleSize *= 2
        o.inJustDecodeBounds = false
        c.contentResolver.openInputStream(uri)?.use { BitmapFactory.decodeStream(it, null, o) }
    }
} catch (e: Exception) { null }
