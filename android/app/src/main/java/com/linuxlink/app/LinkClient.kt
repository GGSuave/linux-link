package com.linuxlink.app

import android.content.Context
import android.os.Build
import android.os.Handler
import android.os.Looper
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import okhttp3.*
import okio.ByteString
import org.json.JSONObject
import java.security.MessageDigest
import java.security.SecureRandom
import java.security.cert.CertificateException
import java.security.cert.X509Certificate
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit
import javax.net.ssl.SSLContext
import javax.net.ssl.X509TrustManager

/** Conexão WSS com o desktop. TLS com certificado fixado pelo SHA-256 recebido no QR. */
object LinkClient {
    var state by mutableStateOf("")
    var connected by mutableStateOf(false)
    var pcName by mutableStateOf("")
    /** Motivo da última falha, mantido visível enquanto as novas tentativas acontecem. */
    var problem by mutableStateOf("")
    /** Outros PCs pareados (o ativo é [pcName]). */
    var saved by mutableStateOf<List<SavedPc>>(emptyList())

    private lateinit var app: Context
    private lateinit var prefs: Prefs
    private val main = Handler(Looper.getMainLooper())
    private var thread: Thread? = null
    @Volatile private var running = false
    /** Cada start/stop muda a geração: threads e sockets antigos são ignorados. */
    @Volatile private var generation = 0
    @Volatile private var ws: WebSocket? = null
    val handlers = mutableMapOf<String, (JSONObject) -> Unit>()
    val onLinkedListeners = mutableListOf<() -> Unit>()
    /** Executados na própria thread da conexão, para manter a ordem com os blocos binários. */
    val rawHandlers = java.util.concurrent.ConcurrentHashMap<String, (JSONObject) -> Unit>()
    @Volatile var onBytes: ((ByteString) -> Unit)? = null
    @Volatile var onDrop: (() -> Unit)? = null
    var onStateChange: (() -> Unit)? = null
    @Volatile private var failures = 0
    /** Endereço que responde pelo cabo (túnel "adb reverse" criado pelo PC). */
    private const val USB = "127.0.0.1"
    @Volatile var usb = false
        private set
    /** Muda a cada conexão aceita ou derrubada: um envio começado numa não continua na outra. */
    @Volatile var session = 0
        private set
    private val wake = java.util.concurrent.Semaphore(0)
    @Volatile private var onWifi = true

    fun init(c: Context) {
        if (::app.isInitialized) return
        app = c.applicationContext
        prefs = Prefs(app)
        pcName = prefs.pcName
        saved = prefs.others
        state = app.getString(R.string.disconnected)
    }

    fun parsePairingUri(uri: String): Boolean {
        if (!uri.startsWith("linuxlink://pair?")) return false
        val q = uri.substringAfter('?').split('&').associate {
            it.substringBefore('=') to java.net.URLDecoder.decode(it.substringAfter('=', ""), "UTF-8")
        }
        val hosts = q["h"]?.split(',')?.filter { it.isNotBlank() } ?: return false
        val fp = q["f"] ?: return false
        val tok = q["t"] ?: return false
        prefs.prepareForNew(fp.lowercase())
        prefs.hosts = hosts; prefs.port = q["p"]?.toIntOrNull() ?: 48484
        prefs.fingerprint = fp.lowercase(); prefs.pendingToken = tok; prefs.secret = ""
        prefs.pcName = q["n"] ?: ""; pcName = prefs.pcName; problem = ""
        saved = prefs.others
        restart()
        return true
    }

    fun unpair() {
        stop(); prefs.clear(); pcName = ""; problem = ""; state = app.getString(R.string.disconnected)
        if (prefs.promoteNext()) { pcName = prefs.pcName; start() }
        saved = prefs.others
    }

    /** Troca o PC ativo por outro já pareado. */
    fun switchTo(fp: String) {
        stop(); prefs.activate(fp); prefs.enabled = true
        pcName = prefs.pcName; problem = ""; saved = prefs.others
        start()
    }

    fun forgetSaved(fp: String) { prefs.forgetSaved(fp); saved = prefs.others }

    @Synchronized fun start() {
        if (running || !prefs.paired || !prefs.enabled) return
        running = true
        val gen = ++generation
        thread = Thread({ loop(gen) }, "link-client").also { it.isDaemon = true; it.start() }
    }

    @Synchronized fun stop() {
        running = false
        generation++
        session++
        val had = ws
        ws = null
        had?.cancel()
        thread?.interrupt(); thread = null
        setState(app.getString(R.string.disconnected), false)
        // espelhamento, segunda tela e transferências morrem junto com a conexão
        if (had != null) onDrop?.invoke()
    }

    fun restart() { stop(); start() }

    /** A rede mudou: tenta agora, sem esperar o intervalo. */
    fun networkChanged(wifi: Boolean) {
        onWifi = wifi
        if (wifi && !connected) wake.release()
    }

    /** Chamado pela descoberta mDNS: promove o IP encontrado e reconecta se estiver offline. */
    fun onDiscovered(host: String, port: Int) {
        if (!::prefs.isInitialized || !prefs.paired) return
        val same = prefs.hosts.firstOrNull() == host && prefs.port == port
        if (!same) { prefs.hosts = (listOf(host) + prefs.hosts.filter { it != host }).take(4); prefs.port = port }
        if (running && prefs.pendingToken.isNotEmpty()) return // não interrompe um pareamento em andamento
        if (!connected && running && !same) restart() else if (!running) start()
    }

    fun send(o: JSONObject): Boolean = connected && ws?.send(o.toString()) ?: false
    fun sendBinary(b: ByteString): Boolean = connected && ws?.send(b) ?: false
    fun queueSize(): Long = ws?.queueSize() ?: 0L
    fun send(type: String, vararg kv: Pair<String, Any?>): Boolean =
        send(JSONObject().put("type", type).also { j -> kv.forEach { j.put(it.first, it.second) } })

    private fun setState(s: String, c: Boolean) { if (c) { connected = true; failures = 0 } else connected = false
        main.post { state = s; if (c) problem = ""; onStateChange?.invoke() } }

    /** Nome que o dono deu ao aparelho (Configurações › Sobre); sem ele, marca e modelo. */
    private fun deviceName(): String =
        android.provider.Settings.Global.getString(app.contentResolver, "device_name")?.takeIf { it.isNotBlank() }
            ?: "${Build.MANUFACTURER.replaceFirstChar { it.uppercase() }} ${Build.MODEL}"

    private fun explain(t: Throwable): String = when {
        t is java.net.SocketTimeoutException ->
            app.getString(R.string.err_timeout, prefs.port)
        t is java.net.ConnectException -> app.getString(R.string.err_refused)
        t is javax.net.ssl.SSLException -> app.getString(R.string.err_cert)
        else -> app.getString(R.string.err_other, t.message ?: t.javaClass.simpleName)
    }

    private fun client(): OkHttpClient {
        val fp = prefs.fingerprint
        val tm = object : X509TrustManager {
            override fun checkClientTrusted(chain: Array<X509Certificate>, t: String) {}
            override fun checkServerTrusted(chain: Array<X509Certificate>, t: String) {
                val h = MessageDigest.getInstance("SHA-256").digest(chain[0].encoded).joinToString("") { "%02x".format(it) }
                if (h != fp) throw CertificateException("PC certificate does not match the pairing")
            }
            override fun getAcceptedIssuers() = arrayOf<X509Certificate>()
        }
        val ctx = SSLContext.getInstance("TLS").apply { init(null, arrayOf(tm), SecureRandom()) }
        return OkHttpClient.Builder()
            .sslSocketFactory(ctx.socketFactory, tm)
            .hostnameVerifier { _, _ -> true }
            .connectTimeout(3, TimeUnit.SECONDS)
            .pingInterval(20, TimeUnit.SECONDS)
            .build()
    }

    private fun loop(gen: Int) {
        var backoff = 1000L
        fun alive() = running && gen == generation
        while (alive()) {
            val http = client()
            // tenta o cabo primeiro; sem túnel a recusa é imediata e segue para o Wi-Fi
            for (host in listOf(USB) + prefs.hosts.filter { it != USB }) {
                if (!alive()) break
                setState(app.getString(R.string.connecting_to, host), false)
                var everOpened = false
                var sentToken = false
                var rejected = false
                val closed = CountDownLatch(1)
                val l = object : WebSocketListener() {
                    override fun onOpen(w: WebSocket, r: Response) {
                        if (!alive()) { w.cancel(); return }
                        everOpened = true
                        val hello = JSONObject().put("type", "hello").put("id", prefs.deviceId)
                            .put("name", deviceName()).put("model", Build.MODEL ?: "")
                        if (prefs.pendingToken.isNotEmpty()) { hello.put("token", prefs.pendingToken); sentToken = true }
                        else hello.put("secret", prefs.secret)
                        w.send(hello.toString())
                    }
                    private fun linked() {
                        usb = host == USB; session++
                        setState(app.getString(if (usb) R.string.connected_usb else R.string.connected), true); onLinked()
                    }
                    override fun onMessage(w: WebSocket, text: String) {
                        if (!alive()) return
                        val o = try { JSONObject(text) } catch (e: Exception) { return }
                        when (o.optString("type")) {
                            "paired" -> {
                                prefs.secret = o.getString("secret"); prefs.pendingToken = ""
                                prefs.pcName = o.optString("name"); main.post { pcName = prefs.pcName }
                                linked()
                            }
                            "welcome" -> {
                                prefs.pcName = o.optString("name", prefs.pcName); main.post { pcName = prefs.pcName }
                                linked()
                            }
                            "use_usb" -> if (!usb) main.post { restart() }
                            "error" -> if (sentToken && prefs.secret.isNotEmpty()) {
                                prefs.pendingToken = ""; w.close(1000, null) // já pareado: tenta de novo com o segredo
                            } else if (sentToken) {
                                running = false; prefs.pendingToken = ""
                                setState(app.getString(R.string.pairing_refused), false)
                                main.post { problem = app.getString(R.string.qr_expired) }
                            } else {
                                // não desiste: pode ser passageiro (ex.: o PC restaurando a configuração)
                                rejected = true
                                main.post { problem = app.getString(R.string.unknown_phone) }
                                w.close(1000, null)
                            }
                            "unpaired" -> main.post { unpair() }
                            "file_start", "file_end", "file_cancel" -> rawHandlers[o.optString("type")]?.invoke(o)
                            else -> handlers[o.optString("type")]?.let { h -> main.post { h(o) } }
                        }
                    }
                    override fun onMessage(w: WebSocket, bytes: ByteString) { if (alive()) onBytes?.invoke(bytes) }
                    // sem responder aqui o OkHttp só percebe o fechamento quando o ping falha
                    override fun onClosing(w: WebSocket, code: Int, reason: String) { w.close(1000, null) }
                    override fun onClosed(w: WebSocket, code: Int, reason: String) { closed.countDown() }
                    override fun onFailure(w: WebSocket, t: Throwable, r: Response?) {
                        // um tropeço isolado não vira aviso: só falhas repetidas
                        if (alive() && host != USB && ++failures >= 3) { val why = explain(t); main.post { problem = why } }
                        closed.countDown()
                    }
                }
                val socket = http.newWebSocket(Request.Builder().url("https://$host:${prefs.port}/").build(), l)
                if (!alive()) { socket.cancel(); return }
                ws = socket
                try { closed.await() } catch (e: InterruptedException) { return }
                if (!alive()) return
                ws = null
                session++
                onDrop?.invoke()
                setState(app.getString(R.string.disconnected), false)
                if (everOpened) { backoff = if (rejected) 30000L else 1000L; break }
            }
            if (!alive()) return
            // fora do Wi-Fi não há o que achar: espera mais e poupa bateria
            try {
                wake.drainPermits()
                if (wake.tryAcquire(backoff, TimeUnit.MILLISECONDS)) { backoff = 1000L; continue }
            } catch (e: InterruptedException) { return }
            backoff = (backoff * 2).coerceAtMost(if (onWifi) 15000L else 120000L)
        }
    }

    private fun onLinked() { main.post { onLinkedListeners.forEach { it() } } }
}
