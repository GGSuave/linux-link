package com.linuxlink.app

import android.content.Context
import android.graphics.BitmapFactory
import android.util.Base64
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.asImageBitmap
import java.io.File

/** Papel de parede que o PC manda, guardado por PC para aparecer também sem conexão. */
object PcWallpaper {
    /** Muda a cada imagem recebida, para a tela recarregar. */
    var version by mutableIntStateOf(0)
        private set

    private fun file(c: Context) = File(c.filesDir, "pcwall-" + Prefs(c).fingerprint.filter { it.isLetterOrDigit() } + ".jpg")

    fun receive(c: Context, base64: String) {
        try {
            if (base64.isEmpty()) file(c).delete()
            else if (base64.length <= 2_000_000) file(c).writeBytes(Base64.decode(base64, Base64.DEFAULT))
            version++
        } catch (e: Exception) { /* imagem ruim ou sem espaço: fica a anterior */ }
    }

    fun load(c: Context): ImageBitmap? = BitmapFactory.decodeFile(file(c).path)?.asImageBitmap()
}
