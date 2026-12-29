package com.musync.musync2

import android.Manifest
import android.content.Intent
import android.content.pm.PackageManager
import android.net.ConnectivityManager
import android.net.Network
import android.net.NetworkCapabilities
import android.net.NetworkRequest
import android.os.Build
import android.provider.MediaStore
import android.provider.Settings
import io.flutter.embedding.android.FlutterActivity
import io.flutter.embedding.engine.FlutterEngine
import io.flutter.plugin.common.MethodChannel

object Pont {
    init { System.loadLibrary("musync") }
    external fun ordre(o: String)
    external fun etat(): ByteArray
}

class MainActivity : FlutterActivity() {
    private var attente: MethodChannel.Result? = null
    private var attenteMusique: MethodChannel.Result? = null
    private val droitMusique = if (Build.VERSION.SDK_INT >= 33) Manifest.permission.READ_MEDIA_AUDIO else Manifest.permission.READ_EXTERNAL_STORAGE

    override fun configureFlutterEngine(engine: FlutterEngine) {
        super.configureFlutterEngine(engine)
        suisLeWifi()
        MethodChannel(engine.dartExecutor.binaryMessenger, "musync/systeme").setMethodCallHandler { appel, r ->
            when (appel.method) {
                "appareil" -> r.success(mapOf("modele" to Build.MODEL,
                    "nom" to (Settings.Global.getString(contentResolver, Settings.Global.DEVICE_NAME) ?: Build.MODEL)))
                "apk" -> r.success(applicationInfo.sourceDir)
                "ecoute" -> {
                    if (Build.VERSION.SDK_INT >= 33 && checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED)
                        requestPermissions(arrayOf(Manifest.permission.POST_NOTIFICATIONS), 1)
                    startForegroundService(Intent(this, Ecoute::class.java)); r.success(null)
                }
                "musique" -> if (checkSelfPermission(droitMusique) == PackageManager.PERMISSION_GRANTED) musique(r)
                    else { attenteMusique?.success(null); attenteMusique = r; requestPermissions(arrayOf(droitMusique), 3) }
                "convertit" -> Thread {
                    val e = try { convertit(appel.argument<String>("de")!!, appel.argument<String>("vers")!!); null } catch (x: Exception) { x.message ?: "illisible" }
                    runOnUiThread { r.success(e) }
                }.start()
                "micro" -> if (checkSelfPermission(Manifest.permission.RECORD_AUDIO) == PackageManager.PERMISSION_GRANTED) r.success(true)
                    else { attente?.success(false); attente = r; requestPermissions(arrayOf(Manifest.permission.RECORD_AUDIO), 2) }
                else -> r.notImplemented()
            }
        }
    }

    override fun onResume() { super.onResume(); Ecoute.ici?.reprendsLeSon() }

    override fun onRequestPermissionsResult(code: Int, noms: Array<out String>, accords: IntArray) {
        super.onRequestPermissionsResult(code, noms, accords)
        if (code == 2) { attente?.success(accords.firstOrNull() == PackageManager.PERMISSION_GRANTED); attente = null }
        if (code == 3) { attenteMusique?.let { if (accords.firstOrNull() == PackageManager.PERMISSION_GRANTED) musique(it) else it.success(null) }; attenteMusique = null }
    }

    private fun musique(r: MethodChannel.Result) = Thread {
        val l = ArrayList<Map<String, Any>>()
        @Suppress("DEPRECATION") val chemin = MediaStore.Audio.Media.DATA
        try {
            contentResolver.query(MediaStore.Audio.Media.EXTERNAL_CONTENT_URI, arrayOf(chemin, MediaStore.Audio.Media.TITLE, MediaStore.Audio.Media.DURATION),
                null, null, "$chemin ASC")?.use { c ->
                while (c.moveToNext()) {
                    val f = c.getString(0) ?: continue
                    if (f.substringAfterLast('.').lowercase() !in setOf("mp3", "flac", "wav", "ogg", "m4a", "aac", "opus")) continue
                    l.add(mapOf("chemin" to f, "titre" to (c.getString(1) ?: f.substringAfterLast('/')), "duree" to c.getLong(2) / 1000.0, "dossier" to f.substringBeforeLast('/').substringAfterLast('/')))
                }
            }
        } catch (_: Exception) {}
        runOnUiThread { r.success(l) }
    }.start()

    // Un WiFi sans internet n'est pas le réseau par défaut d'Android : sans ça, nos paquets partiraient en 4G.
    private fun suisLeWifi() {
        if (branche) return
        branche = true
        val cm = applicationContext.getSystemService(ConnectivityManager::class.java)
        cm.registerNetworkCallback(NetworkRequest.Builder().addTransportType(NetworkCapabilities.TRANSPORT_WIFI)
            .removeCapability(NetworkCapabilities.NET_CAPABILITY_INTERNET).build(),
            object : ConnectivityManager.NetworkCallback() {
                override fun onAvailable(n: Network) { cm.bindProcessToNetwork(n) }
                override fun onLost(n: Network) { cm.bindProcessToNetwork(null) }
            })
    }
    companion object { private var branche = false }
}
