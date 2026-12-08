package com.linuxlink.app

import android.Manifest
import android.accessibilityservice.AccessibilityService
import android.accessibilityservice.GestureDescription
import android.content.ComponentName
import android.content.Context
import android.content.pm.PackageManager
import android.graphics.Path
import android.os.Build
import android.os.Bundle
import android.os.Handler
import android.provider.Settings
import android.graphics.PixelFormat
import android.view.View
import android.util.DisplayMetrics
import android.view.WindowManager
import android.view.accessibility.AccessibilityEvent
import android.view.accessibility.AccessibilityNodeInfo
import org.json.JSONObject

/**
 * Apps de banco bloqueiam o aparelho enquanto houver um serviço de acessibilidade como este ligado.
 * Por isso ele só fica ligado durante o espelhamento: o dono liga nas telas do próprio Android e
 * ele se desliga sozinho no fim. Quem já tinha dado WRITE_SECURE_SETTINGS continua com o
 * liga/desliga automático.
 */
object ControlAccess {
    private fun component(c: Context) = ComponentName(c, ControlService::class.java)

    fun canToggle(c: Context) =
        c.checkSelfPermission(Manifest.permission.WRITE_SECURE_SETTINGS) == PackageManager.PERMISSION_GRANTED

    private fun list(c: Context) = Settings.Secure.getString(c.contentResolver, Settings.Secure.ENABLED_ACCESSIBILITY_SERVICES)
        ?.split(':')?.filter { it.isNotBlank() } ?: emptyList()

    fun enabled(c: Context) = list(c).any { ComponentName.unflattenFromString(it) == component(c) }

    /** Fora do espelhamento o serviço não fica ligado. */
    fun release(c: Context) {
        if (CastService.running != null) return
        if (canToggle(c)) set(c, false) else ControlService.instance?.disableSelf()
    }

    fun set(c: Context, on: Boolean) {
        if (!canToggle(c) || enabled(c) == on) return
        // preserva os outros serviços de acessibilidade que o dono usa
        val others = list(c).filter { ComponentName.unflattenFromString(it) != component(c) }
        val value = if (on) others + component(c).flattenToString() else others
        try {
            Settings.Secure.putString(c.contentResolver, Settings.Secure.ENABLED_ACCESSIBILITY_SERVICES, value.joinToString(":"))
            if (on) Settings.Secure.putString(c.contentResolver, Settings.Secure.ACCESSIBILITY_ENABLED, "1")
        } catch (e: SecurityException) {}
    }
}

/** Executa no celular os cliques e teclas vindos do PC. */
class ControlService : AccessibilityService() {
    override fun onServiceConnected() {
        instance = this
        // ligado sem espelhamento (inclusive o que sobrou da versão anterior): desliga
        CastService.running?.announce() ?: disableSelf()
    }
    override fun onDestroy() { if (instance === this) instance = null; super.onDestroy() }
    /** Percebe uma cópia (toque em "Copiar…" ou aviso de "copiado") e lê a área de transferência. */
    override fun onAccessibilityEvent(e: AccessibilityEvent?) {
        if (e == null || !LinkClient.connected || ClipSync.justReceived() || e.packageName == packageName) return
        val texts = (e.text.map { it.toString() } + listOfNotNull(e.contentDescription?.toString()))
            .map { it.trim().lowercase() }
        val copied = when (e.eventType) {
            AccessibilityEvent.TYPE_VIEW_CLICKED -> texts.any { t -> COPY_LABELS.any { t == it || t.startsWith("$it ") } }
            AccessibilityEvent.TYPE_ANNOUNCEMENT -> texts.any(::saysCopied)
            // só avisos rápidos: uma notificação comum com "copiado" não conta
            AccessibilityEvent.TYPE_NOTIFICATION_STATE_CHANGED ->
                e.className?.contains("Toast") == true && texts.any(::saysCopied)
            else -> false
        }
        if (!copied) return
        // um mesmo gesto pode gerar o clique e o aviso: lê uma vez só
        handler.removeCallbacks(read)
        handler.postDelayed(read, 300)
    }

    private val handler by lazy { Handler(mainLooper) }
    private val read = Runnable { readClipboard() }
    private fun saysCopied(t: String) = "copiad" in t || "copied" in t

    /** Só quem tem o foco lê a área de transferência: uma janela de 1 ponto, por um instante. */
    private fun readClipboard() {
        val wm = getSystemService(WindowManager::class.java)
        var shown = true
        lateinit var view: View
        fun remove() { if (shown) { shown = false; try { wm.removeView(view) } catch (e: Exception) {} } }
        view = object : View(this) {
            override fun onWindowFocusChanged(hasWindowFocus: Boolean) {
                super.onWindowFocusChanged(hasWindowFocus)
                if (hasWindowFocus && shown) { ClipSync.sendCurrent(this@ControlService); post { remove() } }
            }
        }
        view.isFocusable = true
        val params = WindowManager.LayoutParams(1, 1, WindowManager.LayoutParams.TYPE_ACCESSIBILITY_OVERLAY,
            // ALT_FOCUSABLE_IM: a janela ganha o foco sem mexer no teclado, que senão pisca
            WindowManager.LayoutParams.FLAG_NOT_TOUCH_MODAL or WindowManager.LayoutParams.FLAG_ALT_FOCUSABLE_IM,
            PixelFormat.TRANSLUCENT)
        params.softInputMode = WindowManager.LayoutParams.SOFT_INPUT_STATE_UNCHANGED
        try { wm.addView(view, params) } catch (e: Exception) { return }
        view.postDelayed({ remove() }, 1000)
    }
    override fun onInterrupt() {}

    fun handle(o: JSONObject) {
        if (CastService.running == null) return   // controle só vale com o espelhamento ativo
        when (o.optString("k")) {
            "gesture" -> gesture(o)
            "back" -> performGlobalAction(GLOBAL_ACTION_BACK)
            "home" -> performGlobalAction(GLOBAL_ACTION_HOME)
            "recents" -> performGlobalAction(GLOBAL_ACTION_RECENTS)
            "text" -> edit(o.optString("text"), false)
            "backspace" -> edit("", true)
            "enter" -> if (Build.VERSION.SDK_INT >= 30)
                focused()?.performAction(AccessibilityNodeInfo.AccessibilityAction.ACTION_IME_ENTER.id)
        }
    }

    private fun gesture(o: JSONObject) {
        val pts = o.optJSONArray("p") ?: return
        if (pts.length() == 0) return
        val m = DisplayMetrics()
        @Suppress("DEPRECATION") getSystemService(WindowManager::class.java).defaultDisplay.getRealMetrics(m)
        fun at(i: Int) = pts.getJSONArray(i).let {
            Pair((it.getDouble(0) * (m.widthPixels - 1)).toFloat(), (it.getDouble(1) * (m.heightPixels - 1)).toFloat())
        }
        val path = Path()
        val start = at(0)
        path.moveTo(start.first, start.second)
        for (i in 1 until pts.length()) at(i).let { path.lineTo(it.first, it.second) }
        val ms = o.optLong("ms", 50).coerceIn(40, 3000)
        dispatchGesture(GestureDescription.Builder().addStroke(GestureDescription.StrokeDescription(path, 0, ms)).build(), null, null)
    }

    private fun focused(): AccessibilityNodeInfo? =
        rootInActiveWindow?.findFocus(AccessibilityNodeInfo.FOCUS_INPUT) ?: findFocus(AccessibilityNodeInfo.FOCUS_INPUT)

    private fun edit(insert: String, delete: Boolean) {
        val n = focused() ?: return
        // o texto de campos de senha chega mascarado: reescrevê-lo corromperia a senha
        if (n.isPassword) { LinkClient.send("unavailable", "message" to getString(R.string.type_on_phone)); return }
        val cur = if (n.isShowingHintText) "" else n.text?.toString() ?: ""
        var a = n.textSelectionStart.takeIf { it in 0..cur.length } ?: cur.length
        val b = n.textSelectionEnd.takeIf { it in a..cur.length } ?: a
        if (delete && a == b) { if (a == 0) return; a -= if (a >= 2 && cur[a - 1].isLowSurrogate()) 2 else 1 }
        val text = cur.substring(0, a) + insert + cur.substring(b)
        n.performAction(AccessibilityNodeInfo.ACTION_SET_TEXT,
            Bundle().apply { putCharSequence(AccessibilityNodeInfo.ACTION_ARGUMENT_SET_TEXT_CHARSEQUENCE, text) })
        val cursor = a + insert.length
        n.performAction(AccessibilityNodeInfo.ACTION_SET_SELECTION, Bundle().apply {
            putInt(AccessibilityNodeInfo.ACTION_ARGUMENT_SELECTION_START_INT, cursor)
            putInt(AccessibilityNodeInfo.ACTION_ARGUMENT_SELECTION_END_INT, cursor)
        })
    }

    companion object {
        @Volatile var instance: ControlService? = null
        private val COPY_LABELS = listOf("copiar", "copy", "recortar", "cortar", "cut")
    }
}
