package com.linuxlink.app

import android.Manifest
import android.app.Activity
import android.content.*
import android.content.pm.PackageManager
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import android.provider.Settings
import android.widget.Toast
import androidx.core.content.FileProvider
import java.io.File
import java.security.MessageDigest

/**
 * Área de transferência (texto e imagem).
 * O Android 10+ só deixa ler quem está em foco. Com READ_LOGS + sobreposição (dadas por adb),
 * percebemos a cópia pelo aviso "Denying clipboard access" e abrimos uma tela invisível por um
 * instante para ler.
 */
object ClipSync {
    @Volatile private var ignoreUntil = 0L
    @Volatile private var lastLaunch = 0L
    private var watcher: Thread? = null

    private fun hash(b: ByteArray) = MessageDigest.getInstance("SHA-1").digest(b).joinToString("") { "%02x".format(it) }

    fun listen(a: Context) {
        // registrar o ouvinte também é o que faz o sistema gerar o aviso quando estamos em segundo plano
        a.getSystemService(ClipboardManager::class.java).addPrimaryClipChangedListener { sendCurrent(a) }
    }

    private fun lastHash(c: Context) = Prefs(c).clipHash
    private fun remember(c: Context, h: String) { Prefs(c).clipHash = h }

    fun setTextFromPc(c: Context, text: String) {
        remember(c, hash(text.toByteArray())); ignoreUntil = SystemClock.elapsedRealtime() + 2000
        c.getSystemService(ClipboardManager::class.java).setPrimaryClip(ClipData.newPlainText("LinuxLink", text))
    }

    fun setImageFromPc(c: Context, f: File) {
        remember(c, hash(f.readBytes())); ignoreUntil = SystemClock.elapsedRealtime() + 2000
        val uri = FileProvider.getUriForFile(c, "com.linuxlink.app.files", f)
        c.getSystemService(ClipboardManager::class.java)
            .setPrimaryClip(ClipData.newUri(c.contentResolver, "LinuxLink", uri))
    }

    /** Envia o que está copiado, se for novo (ou sempre, com force). Só funciona quando temos o foco. */
    fun sendCurrent(c: Context, force: Boolean = false): Boolean {
        if (!LinkClient.connected) return false
        val clip = try { c.getSystemService(ClipboardManager::class.java).primaryClip } catch (e: Exception) { null } ?: return false
        // senhas marcadas como sensíveis não saem do celular
        if (clip.description.extras?.getBoolean("android.content.extra.IS_SENSITIVE") == true) return false
        val item = clip.getItemAt(0) ?: return false
        val uri = item.uri
        val mime = uri?.let { c.contentResolver.getType(it) }
        if (uri != null && mime?.startsWith("image/") == true) {
            val data = try { c.contentResolver.openInputStream(uri)?.use { it.readBytes() } } catch (e: Exception) { null } ?: return false
            if (data.size > 25 * 1024 * 1024) return false
            val h = hash(data)
            if (!force && h == lastHash(c)) return false
            remember(c, h)
            Transfers.sendBytes(c, "clipboard.png", mime, "clipboard", data)
            return true
        }
        val text = item.text?.toString()
        if (text.isNullOrEmpty() || text.length > 500_000) return false
        val h = hash(text.toByteArray())
        if (!force && h == lastHash(c)) return false
        if (!LinkClient.send("clipboard", "text" to text)) return false
        remember(c, h)
        return true
    }

    fun canAuto(c: Context) =
        c.checkSelfPermission(Manifest.permission.READ_LOGS) == PackageManager.PERMISSION_GRANTED &&
            Settings.canDrawOverlays(c)

    /** Chamado com o app na tela (o Android 13+ só libera os logs assim). */
    @Synchronized fun startWatcher(c: Context) {
        val a = c.applicationContext
        if (!canAuto(a) || watcher?.isAlive == true) return
        watcher = Thread({
            try {
                val p = ProcessBuilder("logcat", "-T", "1", "-v", "brief", "ClipboardService:E", "*:S").start()
                p.inputStream.bufferedReader().forEachLine { line ->
                    val now = SystemClock.elapsedRealtime()
                    if (line.contains(a.packageName) && now > ignoreUntil && now - lastLaunch > 1000 && LinkClient.connected) {
                        lastLaunch = now
                        Handler(Looper.getMainLooper()).postDelayed({
                            a.startActivity(Intent(a, ClipReaderActivity::class.java)
                                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK or Intent.FLAG_ACTIVITY_NO_ANIMATION))
                        }, 150)
                    }
                }
            } catch (e: Exception) {}
        }, "clip-watch").also { it.isDaemon = true; it.start() }
    }
}

/** Tela invisível: ganha o foco, lê a área de transferência e fecha. "manual" = pedido pelo botão. */
class ClipReaderActivity : Activity() {
    override fun onCreate(b: Bundle?) {
        super.onCreate(b)
        Sync.ensure(this)
        Handler(Looper.getMainLooper()).postDelayed({ if (!isFinishing) finish() }, 4000)
    }
    override fun onWindowFocusChanged(hasFocus: Boolean) {
        super.onWindowFocusChanged(hasFocus)
        if (!hasFocus || isFinishing || done) return
        done = true
        if (!intent.getBooleanExtra("manual", false)) { ClipSync.sendCurrent(this); close(); return }
        // a conexão pode estar voltando: espera um pouco, ainda com o foco
        val h = Handler(Looper.getMainLooper())
        fun attempt(left: Int) {
            if (isFinishing) return
            if (!LinkClient.connected && left > 0) { h.postDelayed({ attempt(left - 1) }, 200); return }
            val msg = if (ClipSync.sendCurrent(this, force = true)) "Enviado ao PC"
                      else if (!LinkClient.connected) "PC não conectado" else "Não há nada copiado para enviar"
            Toast.makeText(applicationContext, msg, Toast.LENGTH_SHORT).show()
            close()
        }
        attempt(15)
    }

    private var done = false

    private fun close() {
        finish()
        @Suppress("DEPRECATION")
        overridePendingTransition(0, 0)
    }
}
