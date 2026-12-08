package com.linuxlink.app

import android.app.Activity
import android.content.Intent
import android.net.Uri
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.widget.Toast
import kotlin.concurrent.thread

/** "Compartilhar": arquivos vão para o PC; texto vai para a área de transferência. */
class ShareActivity : Activity() {
    @Suppress("DEPRECATION")
    override fun onCreate(b: Bundle?) {
        super.onCreate(b)
        Sync.ensure(this)
        val uris: List<Uri> = if (intent.action == Intent.ACTION_SEND_MULTIPLE)
            intent.getParcelableArrayListExtra<Uri>(Intent.EXTRA_STREAM) ?: emptyList()
        else listOfNotNull(intent.getParcelableExtra<Uri>(Intent.EXTRA_STREAM))
        val text = intent.getCharSequenceExtra(Intent.EXTRA_TEXT)?.toString()
        val p = Prefs(this)
        val app = applicationContext
        fun toast(t: String) = Toast.makeText(app, t, Toast.LENGTH_SHORT).show()
        when {
            !p.paired -> toast(getString(R.string.pair_first))
            !p.enabled -> toast(getString(R.string.app_off))
            uris.isNotEmpty() -> { uris.forEach { Transfers.sendUri(this, it) }; toast(getString(R.string.sending_to_pc)) }
            // o app pode ter acabado de abrir: espera a conexão antes de desistir
            !text.isNullOrEmpty() -> thread {
                var wait = 0
                while (!LinkClient.connected && wait++ < 60) Thread.sleep(100)
                val ok = LinkClient.send("clipboard", "text" to text)
                Handler(Looper.getMainLooper()).post { toast(app.getString(if (ok) R.string.sent_to_pc else R.string.pc_not_connected)) }
            }
        }
        finish()
    }
}
