package com.linuxlink.app

import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.content.*
import android.net.ConnectivityManager
import android.net.Network
import android.net.NetworkCapabilities
import android.net.NetworkRequest
import android.os.BatteryManager
import android.provider.Settings
import androidx.core.app.NotificationCompat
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
        ControlAccess.release(a)   // sobra de um encerramento brusco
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
        LinkClient.onLinkedListeners.add { CardPicture.send(a) }
        LinkClient.onStateChange = {
            try { TileService.requestListeningState(a, ComponentName(a, LinkTile::class.java)) } catch (e: Exception) {}
        }
        LinkClient.rawHandlers["file_start"] = { o -> Transfers.start(a, o) }
        LinkClient.rawHandlers["file_end"] = { o -> Transfers.end(a, o) }
        LinkClient.rawHandlers["file_cancel"] = { o -> Transfers.cancel(o.optInt("tid")) }
        a.getSystemService(ConnectivityManager::class.java).registerNetworkCallback(
            NetworkRequest.Builder().addTransportType(NetworkCapabilities.TRANSPORT_WIFI)
                .removeCapability(NetworkCapabilities.NET_CAPABILITY_NOT_VPN).build(),
            object : ConnectivityManager.NetworkCallback() {
                override fun onAvailable(network: Network) { LinkClient.networkChanged(true) }
                override fun onLost(network: Network) { LinkClient.networkChanged(false) }
            })
        LinkClient.onBytes = { b -> Transfers.chunk(b) }
        LinkClient.onDrop = {
            Transfers.abortAll()
            CastService.stop(a)
            android.os.Handler(a.mainLooper).post {
                MonitorStream.listener?.invoke(org.json.JSONObject().put("type", "mon_stopped").put("reason", a.getString(R.string.connection_lost)))
            }
        }
        LinkClient.handlers["clipboard"] = { o -> ClipSync.setTextFromPc(a, o.optString("text")) }
        ClipSync.listen(a)
        for (type in listOf("mon_ready", "mon_stopped"))
            LinkClient.handlers[type] = { o -> MonitorStream.listener?.invoke(o) }
        LinkClient.handlers["cast_request"] = {
            openFromPc(a, CastRequestActivity::class.java, a.getString(R.string.tap_to_show))
        }
        LinkClient.handlers["pc_wallpaper"] = { o -> PcWallpaper.receive(a, o.optString("image")) }
        LinkClient.handlers["cast_end"] = { CastService.stop(a) }
        LinkClient.handlers["cast_input"] = { o -> ControlService.instance?.handle(o) }
        LinkClient.handlers["mon_open"] = {
            openFromPc(a, MonitorActivity::class.java, a.getString(R.string.tap_to_monitor))
        }
        PhoneData.handlers(a)
    }

    /**
     * O Android só deixa abrir uma tela em segundo plano com a permissão de sobreposição.
     * Sem ela, o pedido do PC vira uma notificação para tocar.
     */
    private fun openFromPc(a: Context, screen: Class<*>, title: String) {
        val intent = Intent(a, screen).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
        if (Settings.canDrawOverlays(a) || MainActivity.visible) { a.startActivity(intent); return }
        val nm = a.getSystemService(NotificationManager::class.java)
        if (!nm.areNotificationsEnabled()) {
            LinkClient.send("unavailable", "message" to a.getString(R.string.enable_overlay))
            return
        }
        nm.createNotificationChannel(NotificationChannel("pc", a.getString(R.string.pc_requests), NotificationManager.IMPORTANCE_HIGH))
        val tap = PendingIntent.getActivity(a, screen.name.hashCode(), intent, PendingIntent.FLAG_IMMUTABLE)
        nm.notify(3, NotificationCompat.Builder(a, "pc").setSmallIcon(R.drawable.ic_stat).setContentTitle(title)
            .setContentIntent(tap).setAutoCancel(true).setTimeoutAfter(60_000).build())
        LinkClient.send("unavailable", "message" to a.getString(R.string.tap_notification))
    }

    private fun sendBattery(i: Intent) {
        val lvl = i.getIntExtra(BatteryManager.EXTRA_LEVEL, -1)
        val scale = i.getIntExtra(BatteryManager.EXTRA_SCALE, 100)
        val st = i.getIntExtra(BatteryManager.EXTRA_STATUS, -1)
        val charging = st == BatteryManager.BATTERY_STATUS_CHARGING || st == BatteryManager.BATTERY_STATUS_FULL
        LinkClient.send("battery", "level" to (lvl * 100 / scale), "charging" to charging)
    }
}
