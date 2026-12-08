package com.linuxlink.app

import android.os.Build
import android.service.quicksettings.Tile
import android.service.quicksettings.TileService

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
            !p.paired -> getString(R.string.tile_unpaired)
            !p.enabled -> getString(R.string.off)
            LinkClient.connected -> getString(R.string.connected)
            else -> getString(R.string.searching_pc)
        }
        t.updateTile()
    }
}
