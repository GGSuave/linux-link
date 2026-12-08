package com.linuxlink.app

import android.content.Context
import android.net.nsd.NsdManager
import android.net.nsd.NsdServiceInfo
import android.os.Handler
import android.os.Looper
import java.net.Inet4Address

/** Descobre o PC na rede via mDNS (_linuxlink._tcp) e confere o fingerprint do pareamento. */
class Discovery(ctx: Context, private val prefs: Prefs, private val onFound: (host: String, port: Int) -> Unit) {
    private val nsd = ctx.getSystemService(NsdManager::class.java)
    private val main = Handler(Looper.getMainLooper())
    private var listener: NsdManager.DiscoveryListener? = null
    private val queue = ArrayDeque<NsdServiceInfo>()
    private var resolving = false

    fun start() {
        if (listener != null) return
        val l = object : NsdManager.DiscoveryListener {
            override fun onServiceFound(info: NsdServiceInfo) {
                if (info.serviceType.startsWith("_linuxlink._tcp")) main.post { enqueue(info) }
            }
            override fun onStartDiscoveryFailed(t: String, e: Int) { listener = null }
            override fun onStopDiscoveryFailed(t: String, e: Int) {}
            override fun onDiscoveryStarted(t: String) {}
            override fun onDiscoveryStopped(t: String) {}
            override fun onServiceLost(info: NsdServiceInfo) {}
        }
        listener = l
        try { nsd.discoverServices("_linuxlink._tcp", NsdManager.PROTOCOL_DNS_SD, l) } catch (e: Exception) { listener = null }
    }

    fun stop() {
        listener?.let { try { nsd.stopServiceDiscovery(it) } catch (e: Exception) {} }
        listener = null; queue.clear()
    }

    private fun enqueue(i: NsdServiceInfo) { queue.addLast(i); next() }

    private fun next() {
        if (resolving) return
        val info = queue.removeFirstOrNull() ?: return
        resolving = true
        @Suppress("DEPRECATION")
        nsd.resolveService(info, object : NsdManager.ResolveListener {
            override fun onResolveFailed(i: NsdServiceInfo, code: Int) { main.post { resolving = false; next() } }
            override fun onServiceResolved(r: NsdServiceInfo) {
                val fp = r.attributes["fp"]?.toString(Charsets.UTF_8)
                val addr = r.host as? Inet4Address
                if (fp != null && fp.isNotEmpty() && prefs.fingerprint.startsWith(fp) && addr != null)
                    main.post { onFound(addr.hostAddress!!, r.port) }
                main.post { resolving = false; next() }
            }
        })
    }
}
