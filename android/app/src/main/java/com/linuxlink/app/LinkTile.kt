package com.linuxlink.app

import android.app.PendingIntent
import android.content.Intent
import android.os.Build
import android.service.quicksettings.Tile
import android.service.quicksettings.TileService

/** Botão que manda o que está copiado para o PC, sem depender de permissões especiais. */
class ClipTile : TileService() {
    override fun onStartListening() {
        Sync.ensure(this)
        qsTile?.apply { state = Tile.STATE_INACTIVE; label = "Enviar cópia"; updateTile() }
    }

    @Suppress("DEPRECATION")
    override fun onClick() {
        val i = Intent(this, ClipReaderActivity::class.java).putExtra("manual", true)
            .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK or Intent.FLAG_ACTIVITY_NO_ANIMATION)
        if (Build.VERSION.SDK_INT >= 34)
            startActivityAndCollapse(PendingIntent.getActivity(this, 1, i, PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT))
        else startActivityAndCollapse(i)
    }
}

/** Botão nos Ajustes rápidos: mostra o estado e liga/desliga a sincronização. */
class LinkTile : TileService() {
    override fun onStartListening() { Sync.ensure(this); render() }

    override fun onClick() {
        val p = Prefs(this)
        if (p.paired) { Sync.setEnabled(this, !p.enabled); render() }
    }

    private fun render() {
        val t = qsTile ?: return
        val p = Prefs(this)
        t.state = if (p.paired && p.enabled) Tile.STATE_ACTIVE else Tile.STATE_INACTIVE
        t.label = "LinuxLink"
        if (Build.VERSION.SDK_INT >= 29) t.subtitle = when {
            !p.paired -> "Não pareado"
            !p.enabled -> "Desligado"
            LinkClient.connected -> "Conectado"
            else -> "Procurando PC"
        }
        t.updateTile()
    }
}
