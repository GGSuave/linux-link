package com.linuxlink.app

import android.content.Context
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.graphics.ImageDecoder
import android.net.Uri
import android.os.Build
import android.util.Base64
import java.io.File

/**
 * A imagem do cartão deste aparelho no PC. O dono escolhe no seletor de fotos: ler o papel de parede
 * exigiria "Acesso a todos os arquivos".
 */
object CardPicture {
    private const val WIDTH = 480
    private fun file(c: Context) = File(c.filesDir, "card.jpg")

    fun has(c: Context) = file(c).exists()

    /** Reduz, guarda e envia. Devolve false se a imagem não puder ser lida. */
    fun set(c: Context, uri: Uri): Boolean = try {
        val big = if (Build.VERSION.SDK_INT >= 28)
            ImageDecoder.decodeBitmap(ImageDecoder.createSource(c.contentResolver, uri)) { d, info, _ ->
                d.allocator = ImageDecoder.ALLOCATOR_SOFTWARE
                val w = info.size.width
                if (w > WIDTH) d.setTargetSize(WIDTH, (info.size.height.toLong() * WIDTH / w).toInt().coerceAtLeast(1))
            }
        else c.contentResolver.openInputStream(uri)!!.use {
            BitmapFactory.decodeStream(it, null, BitmapFactory.Options().apply { inSampleSize = 4 })!!
        }
        file(c).outputStream().use { big.compress(Bitmap.CompressFormat.JPEG, 85, it) }
        send(c)
        true
    } catch (e: Exception) { false }

    fun clear(c: Context) { file(c).delete(); send(c) }

    /** Vazia = sem imagem, para o PC apagar a que tinha. */
    fun send(c: Context) {
        val data = if (has(c)) Base64.encodeToString(file(c).readBytes(), Base64.NO_WRAP) else ""
        LinkClient.send("wallpaper", "image" to data)
    }
}
