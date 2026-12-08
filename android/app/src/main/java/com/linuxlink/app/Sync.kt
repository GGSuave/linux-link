package com.linuxlink.app

import android.content.*
import android.os.BatteryManager
import android.service.quicksettings.TileService

/**
 * Liga as funções à conexão. Não usa serviço em primeiro plano (sem notificação fixa):
 * o processo é mantido vivo pelo serviço de notificações do Android.
 */
object Sync {
    private var app: Context? = null
    private var discovery: Discovery? = null

    @Synchronized fun ensure(c: Context) {
        LinkClient.init(c)
        val a = app ?: c.applicationContext.also { app = it; setup(it) }
        PhoneData.register(a)
        if (CastService.running == null) ControlAccess.set(a, false)   // sobra de um encerramento brusco
        val p = Prefs(a)
        if (p.paired && p.enabled) { discovery?.start(); LinkClient.start() }
    }

    fun setEnabled(c: Context, on: Boolean) {
        Prefs(c).enabled = on
        if (on) ensure(c) else { discovery?.stop(); LinkClient.stop() }
    }

    fun forget(c: Context) { discovery?.stop(); LinkClient.unpair() }

    private fun setup(a: Context) {
        discovery = Discovery(a, Prefs(a)) { h, p -> LinkClient.onDiscovered(h, p) }
        val battery = object : BroadcastReceiver() {
            override fun onReceive(c: Context, i: Intent) { sendBattery(i) }
        }
        a.registerReceiver(battery, IntentFilter(Intent.ACTION_BATTERY_CHANGED))
        LinkClient.onLinkedListeners.add {
            a.registerReceiver(null, IntentFilter(Intent.ACTION_BATTERY_CHANGED))?.let { sendBattery(it) }
        }
        LinkClient.onStateChange = {
            try { TileService.requestListeningState(a, ComponentName(a, LinkTile::class.java)) } catch (e: Exception) {}
        }
        LinkClient.rawHandlers["file_start"] = { o -> Transfers.start(a, o) }
        LinkClient.rawHandlers["file_end"] = { o -> Transfers.end(a, o) }
        LinkClient.onBytes = { b -> Transfers.chunk(b) }
        LinkClient.onDrop = {
            Transfers.abortAll()
            CastService.stop(a)
            android.os.Handler(a.mainLooper).post {
                MonitorStream.listener?.invoke(org.json.JSONObject().put("type", "mon_stopped").put("reason", "Conexão com o PC perdida."))
            }
        }
        LinkClient.handlers["clipboard"] = { o -> ClipSync.setTextFromPc(a, o.optString("text")) }
        ClipSync.listen(a)
        for (type in listOf("mon_ready", "mon_stopped"))
            LinkClient.handlers[type] = { o -> MonitorStream.listener?.invoke(o) }
        LinkClient.handlers["cast_request"] = {
            a.startActivity(Intent(a, CastRequestActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK))
        }
        LinkClient.handlers["cast_end"] = { CastService.stop(a) }
        LinkClient.handlers["cast_input"] = { o -> ControlService.instance?.handle(o) }
        LinkClient.handlers["mon_open"] = {
            // abrir em segundo plano depende da permissão de sobreposição
            a.startActivity(Intent(a, MonitorActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK))
        }
        PhoneData.handlers(a)
    }

    private fun sendBattery(i: Intent) {
        val lvl = i.getIntExtra(BatteryManager.EXTRA_LEVEL, -1)
        val scale = i.getIntExtra(BatteryManager.EXTRA_SCALE, 100)
        val st = i.getIntExtra(BatteryManager.EXTRA_STATUS, -1)
        val charging = st == BatteryManager.BATTERY_STATUS_CHARGING || st == BatteryManager.BATTERY_STATUS_FULL
        LinkClient.send("battery", "level" to (lvl * 100 / scale), "charging" to charging)
    }
}
