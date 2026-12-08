package com.linuxlink.app

import android.content.Context
import java.util.UUID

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
    /** Cópia automática detectada pelo serviço de Acessibilidade. */
    var clipByAccess: Boolean
        get() = sp.getBoolean("clipByAccess", false)
        set(v) = sp.edit().putBoolean("clipByAccess", v).apply()
    fun offAfterUse(default: Boolean) = sp.getBoolean("offAfterUse", default)
    fun setOffAfterUse(v: Boolean) = sp.edit().putBoolean("offAfterUse", v).apply()
    val paired get() = secret.isNotEmpty() || pendingToken.isNotEmpty()
    fun clear() = sp.edit().remove("hosts").remove("fp").remove("secret").remove("token").remove("pcName").apply()
}
