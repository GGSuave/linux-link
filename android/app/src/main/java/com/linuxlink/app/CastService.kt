package com.linuxlink.app

import android.app.*
import android.content.Context
import android.content.Intent
import android.content.pm.ServiceInfo
import android.hardware.display.DisplayManager
import android.hardware.display.VirtualDisplay
import android.media.MediaCodec
import android.media.MediaCodecInfo
import android.media.MediaFormat
import android.media.projection.MediaProjection
import android.media.projection.MediaProjectionConfig
import android.media.projection.MediaProjectionManager
import android.os.*
import android.util.DisplayMetrics
import android.view.Surface
import android.view.WindowManager
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.core.app.NotificationCompat
import okio.ByteString.Companion.toByteString
import java.nio.ByteBuffer
import kotlin.math.max
import kotlin.math.min

/** Pede ao dono a permissão de transmitir (o Android exige a cada vez). */
class CastRequestActivity : Activity() {
    override fun onCreate(b: Bundle?) {
        super.onCreate(b)
        if (b != null) return
        val mgr = getSystemService(MediaProjectionManager::class.java)
        val ask = if (Build.VERSION.SDK_INT >= 34)
            mgr.createScreenCaptureIntent(MediaProjectionConfig.createConfigForDefaultDisplay())
        else mgr.createScreenCaptureIntent()
        @Suppress("DEPRECATION") startActivityForResult(ask, 1)
    }

    @Deprecated("API simples e suficiente aqui")
    override fun onActivityResult(request: Int, result: Int, data: Intent?) {
        if (result == RESULT_OK && data != null)
            startForegroundService(Intent(this, CastService::class.java).putExtra("code", result).putExtra("data", data))
        else LinkClient.send("unavailable", "message" to getString(R.string.cast_refused))
        finish()
    }
}

/** Transmite a tela em H.264. O aviso fixo só existe enquanto o espelhamento dura. */
class CastService : Service() {
    private var projection: MediaProjection? = null
    private var display: VirtualDisplay? = null
    private var codec: MediaCodec? = null
    private var surface: Surface? = null
    private lateinit var thread: HandlerThread
    private lateinit var handler: Handler
    private var width = 0
    private var height = 0
    private var config = ByteArray(0)
    private var waitKey = false
    private var askedKey = 0L

    private val rotation = object : DisplayManager.DisplayListener {
        override fun onDisplayAdded(id: Int) {}
        override fun onDisplayRemoved(id: Int) {}
        override fun onDisplayChanged(id: Int) {
            if (id == android.view.Display.DEFAULT_DISPLAY && size() != Pair(width, height)) encode()
        }
    }

    override fun onBind(i: Intent?): IBinder? = null

    override fun onStartCommand(i: Intent?, flags: Int, startId: Int): Int {
        if (i == null || i.action == "stop" || !LinkClient.connected) {
            if (projection == null) foreground()   // o Android exige antes de parar
            stopSelf(); return START_NOT_STICKY
        }
        if (projection != null) return START_NOT_STICKY
        foreground()
        @Suppress("DEPRECATION") val data = i.getParcelableExtra<Intent>("data")
        if (data == null) { stopSelf(); return START_NOT_STICKY }
        thread = HandlerThread("cast").apply { start() }
        handler = Handler(thread.looper)
        try {
            val p = getSystemService(MediaProjectionManager::class.java).getMediaProjection(i.getIntExtra("code", 0), data)!!
            p.registerCallback(object : MediaProjection.Callback() { override fun onStop() { stopSelf() } }, Handler(mainLooper))
            projection = p
            running = this
            active = true
            ControlAccess.set(this, true)
            encode()
            getSystemService(DisplayManager::class.java).registerDisplayListener(rotation, Handler(mainLooper))
        } catch (e: Exception) {
            LinkClient.send("unavailable", "message" to getString(R.string.cast_failed, e.message ?: ""))
            stopSelf()
        }
        return START_NOT_STICKY
    }

    private fun foreground() {
        val nm = getSystemService(NotificationManager::class.java)
        nm.createNotificationChannel(NotificationChannel("cast", getString(R.string.cast_channel), NotificationManager.IMPORTANCE_LOW))
        val stop = PendingIntent.getService(this, 0, Intent(this, CastService::class.java).setAction("stop"), PendingIntent.FLAG_IMMUTABLE)
        val n = NotificationCompat.Builder(this, "cast").setSmallIcon(R.drawable.ic_stat)
            .setContentTitle(getString(R.string.cast_showing)).addAction(0, getString(R.string.stop), stop).setOngoing(true).build()
        if (Build.VERSION.SDK_INT >= 29) startForeground(2, n, ServiceInfo.FOREGROUND_SERVICE_TYPE_MEDIA_PROJECTION)
        else startForeground(2, n)
    }

    /** Resolução do vídeo: a da tela, limitada a 1600 no lado maior. */
    private fun size(): Pair<Int, Int> {
        val m = DisplayMetrics()
        @Suppress("DEPRECATION") getSystemService(WindowManager::class.java).defaultDisplay.getRealMetrics(m)
        val scale = min(1f, 1600f / max(m.widthPixels, m.heightPixels))
        return Pair((m.widthPixels * scale).toInt() and 15.inv(), (m.heightPixels * scale).toInt() and 15.inv())
    }

    private fun encode() {
        val old = codec
        val oldSurface = surface
        size().let { width = it.first; height = it.second }
        val fmt = MediaFormat.createVideoFormat(MediaFormat.MIMETYPE_VIDEO_AVC, width, height).apply {
            setInteger(MediaFormat.KEY_COLOR_FORMAT, MediaCodecInfo.CodecCapabilities.COLOR_FormatSurface)
            setInteger(MediaFormat.KEY_BIT_RATE, 8_000_000)
            setInteger(MediaFormat.KEY_FRAME_RATE, 60)
            setInteger(MediaFormat.KEY_I_FRAME_INTERVAL, 2)
            setInteger(MediaFormat.KEY_PRIORITY, 0)
            setLong(MediaFormat.KEY_REPEAT_PREVIOUS_FRAME_AFTER, 100_000)
        }
        val c = MediaCodec.createEncoderByType(MediaFormat.MIMETYPE_VIDEO_AVC)
        c.setCallback(object : MediaCodec.Callback() {
            override fun onInputBufferAvailable(mc: MediaCodec, index: Int) {}
            override fun onOutputBufferAvailable(mc: MediaCodec, index: Int, info: MediaCodec.BufferInfo) {
                if (mc !== codec) return
                try {
                    val data = ByteArray(info.size)
                    mc.getOutputBuffer(index)!!.apply { position(info.offset); get(data) }
                    mc.releaseOutputBuffer(index, false)
                    if (info.flags and MediaCodec.BUFFER_FLAG_CODEC_CONFIG != 0) config = data
                    else send(mc, data, info.flags and MediaCodec.BUFFER_FLAG_KEY_FRAME != 0)
                } catch (e: IllegalStateException) {}
            }
            override fun onError(mc: MediaCodec, e: MediaCodec.CodecException) { stopSelf() }
            override fun onOutputFormatChanged(mc: MediaCodec, f: MediaFormat) {}
        }, handler)
        c.configure(fmt, null, null, MediaCodec.CONFIGURE_FLAG_ENCODE)
        val s = c.createInputSurface()
        codec = c
        surface = s
        announce()
        c.start()
        val dpi = resources.displayMetrics.densityDpi
        val d = display
        if (d == null) display = projection!!.createVirtualDisplay("LinuxLink", width, height, dpi,
            DisplayManager.VIRTUAL_DISPLAY_FLAG_AUTO_MIRROR, s, null, null)
        else { d.resize(width, height, dpi); d.surface = s }
        try { old?.stop(); old?.release() } catch (e: Exception) {}
        oldSurface?.release()
    }

    fun announce() {
        LinkClient.send("cast_start", "width" to width, "height" to height,
            "control" to (ControlService.instance != null))
    }

    private fun send(c: MediaCodec, data: ByteArray, key: Boolean) {
        if (LinkClient.queueSize() > 1_500_000) waitKey = true   // rede atrasada: pula até o próximo quadro-chave
        if (waitKey) {
            if (!key) {
                // pedir quadro-chave a cada quadro descartado só piora o engarrafamento
                val now = SystemClock.elapsedRealtime()
                if (now - askedKey > 1000) {
                    askedKey = now
                    c.setParameters(Bundle().apply { putInt(MediaCodec.PARAMETER_KEY_REQUEST_SYNC_FRAME, 0) })
                }
                return
            }
            waitKey = false
        }
        val head = if (key) config else ByteArray(0)
        val out = ByteBuffer.allocate(4 + head.size + data.size).putInt(0).put(head).put(data).array()
        LinkClient.sendBinary(out.toByteString(0, out.size))
    }

    override fun onDestroy() {
        if (running === this) {
            running = null
            active = false
            getSystemService(DisplayManager::class.java).unregisterDisplayListener(rotation)
        }
        try { display?.release(); codec?.stop(); codec?.release(); surface?.release(); projection?.stop() } catch (e: Exception) {}
        codec = null; display = null; projection = null
        if (::thread.isInitialized) thread.quitSafely()
        ControlAccess.release(this)
        LinkClient.send("cast_stop")
        super.onDestroy()
    }

    companion object {
        @Volatile var running: CastService? = null
        /** O mesmo, observável pela tela. */
        var active by mutableStateOf(false)
            private set
        fun stop(c: Context) { c.stopService(Intent(c, CastService::class.java)) }
    }
}
