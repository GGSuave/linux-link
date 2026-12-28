package com.linuxlink.app

import android.content.Context
import org.json.JSONArray
import org.json.JSONObject
import java.util.UUID

/** Um PC já pareado que não é o ativo. */
class SavedPc(val name: String, val hosts: List<String>, val port: Int, val fp: String, val secret: String)

class Prefs(ctx: Context) {
    private val sp = ctx.getSharedPreferences("link", Context.MODE_PRIVATE)
    val deviceId: String
        get() = sp.getString("deviceId", null) ?: UUID.randomUUID().toString().also { sp.edit().putString("deviceId", it).apply() }
    var hosts: List<String>
        get() = sp.getString("hosts", "")!!.split(',').filter { it.isNotBlank() }
        set(v) = sp.edit().putString("hosts", v.joinToString(",")).apply()
    var port: Int
        get() = sp.getInt("port", 48484)
        set(v) = sp.edit().putInt("port", v).apply()
    var fingerprint: String
        get() = sp.getString("fp", "")!!
        set(v) = sp.edit().putString("fp", v).apply()
    var secret: String
        get() = sp.getString("secret", "")!!
        set(v) = sp.edit().putString("secret", v).apply()
    var pendingToken: String
        get() = sp.getString("token", "")!!
        set(v) = sp.edit().putString("token", v).apply()
    var pcName: String
        get() = sp.getString("pcName", "")!!
        set(v) = sp.edit().putString("pcName", v).apply()
    /** Desligado pelo botão dos Ajustes rápidos. */
    var enabled: Boolean
        get() = sp.getBoolean("enabled", true)
        set(v) = sp.edit().putBoolean("enabled", v).apply()
    /** Resumo do último conteúdo copiado, para não reenviar algo velho ao abrir o app. */
    var clipHash: String
        get() = sp.getString("clipHash", "")!!
        set(v) = sp.edit().putString("clipHash", v).apply()
    /** Quais notificações vão ao PC: "all", "except" (todas menos [notifApps]) ou "only" (só [notifApps]). */
    var notifMode: String
        get() = sp.getString("notifMode", "all")!!
        set(v) = sp.edit().putString("notifMode", v).apply()
    var notifApps: Set<String>
        get() = sp.getStringSet("notifApps", emptySet())!!.toSet()
        set(v) = sp.edit().putStringSet("notifApps", v).apply()
    /** Só enviar com a tela apagada. */
    var notifScreenOff: Boolean
        get() = sp.getBoolean("notifScreenOff", false)
        set(v) = sp.edit().putBoolean("notifScreenOff", v).apply()
    /** Com o Não Perturbe ligado no aparelho, o PC só lista as notificações, sem mostrar aviso. */
    var notifFollowDnd: Boolean
        get() = sp.getBoolean("notifFollowDnd", true)
        set(v) = sp.edit().putBoolean("notifFollowDnd", v).apply()
    val paired get() = secret.isNotEmpty() || pendingToken.isNotEmpty()
    fun clear() = sp.edit().remove("hosts").remove("fp").remove("secret").remove("token").remove("pcName").apply()

    /** Os outros PCs pareados; só um fica ativo (campos acima) por vez. */
    var others: List<SavedPc>
        get() = try {
            val a = JSONArray(sp.getString("others", "[]"))
            (0 until a.length()).map { val o = a.getJSONObject(it)
                SavedPc(o.optString("name"), o.optString("hosts").split(',').filter { h -> h.isNotBlank() },
                    o.optInt("port", 48484), o.optString("fp"), o.optString("secret")) }
        } catch (e: Exception) { emptyList() }   // dado corrompido: começa vazio
        set(v) = sp.edit().putString("others", JSONArray(v.map { JSONObject().put("name", it.name)
            .put("hosts", it.hosts.joinToString(",")).put("port", it.port).put("fp", it.fp).put("secret", it.secret) }).toString()).apply()

    /** Guarda o PC ativo na lista, se já estiver pareado de fato (com segredo). */
    private fun stash() {
        if (secret.isEmpty() || fingerprint.isEmpty()) return
        others = others.filter { it.fp != fingerprint } + SavedPc(pcName, hosts, port, fingerprint, secret)
    }

    /** Antes de parear um PC novo: guarda o atual e descarta uma cópia antiga do novo. */
    fun prepareForNew(newFp: String) {
        if (newFp != fingerprint) stash()
        others = others.filter { it.fp != newFp }
    }

    private fun load(p: SavedPc) {
        others = others.filter { it.fp != p.fp }
        hosts = p.hosts; port = p.port; fingerprint = p.fp; secret = p.secret; pendingToken = ""; pcName = p.name
    }

    fun activate(fp: String) { val p = others.firstOrNull { it.fp == fp } ?: return; stash(); load(p) }

    /** Depois de desparear o ativo: o próximo da lista assume. */
    fun promoteNext(): Boolean { val p = others.firstOrNull() ?: return false; load(p); return true }

    fun forgetSaved(fp: String) { others = others.filter { it.fp != fp } }
}
