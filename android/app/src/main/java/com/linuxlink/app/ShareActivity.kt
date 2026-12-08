package com.linuxlink.app

import android.app.Activity
import android.content.Intent
import android.net.Uri
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.widget.Toast
import kotlin.concurrent.thread

/** "Compartilhar" e menu de texto selecionado: arquivos vão para o PC; texto vai para a área de transferência. */
class ShareActivity : Activity() {
    @Suppress("DEPRECATION")
    override fun onCreate(b: Bundle?) {
        super.onCreate(b)
        Sync.ensure(this)
        val uris: List<Uri> = if (intent.action == Intent.ACTION_SEND_MULTIPLE)
            intent.getParcelableArrayListExtra<Uri>(Intent.EXTRA_STREAM) ?: emptyList()
        else listOfNotNull(intent.getParcelableExtra<Uri>(Intent.EXTRA_STREAM))
        val text = (intent.getCharSequenceExtra(Intent.EXTRA_PROCESS_TEXT)
            ?: intent.getCharSequenceExtra(Intent.EXTRA_TEXT))?.toString()
        val p = Prefs(this)
        val app = applicationContext
        fun toast(t: String) = Toast.makeText(app, t, Toast.LENGTH_SHORT).show()
        when {
            !p.paired -> toast("Pareie com o PC primeiro")
            !p.enabled -> toast("O LinuxLink está desligado")
            uris.isNotEmpty() -> { uris.forEach { Transfers.sendUri(this, it) }; toast("Enviando ao PC…") }
            // o app pode ter acabado de abrir: espera a conexão antes de desistir
            !text.isNullOrEmpty() -> thread {
                var wait = 0
                while (!LinkClient.connected && wait++ < 60) Thread.sleep(100)
                val ok = LinkClient.send("clipboard", "text" to text)
                Handler(Looper.getMainLooper()).post { toast(if (ok) "Enviado para o PC" else "PC não conectado") }
            }
        }
        finish()
    }
}
