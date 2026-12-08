package com.linuxlink.app

import android.app.Activity
import android.content.Intent
import android.net.Uri
import android.os.Bundle
import android.widget.Toast

/** Alvo do menu "Compartilhar": arquivos vão para o PC; texto puro vai para a área de transferência. */
class ShareActivity : Activity() {
    @Suppress("DEPRECATION")
    override fun onCreate(b: Bundle?) {
        super.onCreate(b)
        Sync.ensure(this)
        val uris: List<Uri> = if (intent.action == Intent.ACTION_SEND_MULTIPLE)
            intent.getParcelableArrayListExtra<Uri>(Intent.EXTRA_STREAM) ?: emptyList()
        else listOfNotNull(intent.getParcelableExtra<Uri>(Intent.EXTRA_STREAM))
        val text = intent.getStringExtra(Intent.EXTRA_TEXT)
        val msg = when {
            !Prefs(this).paired -> "Pareie com o PC primeiro"
            uris.isNotEmpty() -> { uris.forEach { Transfers.sendUri(this, it) }; "Enviando ao PC…" }
            !text.isNullOrEmpty() && LinkClient.send("clipboard", "text" to text) -> "Enviado para o PC"
            else -> "PC não conectado"
        }
        Toast.makeText(this, msg, Toast.LENGTH_SHORT).show()
        finish()
    }
}
