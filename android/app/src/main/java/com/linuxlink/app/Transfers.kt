package com.linuxlink.app

import android.content.ContentValues
import android.content.Context
import android.net.Uri
import android.os.Build
import android.os.Environment
import android.os.Handler
import android.os.Looper
import android.provider.MediaStore
import android.provider.OpenableColumns
import android.widget.Toast
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import okio.ByteString
import okio.ByteString.Companion.toByteString
import org.json.JSONObject
import java.io.ByteArrayInputStream
import java.io.File
import java.io.InputStream
import java.io.OutputStream
import java.nio.ByteBuffer
import java.util.concurrent.ConcurrentHashMap
import java.util.concurrent.Executors
import java.util.concurrent.atomic.AtomicInteger

/** Arquivos nos dois sentidos: file_start, blocos binários [tid|dados], file_end. */
object Transfers {
    private const val CHUNK = 256 * 1024
    private val io = Executors.newSingleThreadExecutor()
    private val main = Handler(Looper.getMainLooper())
    private val nextTid = AtomicInteger(1)

    private class Incoming(val label: String, val size: Long, val out: OutputStream, val done: (Boolean) -> Unit) {
        var got = 0L
    }
    private val incoming = ConcurrentHashMap<Int, Incoming>()
    private val cancelled: MutableSet<Int> = ConcurrentHashMap.newKeySet()

    /** O que aparece no cartão de progresso do app. */
    var label by mutableStateOf("")
        private set
    var progress by mutableFloatStateOf(0f)
        private set
    /** O cartão mostra um envio (que pode ser cancelado). */
    var sending by mutableStateOf(false)
        private set
    private var currentOut = 0

    private fun show(text: String, done: Long, size: Long, out: Boolean = false) {
        val p = if (size > 0) (done.toFloat() / size).coerceIn(0f, 1f) else 0f
        main.post { label = text; progress = p; sending = out }
    }
    private fun hide() { main.post { label = ""; progress = 0f; sending = false } }

    /** O PC recusou ou cancelou o envio deste arquivo. */
    fun cancel(tid: Int) { cancelled.add(tid) }
    fun cancelSending() { if (currentOut != 0) cancel(currentOut) }

    private fun toast(c: Context, t: String) { main.post { Toast.makeText(c, t, Toast.LENGTH_SHORT).show() } }

    fun start(c: Context, o: JSONObject) {
        val tid = o.optInt("tid")
        val name = File(o.optString("name", "file")).name.trimStart('.').ifEmpty { "file" }
        val mime = o.optString("mime", "application/octet-stream")
        val size = o.optLong("size")
        val receiving = c.getString(R.string.receiving, name)
        try {
            incoming[tid] = if (o.optString("purpose") == "clipboard") {
                val f = File(File(c.cacheDir, "clip").apply { mkdirs() }, "clipboard.png")
                Incoming(receiving, size, f.outputStream()) { ok -> if (ok) main.post { ClipSync.setImageFromPc(c, f) } }
            } else if (Build.VERSION.SDK_INT >= 29) {
                val values = ContentValues().apply {
                    put(MediaStore.Downloads.DISPLAY_NAME, name)
                    put(MediaStore.Downloads.MIME_TYPE, mime)
                    put(MediaStore.Downloads.RELATIVE_PATH, Environment.DIRECTORY_DOWNLOADS + "/LinuxLink")
                    put(MediaStore.Downloads.IS_PENDING, 1)
                }
                val uri = c.contentResolver.insert(MediaStore.Downloads.EXTERNAL_CONTENT_URI, values) ?: return
                Incoming(receiving, size, c.contentResolver.openOutputStream(uri)!!) { ok ->
                    if (ok) {
                        c.contentResolver.update(uri, ContentValues().apply { put(MediaStore.Downloads.IS_PENDING, 0) }, null, null)
                        toast(c, c.getString(R.string.received_downloads, name))
                    } else c.contentResolver.delete(uri, null, null)
                }
            } else {
                val f = File(c.getExternalFilesDir(Environment.DIRECTORY_DOWNLOADS), name)
                Incoming(receiving, size, f.outputStream()) { ok -> if (ok) toast(c, c.getString(R.string.received, f.path)) else f.delete() }
            }
        } catch (e: Exception) { toast(c, c.getString(R.string.save_failed, name)) }
    }

    fun chunk(b: ByteString) {
        if (b.size < 4) return
        val tid = ByteBuffer.wrap(b.substring(0, 4).toByteArray()).int
        if (tid == 0) { MonitorStream.push(b.substring(4).toByteArray()); return }
        val t = incoming[tid] ?: return
        try {
            val d = b.substring(4).toByteArray()
            val before = if (t.size > 0) t.got * 50 / t.size else 0
            t.out.write(d); t.got += d.size
            if (t.size > 1_000_000 && t.got * 50 / t.size != before) show(t.label, t.got, t.size)
        } catch (e: Exception) { incoming.remove(tid); finish(t, false) }
    }

    fun end(c: Context, o: JSONObject) {
        val t = incoming.remove(o.optInt("tid")) ?: return
        finish(t, t.got == t.size)
    }

    fun abortAll() { incoming.keys.toList().forEach { k -> incoming.remove(k)?.let { finish(it, false) } } }

    private fun finish(t: Incoming, ok: Boolean) {
        hide()
        try { t.out.close(); t.done(ok) } catch (e: Exception) {}
    }

    /** Abre o conteúdo já na thread chamadora (a permissão do Compartilhar vale só enquanto a tela existe). */
    /** [batch] junta os arquivos de um mesmo "Só copiar" numa cópia só no PC. */
    fun sendUri(c: Context, uri: Uri, purpose: String = "file", batch: Long? = null) {
        val app = c.applicationContext
        try {
            var name = uri.lastPathSegment ?: "file"
            var size = -1L
            app.contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME, OpenableColumns.SIZE), null, null, null)?.use {
                if (it.moveToFirst()) {
                    it.getString(0)?.let { n -> name = n }
                    if (!it.isNull(1)) size = it.getLong(1)
                }
            }
            if (size < 0) size = app.contentResolver.openFileDescriptor(uri, "r")?.use { it.statSize } ?: -1
            val mime = app.contentResolver.getType(uri) ?: "application/octet-stream"
            if (size < 0) { toast(app, app.getString(R.string.size_unknown, name)); return }
            val stream = app.contentResolver.openInputStream(uri) ?: return
            push(app, name, mime, purpose, size, stream, batch)
        } catch (e: Exception) { toast(app, app.getString(R.string.read_failed)) }
    }

    fun sendBytes(c: Context, name: String, mime: String, purpose: String, data: ByteArray) =
        push(c.applicationContext, name, mime, purpose, data.size.toLong(), ByteArrayInputStream(data))

    private fun push(c: Context, name: String, mime: String, purpose: String, size: Long, stream: InputStream, batch: Long? = null) {
        // a área de transferência automática vai em silêncio; o que o dono mandou mostra andamento
        val visible = purpose != "clipboard"
        io.execute {
            stream.use { input ->
                var wait = 0
                while (!LinkClient.connected && wait++ < 60) Thread.sleep(100)
                val tid = nextTid.getAndIncrement()
                val session = LinkClient.session
                fun alive() = LinkClient.session == session && tid !in cancelled
                if (visible) { currentOut = tid; show(c.getString(R.string.sending, name), 0, size, true) }
                var ok = LinkClient.send("file_start", "tid" to tid, "name" to name, "mime" to mime,
                    "purpose" to purpose, "size" to size, "batch" to batch)
                val buf = ByteArray(CHUNK + 4)
                ByteBuffer.wrap(buf).putInt(tid)
                var sent = 0L
                try {
                    while (ok && alive()) {
                        val n = input.read(buf, 4, CHUNK)
                        if (n < 0) break
                        while (alive() && LinkClient.connected && LinkClient.queueSize() > 4L * 1024 * 1024) Thread.sleep(10)
                        ok = alive() && LinkClient.sendBinary(buf.toByteString(0, n + 4))
                        sent += n
                        if (visible) show(c.getString(R.string.sending, name), sent, size, true)
                    }
                } catch (e: Exception) { ok = false }
                // cancelado aqui: o fim antecipado faz o PC descartar o pedaço
                val sameSession = LinkClient.session == session
                ok = ok && alive() && sent == size
                if (sameSession) { val ended = LinkClient.send("file_end", "tid" to tid); ok = ok && ended }
                cancelled.remove(tid); currentOut = 0; hide()
                if (visible) toast(c, c.getString(if (ok) R.string.sent else R.string.send_failed, name))
            }
        }
    }
}
