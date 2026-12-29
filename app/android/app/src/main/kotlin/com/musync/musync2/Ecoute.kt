package com.musync.musync2

import android.app.*
import android.content.*
import android.content.pm.ServiceInfo
import android.media.*
import android.media.session.MediaSession
import android.media.session.PlaybackState
import android.net.wifi.WifiManager
import android.os.*
import org.json.JSONObject

/** Garde l'écoute vivante écran éteint, affiche la notification, et cède la place aux appels. */
class Ecoute : Service() {
    private val h = Handler(Looper.getMainLooper())
    private lateinit var session: MediaSession
    private var wifi: WifiManager.WifiLock? = null
    private var eveil: PowerManager.WakeLock? = null
    private var focus: AudioFocusRequest? = null
    private var hote = false
    private var pilote = false      // hôte, ou invité quand tout le monde a le contrôle
    private var affiche = ""
    private var vides = 0
    private var cede = false        // une autre appli a pris le son : on ne le lui reprend pas tout seul

    private val debranche = object : BroadcastReceiver() {
        override fun onReceive(c: Context, i: Intent) { if (hote) Pont.ordre("lecture 0") }
    }

    override fun onBind(i: Intent?): IBinder? = null

    override fun onCreate() {
        super.onCreate()
        ici = this
        getSystemService(NotificationManager::class.java).createNotificationChannel(
            NotificationChannel("ecoute", "Écoute en cours", NotificationManager.IMPORTANCE_LOW))
        session = MediaSession(this, "Musync").apply {
            setCallback(object : MediaSession.Callback() {
                override fun onPlay() { action("play") }
                override fun onPause() { action("pause") }
                override fun onSkipToNext() { action("suivant") }
                override fun onSkipToPrevious() { action("precedent") }
                override fun onCustomAction(a: String, x: Bundle?) { action(a) }
                override fun onSeekTo(p: Long) { if (pilote) Pont.ordre("va ${p / 1000.0}") }
            })
            isActive = true
        }
        @Suppress("DEPRECATION")
        val mode = if (Build.VERSION.SDK_INT >= 29) WifiManager.WIFI_MODE_FULL_LOW_LATENCY else WifiManager.WIFI_MODE_FULL_HIGH_PERF
        wifi = (applicationContext.getSystemService(WIFI_SERVICE) as WifiManager).createWifiLock(mode, "musync").apply { acquire() }
        eveil = getSystemService(PowerManager::class.java).newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "musync:ecoute").apply { acquire(12 * 3600_000L) }
        registerReceiver(debranche, IntentFilter(AudioManager.ACTION_AUDIO_BECOMING_NOISY))
    }

    override fun onStartCommand(i: Intent?, f: Int, id: Int): Int {
        i?.action?.let { action(it) }
        montre(JSONObject(), true)
        h.removeCallbacks(tour); h.post(tour)
        return START_NOT_STICKY
    }

    private fun action(a: String) {
        when (a) {
            "play" -> if (cede) reprendsLeSon() else if (pilote) Pont.ordre("lecture 1") else Pont.ordre("muet 0")
            "pause" -> if (pilote) Pont.ordre("lecture 0") else Pont.ordre("muet 1")
            "suivant" -> if (pilote) Pont.ordre("suivant")
            "precedent" -> if (pilote) Pont.ordre("precedent")
            "quitte" -> Pont.ordre("quitte")
        }
    }

    private val tour = object : Runnable {
        override fun run() {
            val e = try { JSONObject(String(Pont.etat(), Charsets.UTF_8)) } catch (_: Exception) { JSONObject() }
            val role = e.optString("role")
            vides = if (role == "hote" || role == "invite") 0 else vides + 1
            if (vides >= 2) { arrete(); return }
            hote = role == "hote"
            pilote = hote || (role == "invite" && e.optBoolean("tous"))
            if (e.optBoolean("lecture") && !cede) prendsLeSon()
            montre(e, false)
            h.postDelayed(this, 1000)
        }
    }

    private fun prendsLeSon() {
        if (focus != null) return
        focus = AudioFocusRequest.Builder(AudioManager.AUDIOFOCUS_GAIN)
            .setAudioAttributes(AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_MEDIA).setContentType(AudioAttributes.CONTENT_TYPE_MUSIC).build())
            .setOnAudioFocusChangeListener({ c ->
                // Un appel ne coupe que ce téléphone : les autres continuent, et il se recale tout seul après.
                when (c) {
                    AudioManager.AUDIOFOCUS_LOSS -> { Pont.ordre("muet 1"); focus = null; cede = true }
                    AudioManager.AUDIOFOCUS_LOSS_TRANSIENT -> Pont.ordre("muet 1")
                    AudioManager.AUDIOFOCUS_GAIN -> Pont.ordre("muet 0")
                }
            }, h).build()
        if (getSystemService(AudioManager::class.java).requestAudioFocus(focus!!) == AudioManager.AUDIOFOCUS_REQUEST_GRANTED) Pont.ordre("muet 0")
        else { Pont.ordre("muet 1"); focus = null }       // appel en cours : on se tait, et on redemande à la seconde suivante
    }

    /** Appli rouverte, ou « lecture » touchée : ce téléphone rejoue. */
    fun reprendsLeSon() { if (cede) { cede = false; h.removeCallbacks(tour); h.post(tour) } }

    private fun bouton(icone: Int, nom: String, a: String) = Notification.Action.Builder(
        android.graphics.drawable.Icon.createWithResource(this, icone), nom,
        PendingIntent.getService(this, a.hashCode(), Intent(this, Ecoute::class.java).setAction(a), PendingIntent.FLAG_IMMUTABLE)).build()

    private fun montre(e: JSONObject, premier: Boolean) {
        val joue = e.optBoolean("lecture") && !cede; val titre = e.optString("titre").ifEmpty { "Musync" }
        val sous = if (cede) "Son coupé sur ce téléphone" else if (hote) "Tu mènes l'écoute" else e.optString("hote").let { if (it.isEmpty()) "Connexion…" else "Mené par $it" }
        val cle = "$joue|$titre|$sous|$pilote|$cede"
        session.setPlaybackState(PlaybackState.Builder().setState(if (joue) PlaybackState.STATE_PLAYING else PlaybackState.STATE_PAUSED, (e.optDouble("position", 0.0) * 1000).toLong(), 1f)
            .setActions(if (pilote) PlaybackState.ACTION_PLAY or PlaybackState.ACTION_PAUSE or PlaybackState.ACTION_SKIP_TO_NEXT or PlaybackState.ACTION_SKIP_TO_PREVIOUS or PlaybackState.ACTION_SEEK_TO else if (cede) PlaybackState.ACTION_PLAY else 0)
            .apply { if (!pilote) addCustomAction("quitte", "Quitter", android.R.drawable.ic_menu_close_clear_cancel) }.build())
        if (cle == affiche && !premier) return
        affiche = cle
        session.setMetadata(MediaMetadata.Builder().putString(MediaMetadata.METADATA_KEY_TITLE, titre).putString(MediaMetadata.METADATA_KEY_ARTIST, sous)
            .putLong(MediaMetadata.METADATA_KEY_DURATION, (e.optDouble("duree", 0.0) * 1000).toLong()).build())
        val b = Notification.Builder(this, "ecoute").setSmallIcon(R.drawable.ic_ecoute).setContentTitle(titre).setContentText(sous).setOngoing(joue)
            .setVisibility(Notification.VISIBILITY_PUBLIC)
            .setContentIntent(PendingIntent.getActivity(this, 0, Intent(this, MainActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_SINGLE_TOP), PendingIntent.FLAG_IMMUTABLE))
        val style = Notification.MediaStyle().setMediaSession(session.sessionToken)
        if (pilote) {
            b.addAction(bouton(android.R.drawable.ic_media_previous, "Précédent", "precedent"))
            b.addAction(if (joue) bouton(android.R.drawable.ic_media_pause, "Pause", "pause") else bouton(android.R.drawable.ic_media_play, "Lecture", "play"))
            b.addAction(bouton(android.R.drawable.ic_media_next, "Suivant", "suivant")); style.setShowActionsInCompactView(0, 1, 2)
        } else { if (cede) b.addAction(bouton(android.R.drawable.ic_media_play, "Reprendre le son", "play")); b.addAction(bouton(android.R.drawable.ic_menu_close_clear_cancel, "Quitter", "quitte")); style.setShowActionsInCompactView(0) }
        val n = b.setStyle(style).build()
        if (Build.VERSION.SDK_INT >= 29) startForeground(1, n, ServiceInfo.FOREGROUND_SERVICE_TYPE_MEDIA_PLAYBACK) else startForeground(1, n)
    }

    private fun arrete() {
        focus?.let { getSystemService(AudioManager::class.java).abandonAudioFocusRequest(it) }; focus = null; cede = false
        Pont.ordre("muet 0"); stopForeground(STOP_FOREGROUND_REMOVE); stopSelf()
    }

    override fun onDestroy() {
        ici = null; h.removeCallbacksAndMessages(null); unregisterReceiver(debranche); session.release()
        wifi?.let { if (it.isHeld) it.release() }; eveil?.let { if (it.isHeld) it.release() }
        super.onDestroy()
    }

    companion object { var ici: Ecoute? = null; private set }
}
