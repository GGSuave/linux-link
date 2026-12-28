package com.linuxlink.app

import android.app.Notification
import android.app.RemoteInput
import android.content.ComponentName
import android.content.Intent
import android.os.Bundle
import android.os.PowerManager
import android.service.notification.NotificationListenerService
import android.service.notification.StatusBarNotification
import org.json.JSONArray
import org.json.JSONObject

class NotifListener : NotificationListenerService() {
    private val replies = HashMap<String, Notification.Action>()
    private val resend = { sendActive() }

    override fun onListenerConnected() {
        Sync.ensure(this)
        LinkClient.onLinkedListeners.add(resend)
        if (LinkClient.connected) sendActive()
        LinkClient.handlers["notif_dismiss"] = { o -> cancelNotification(o.optString("key")) }
        LinkClient.handlers["notif_reply"] = { o -> reply(o.optString("key"), o.optString("text")) }
    }

    override fun onListenerDisconnected() {
        LinkClient.onLinkedListeners.remove(resend)
        requestRebind(ComponentName(this, NotifListener::class.java))
    }

    /** Ao reconectar: manda o que continua na barra, sem alertar de novo no PC. */
    private fun sendActive() {
        val prefs = Prefs(this)
        val active = (try { activeNotifications } catch (e: Exception) { null } ?: return)
            .filter { allowed(prefs, it.packageName) }
        LinkClient.send("notif", "action" to "active", "keys" to JSONArray(active.map { it.key }))
        active.sortedBy { it.postTime }.forEach { post(it, true) }
    }

    override fun onNotificationPosted(sbn: StatusBarNotification) = post(sbn, false)

    private fun post(sbn: StatusBarNotification, silent: Boolean) {
        if (sbn.packageName == packageName || sbn.isOngoing) return
        if (!allowed(Prefs(this), sbn.packageName)) return
        val n = sbn.notification
        if (n.flags and Notification.FLAG_GROUP_SUMMARY != 0) return
        val ex = n.extras
        val title = ex.getCharSequence(Notification.EXTRA_TITLE)?.toString() ?: ""
        val text = (ex.getCharSequence(Notification.EXTRA_BIG_TEXT) ?: ex.getCharSequence(Notification.EXTRA_TEXT))?.toString() ?: ""
        if (title.isEmpty() && text.isEmpty()) return
        val app = try { packageManager.getApplicationLabel(packageManager.getApplicationInfo(sbn.packageName, 0)).toString() }
                  catch (e: Exception) { sbn.packageName }
        val action = n.actions?.firstOrNull { a -> a.remoteInputs?.any { it.allowFreeFormInput } == true }
        if (action != null) replies[sbn.key] = action else replies.remove(sbn.key)
        LinkClient.send(JSONObject().put("type", "notif").put("action", "post").put("key", sbn.key)
            .put("app", app).put("pkg", sbn.packageName).put("title", title).put("text", text)
            .put("replyable", action != null).put("silent", silent || dnd()))
    }

    /** Não Perturbe ligado (qualquer modo) e o usuário quer que o PC acompanhe. */
    private fun dnd() = Prefs(this).notifFollowDnd && currentInterruptionFilter.let {
        it != INTERRUPTION_FILTER_ALL && it != INTERRUPTION_FILTER_UNKNOWN
    }

    private fun allowed(prefs: Prefs, pkg: String): Boolean {
        if (prefs.notifScreenOff && getSystemService(PowerManager::class.java).isInteractive) return false
        return when (prefs.notifMode) {
            "except" -> pkg !in prefs.notifApps
            "only" -> pkg in prefs.notifApps
            else -> true
        }
    }

    override fun onNotificationRemoved(sbn: StatusBarNotification) {
        replies.remove(sbn.key)
        LinkClient.send(JSONObject().put("type", "notif").put("action", "remove").put("key", sbn.key))
    }

    private fun reply(key: String, text: String) {
        val a = replies[key] ?: return
        val inputs = a.remoteInputs ?: return
        val intent = Intent()
        val b = Bundle()
        inputs.forEach { b.putCharSequence(it.resultKey, text) }
        RemoteInput.addResultsToIntent(inputs, intent, b)
        try { a.actionIntent.send(this, 0, intent) } catch (e: Exception) { }
    }
}
