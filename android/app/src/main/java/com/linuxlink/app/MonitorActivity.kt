package com.linuxlink.app

import android.annotation.SuppressLint
import android.app.Activity
import android.graphics.Color
import android.media.MediaCodec
import android.media.MediaFormat
import android.os.Build
import android.os.Bundle
import android.util.Log
import android.view.*
import android.widget.FrameLayout
import android.widget.TextView
import org.json.JSONArray
import org.json.JSONObject
import java.util.concurrent.LinkedBlockingQueue
import java.util.concurrent.TimeUnit
import kotlin.math.*

/** Quadros H.264 que chegam do PC. */
object MonitorStream {
    val frames = LinkedBlockingQueue<ByteArray>(60)
    @Volatile var listener: ((JSONObject) -> Unit)? = null

    fun push(data: ByteArray) {
        if (listener == null) return
        if (!frames.offer(data)) { frames.clear(); frames.offer(data) }
    }
}

/** Segunda tela do PC: mostra o vídeo e devolve toque e caneta. */
class MonitorActivity : Activity(), SurfaceHolder.Callback {
    private lateinit var root: FrameLayout
    private lateinit var video: SurfaceView
    private lateinit var status: TextView
    private var decoder: Thread? = null
    @Volatile private var decoding = false
    private var videoW = 0
    private var videoH = 0
    private var surfaceOk = false
    private var penDown = false

    @SuppressLint("ClickableViewAccessibility")
    override fun onCreate(b: Bundle?) {
        super.onCreate(b)
        Sync.ensure(this)
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        if (Build.VERSION.SDK_INT >= 28) window.attributes = window.attributes.apply {
            layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES
        }
        root = FrameLayout(this).apply { setBackgroundColor(Color.BLACK) }
        video = SurfaceView(this)
        status = TextView(this).apply {
            setTextColor(Color.WHITE); textSize = 16f; gravity = Gravity.CENTER; setPadding(60, 0, 60, 0)
            text = "Criando a segunda tela…\nNa primeira vez, confirme a janela que aparece no PC."
        }
        root.addView(video, FrameLayout.LayoutParams(-1, -1, Gravity.CENTER))
        root.addView(status, FrameLayout.LayoutParams(-1, -2, Gravity.CENTER))
        setContentView(root)
        video.holder.addCallback(this)
        video.setOnTouchListener { _, e -> input(e); true }
        video.setOnHoverListener { _, e -> input(e); true }
    }

    override fun onWindowFocusChanged(hasFocus: Boolean) {
        super.onWindowFocusChanged(hasFocus)
        if (!hasFocus) return
        if (Build.VERSION.SDK_INT >= 30) window.insetsController?.let {
            it.hide(WindowInsets.Type.systemBars())
            it.systemBarsBehavior = WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
        } else @Suppress("DEPRECATION") {
            window.decorView.systemUiVisibility = View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY or
                View.SYSTEM_UI_FLAG_FULLSCREEN or View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
        }
    }

    override fun onStart() {
        super.onStart()
        MonitorStream.frames.clear()
        MonitorStream.listener = { o -> onMessage(o) }
    }

    override fun surfaceCreated(h: SurfaceHolder) {
        surfaceOk = true
        val m = android.util.DisplayMetrics()
        @Suppress("DEPRECATION") windowManager.defaultDisplay.getRealMetrics(m)
        if (!LinkClient.send("mon_start", "width" to max(m.widthPixels, m.heightPixels), "height" to min(m.widthPixels, m.heightPixels)))
            status.text = "O PC não está conectado."
    }
    override fun surfaceChanged(h: SurfaceHolder, f: Int, w: Int, hh: Int) {}
    override fun surfaceDestroyed(h: SurfaceHolder) { surfaceOk = false; stopDecoder() }

    override fun onStop() {
        super.onStop()
        LinkClient.send("mon_stop")
        MonitorStream.listener = null
        stopDecoder()
        finish()
    }

    private fun onMessage(o: JSONObject) {
        when (o.optString("type")) {
            "mon_ready" -> {
                videoW = o.optInt("width"); videoH = o.optInt("height")
                // mantém a proporção do vídeo
                val scale = min(root.width.toFloat() / videoW, root.height.toFloat() / videoH)
                video.layoutParams = FrameLayout.LayoutParams((videoW * scale).toInt(), (videoH * scale).toInt(), Gravity.CENTER)
                status.visibility = View.GONE
                startDecoder()
            }
            "mon_stopped" -> {
                val why = o.optString("reason")
                stopDecoder()
                status.text = why.ifEmpty { "Segunda tela encerrada." }
                status.visibility = View.VISIBLE
            }
        }
    }

    private fun startDecoder() {
        stopDecoder()
        if (!surfaceOk) return
        decoding = true
        val surface = video.holder.surface
        val w = videoW; val h = videoH
        decoder = Thread({
            var codec: MediaCodec? = null
            try {
                val fmt = MediaFormat.createVideoFormat(MediaFormat.MIMETYPE_VIDEO_AVC, w, h)
                if (Build.VERSION.SDK_INT >= 30) fmt.setInteger(MediaFormat.KEY_LOW_LATENCY, 1)
                fmt.setInteger(MediaFormat.KEY_PRIORITY, 0)
                codec = MediaCodec.createDecoderByType(MediaFormat.MIMETYPE_VIDEO_AVC)
                codec.configure(fmt, surface, null, 0)
                codec.start()
                val info = MediaCodec.BufferInfo()
                var pending: ByteArray? = null
                var pts = 0L
                var shown = 0
                while (decoding) {
                    if (pending == null) pending = MonitorStream.frames.poll(5, TimeUnit.MILLISECONDS)
                    pending?.let { data ->
                        val i = codec.dequeueInputBuffer(5000)
                        if (i >= 0) {
                            codec.getInputBuffer(i)!!.apply { clear(); put(data) }
                            codec.queueInputBuffer(i, 0, data.size, pts, 0)
                            pts += 16_666
                            pending = null
                        }
                    }
                    var out = codec.dequeueOutputBuffer(info, 0)
                    while (out >= 0) {
                        codec.releaseOutputBuffer(out, true)
                        if (shown++ == 0) Log.i("LinuxLink", "monitor: primeiro quadro ${w}x$h")
                        out = codec.dequeueOutputBuffer(info, 0)
                    }
                }
            } catch (e: Exception) {
                Log.e("LinuxLink", "decodificador", e)
            } finally {
                try { codec?.stop() } catch (e: Exception) {}
                codec?.release()
            }
        }, "monitor-decoder").also { it.start() }
    }

    private fun stopDecoder() {
        decoding = false
        decoder?.join(500)
        decoder = null
    }

    // ---------- toque e caneta ----------
    private fun input(e: MotionEvent) {
        if (videoW == 0 || video.width == 0) return
        val a = e.actionMasked
        val pen = (0 until e.pointerCount).firstOrNull {
            e.getToolType(it) == MotionEvent.TOOL_TYPE_STYLUS || e.getToolType(it) == MotionEvent.TOOL_TYPE_ERASER
        }
        if (pen != null) {
            // amostras intermediárias deixam o traço mais suave
            if (a == MotionEvent.ACTION_MOVE) for (h in 0 until e.historySize)
                sendPen(e, pen, e.getHistoricalX(pen, h), e.getHistoricalY(pen, h), e.getHistoricalPressure(pen, h), "down")
            val state = when (a) {
                MotionEvent.ACTION_DOWN, MotionEvent.ACTION_MOVE, MotionEvent.ACTION_POINTER_DOWN -> "down"
                MotionEvent.ACTION_HOVER_ENTER, MotionEvent.ACTION_HOVER_MOVE, MotionEvent.ACTION_UP, MotionEvent.ACTION_POINTER_UP -> "hover"
                else -> "out"
            }
            if (state == "down" && !penDown) LinkClient.send("mon_input", "k" to "touch", "p" to JSONArray()) // rejeita a palma
            penDown = state == "down"
            sendPen(e, pen, e.getX(pen), e.getY(pen), e.getPressure(pen), state)
            return
        }
        if (penDown || a == MotionEvent.ACTION_HOVER_ENTER || a == MotionEvent.ACTION_HOVER_MOVE || a == MotionEvent.ACTION_HOVER_EXIT) return
        val points = JSONArray()
        if (a != MotionEvent.ACTION_UP && a != MotionEvent.ACTION_CANCEL) for (i in 0 until e.pointerCount) {
            if (a == MotionEvent.ACTION_POINTER_UP && i == e.actionIndex) continue
            points.put(JSONObject().put("id", e.getPointerId(i))
                .put("x", (e.getX(i) / video.width).toDouble()).put("y", (e.getY(i) / video.height).toDouble()))
        }
        LinkClient.send("mon_input", "k" to "touch", "p" to points)
    }

    private fun sendPen(e: MotionEvent, i: Int, x: Float, y: Float, pressure: Float, state: String) {
        val tilt = e.getAxisValue(MotionEvent.AXIS_TILT, i)
        val o = e.getAxisValue(MotionEvent.AXIS_ORIENTATION, i)
        LinkClient.send("mon_input", "k" to "pen", "state" to state,
            "x" to (x / video.width).toDouble(), "y" to (y / video.height).toDouble(),
            "pressure" to pressure.toDouble().coerceIn(0.0, 1.0),
            "tx" to Math.toDegrees(atan(sin(o) * tan(tilt)).toDouble()).roundToInt(),
            "ty" to Math.toDegrees(atan(-cos(o) * tan(tilt)).toDouble()).roundToInt(),
            "eraser" to (e.getToolType(i) == MotionEvent.TOOL_TYPE_ERASER),
            "button" to (e.buttonState and MotionEvent.BUTTON_STYLUS_PRIMARY != 0))
    }
}
