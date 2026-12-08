package com.linuxlink.app

import android.Manifest
import android.content.*
import android.content.pm.PackageManager
import android.graphics.Bitmap
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.provider.ContactsContract
import android.provider.MediaStore
import android.provider.Telephony
import android.telecom.TelecomManager
import android.telephony.SmsManager
import android.telephony.TelephonyManager
import android.util.Base64
import android.util.Size
import androidx.core.content.ContextCompat
import org.json.JSONArray
import org.json.JSONObject
import java.io.ByteArrayOutputStream
import java.util.concurrent.Executors

/** Fotos, SMS e chamadas pedidos pelo PC. */
object PhoneData {
    private val io = Executors.newSingleThreadExecutor()
    private val names = HashMap<String, String>()
    private var callsOn = false
    private var smsOn = false
    private var lastState = ""
    private var number = ""

    fun has(c: Context, p: String) = c.checkSelfPermission(p) == PackageManager.PERMISSION_GRANTED
    fun photoPermission() = if (Build.VERSION.SDK_INT >= 33) Manifest.permission.READ_MEDIA_IMAGES
                            else Manifest.permission.READ_EXTERNAL_STORAGE

    private fun missing(c: Context, what: Int) =
        LinkClient.send("unavailable", "message" to c.getString(R.string.allow_on_phone, c.getString(what)))

    /** Registra os receptores assim que as permissões existirem. */
    @Synchronized fun register(a: Context) {
        if (!callsOn && has(a, Manifest.permission.READ_PHONE_STATE)) {
            callsOn = true
            ContextCompat.registerReceiver(a, object : BroadcastReceiver() {
                override fun onReceive(c: Context, i: Intent) { onCall(c, i) }
            }, IntentFilter(TelephonyManager.ACTION_PHONE_STATE_CHANGED), ContextCompat.RECEIVER_EXPORTED)
        }
        if (!smsOn && has(a, Manifest.permission.RECEIVE_SMS)) {
            smsOn = true
            ContextCompat.registerReceiver(a, object : BroadcastReceiver() {
                override fun onReceive(c: Context, i: Intent) {
                    android.os.Handler(c.mainLooper).postDelayed({ LinkClient.send("sms_changed") }, 1500)
                }
            }, IntentFilter(Telephony.Sms.Intents.SMS_RECEIVED_ACTION), ContextCompat.RECEIVER_EXPORTED)
        }
    }

    @Suppress("DEPRECATION")
    private fun onCall(c: Context, i: Intent) {
        val state = when (i.getStringExtra(TelephonyManager.EXTRA_STATE)) {
            TelephonyManager.EXTRA_STATE_RINGING -> "ringing"
            TelephonyManager.EXTRA_STATE_OFFHOOK -> "offhook"
            else -> "idle"
        }
        val n = i.getStringExtra(TelephonyManager.EXTRA_INCOMING_NUMBER) ?: ""
        if (state == lastState && (n.isEmpty() || n == number)) return
        if (n.isNotEmpty()) number = n
        lastState = state
        LinkClient.send("call", "state" to state, "number" to number, "name" to contact(c, number))
        if (state == "idle") number = ""
    }

    private fun contact(c: Context, num: String): String {
        if (num.isEmpty() || !has(c, Manifest.permission.READ_CONTACTS)) return ""
        synchronized(names) { names[num]?.let { return it } }
        val uri = Uri.withAppendedPath(ContactsContract.PhoneLookup.CONTENT_FILTER_URI, Uri.encode(num))
        val name = try {
            c.contentResolver.query(uri, arrayOf(ContactsContract.PhoneLookup.DISPLAY_NAME), null, null, null)
                ?.use { if (it.moveToFirst()) it.getString(0) else null }
        } catch (e: Exception) { null } ?: ""
        synchronized(names) { names[num] = name }
        return name
    }

    fun handlers(a: Context) {
        fun on(type: String, f: (JSONObject) -> Unit) {
            LinkClient.handlers[type] = { o ->
                io.execute { try { f(o) } catch (e: Exception) { LinkClient.send("unavailable", "message" to a.getString(R.string.phone_error, e.message ?: "")) } }
            }
        }
        on("sms_threads_request") {
            // tablet sem chip: responde vazio em vez de cobrar permissão
            if (!a.packageManager.hasSystemFeature(PackageManager.FEATURE_TELEPHONY)) LinkClient.send("sms_threads", "items" to JSONArray())
            else if (has(a, Manifest.permission.READ_SMS)) threads(a) else missing(a, R.string.perm_sms)
        }
        on("sms_messages_request") { o -> if (has(a, Manifest.permission.READ_SMS)) messages(a, o.optString("thread")) else missing(a, R.string.perm_sms) }
        on("sms_send") { o -> if (has(a, Manifest.permission.SEND_SMS)) sendSms(a, o.optString("address"), o.optString("body")) else missing(a, R.string.perm_sms) }
        on("photos_request") { o -> if (has(a, photoPermission())) photos(a, o.optInt("offset"), o.optInt("limit", 40)) else missing(a, R.string.perm_photos) }
        on("photo_preview") { o ->
            val id = o.optString("id").toLongOrNull()
            if (id == null) return@on
            if (!has(a, photoPermission())) { missing(a, R.string.perm_photos); return@on }
            preview(a, id)
        }
        on("photo_get") { o ->
            val id = o.optString("id").toLongOrNull()
            if (id != null && has(a, photoPermission()))
                Transfers.sendUri(a, ContentUris.withAppendedId(MediaStore.Images.Media.EXTERNAL_CONTENT_URI, id), "photo")
        }
        on("dial") { o ->
            if (has(a, Manifest.permission.CALL_PHONE))
                a.getSystemService(TelecomManager::class.java).placeCall(Uri.fromParts("tel", o.optString("number"), null), Bundle())
            else missing(a, R.string.perm_calls)
        }
        on("call_action") { o ->
            if (!has(a, Manifest.permission.ANSWER_PHONE_CALLS)) { missing(a, R.string.perm_calls); return@on }
            val tm = a.getSystemService(TelecomManager::class.java)
            @Suppress("DEPRECATION")
            if (o.optString("action") == "answer") tm.acceptRingingCall()
            else if (Build.VERSION.SDK_INT >= 28) tm.endCall()
        }
    }

    private fun threads(c: Context) {
        val out = JSONArray()
        val seen = HashSet<String>()
        c.contentResolver.query(Telephony.Sms.CONTENT_URI, arrayOf("thread_id", "address", "body", "date"), null, null, "date DESC")?.use {
            var rows = 0
            while (it.moveToNext() && out.length() < 50 && rows++ < 3000) {
                val id = it.getString(0) ?: continue
                if (!seen.add(id)) continue
                val addr = it.getString(1) ?: ""
                out.put(JSONObject().put("thread", id).put("address", addr).put("name", contact(c, addr))
                    .put("body", (it.getString(2) ?: "").take(120)).put("date", it.getLong(3)))
            }
        }
        LinkClient.send("sms_threads", "items" to out)
    }

    private fun messages(c: Context, thread: String) {
        val list = ArrayList<JSONObject>()
        c.contentResolver.query(Telephony.Sms.CONTENT_URI, arrayOf("body", "type"), "thread_id = ?", arrayOf(thread), "date DESC")?.use {
            while (it.moveToNext() && list.size < 100)
                list.add(JSONObject().put("body", it.getString(0) ?: "").put("mine", it.getInt(1) != Telephony.Sms.MESSAGE_TYPE_INBOX))
        }
        list.reverse()
        LinkClient.send("sms_messages", "thread" to thread, "items" to JSONArray(list))
    }

    private fun sendSms(c: Context, address: String, body: String) {
        if (address.isBlank() || body.isBlank()) return
        @Suppress("DEPRECATION")
        val sm = if (Build.VERSION.SDK_INT >= 31) c.getSystemService(SmsManager::class.java) else SmsManager.getDefault()
        sm.sendMultipartTextMessage(address, null, sm.divideMessage(body), null, null)
        Thread.sleep(1500)
        LinkClient.send("sms_changed")
    }

    private fun photos(c: Context, offset: Int, limit: Int) {
        c.contentResolver.query(MediaStore.Images.Media.EXTERNAL_CONTENT_URI,
            arrayOf(MediaStore.Images.Media._ID, MediaStore.Images.Media.DATE_ADDED),
            null, null, "${MediaStore.Images.Media.DATE_ADDED} DESC")?.use {
            if (!it.moveToPosition(offset)) return
            var batch = JSONArray()
            var start = offset   // posição na galeria, contando também as fotos sem miniatura
            var pos = offset
            fun flush() {
                LinkClient.send("photos", "offset" to start, "next" to pos, "items" to batch)
                start = pos; batch = JSONArray()
            }
            do {
                val id = it.getLong(0)
                pos++
                thumbnail(c, id)?.let { thumb ->
                    batch.put(JSONObject().put("id", id.toString()).put("thumb", thumb).put("date", it.getLong(1) * 1000))
                }
                if (batch.length() == 10) flush()
            } while (pos - offset < limit && it.moveToNext())
            if (pos > start) flush()
        }
    }

    /** Versão média da foto, para ver no PC antes de baixar o original. */
    private fun preview(c: Context, id: Long) {
        val uri = ContentUris.withAppendedId(MediaStore.Images.Media.EXTERNAL_CONTENT_URI, id)
        var name = ""
        var size = 0L
        c.contentResolver.query(uri, arrayOf(MediaStore.Images.Media.DISPLAY_NAME, MediaStore.Images.Media.SIZE), null, null, null)?.use {
            if (it.moveToFirst()) { name = it.getString(0) ?: ""; size = it.getLong(1) }
        }
        val data = thumbnail(c, id, 1600) ?: return
        LinkClient.send("photo_preview", "id" to id.toString(), "name" to name, "size" to size, "data" to data)
    }

    @Suppress("DEPRECATION")
    private fun thumbnail(c: Context, id: Long, side: Int = 240): String? = try {
        val bmp = if (Build.VERSION.SDK_INT >= 29)
            c.contentResolver.loadThumbnail(ContentUris.withAppendedId(MediaStore.Images.Media.EXTERNAL_CONTENT_URI, id), Size(side, side), null)
        else MediaStore.Images.Thumbnails.getThumbnail(c.contentResolver, id, MediaStore.Images.Thumbnails.MINI_KIND, null)
        val out = ByteArrayOutputStream()
        bmp.compress(Bitmap.CompressFormat.JPEG, if (side > 240) 85 else 70, out)
        Base64.encodeToString(out.toByteArray(), Base64.NO_WRAP)
    } catch (e: Exception) { null }
}
