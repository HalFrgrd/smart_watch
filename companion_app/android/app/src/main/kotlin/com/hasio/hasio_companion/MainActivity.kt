package com.hasio.hasio_companion

import android.Manifest
import android.annotation.SuppressLint
import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.content.ComponentName
import android.content.ContentValues
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.graphics.Canvas
import android.graphics.Color
import android.location.Geocoder
import android.location.Location
import android.location.LocationListener
import android.location.LocationManager
import android.media.AudioManager
import android.media.MediaMetadata
import android.media.session.MediaController
import android.media.session.MediaSessionManager
import android.media.session.PlaybackState
import android.os.Build
import android.os.Bundle
import android.os.CancellationSignal
import android.os.Environment
import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import android.provider.MediaStore
import android.provider.Settings
import android.security.keystore.KeyGenParameterSpec
import android.security.keystore.KeyProperties
import android.util.Base64
import android.view.KeyEvent
import androidx.core.app.NotificationCompat
import androidx.core.content.ContextCompat
import io.flutter.embedding.android.FlutterActivity
import io.flutter.embedding.engine.FlutterEngine
import io.flutter.plugin.common.MethodChannel
import java.io.ByteArrayOutputStream
import java.security.KeyStore
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale
import java.util.concurrent.Executors
import java.util.zip.ZipEntry
import java.util.zip.ZipOutputStream
import javax.crypto.Cipher
import javax.crypto.KeyGenerator
import javax.crypto.SecretKey
import javax.crypto.spec.GCMParameterSpec

class MainActivity : FlutterActivity() {
    private val channelName = "com.hasio.hasio_companion/notifications"
    private val weatherChannelName = "com.hasio.hasio_companion/weather"
    private val telemetryChannelName = "com.hasio.hasio_companion/telemetry"
    private val securePrefsName = "hasio_secure_keystore_prefs"
    private val keystoreAlias = "hasio_api_keys_aes_v1"
    private val bgExecutor = Executors.newSingleThreadExecutor()
    private val testChannelId = "hasio_test_alerts"
    private val mainHandler = Handler(Looper.getMainLooper())
    private var methodChannel: MethodChannel? = null
    private var testNotifId = 1001
    private var activeController: MediaController? = null
    private var sessionListenerRegistered = false

    private val controllerCallback = object : MediaController.Callback() {
        override fun onPlaybackStateChanged(state: PlaybackState?) {
            pushMediaStateToFlutter(forceArt = false)
        }

        override fun onMetadataChanged(metadata: MediaMetadata?) {
            pushMediaStateToFlutter(forceArt = false)
        }
    }

    private val sessionsChangedListener =
        MediaSessionManager.OnActiveSessionsChangedListener { controllers ->
            bindBestController(controllers)
            pushMediaStateToFlutter(forceArt = false)
        }

    override fun configureFlutterEngine(flutterEngine: FlutterEngine) {
        super.configureFlutterEngine(flutterEngine)
        val mc = MethodChannel(flutterEngine.dartExecutor.binaryMessenger, channelName)
        methodChannel = mc

        HasioNotificationService.onSystemNotification = { payload ->
            mc.invokeMethod("onSystemNotification", payload)
        }
        HasioNotificationService.onSystemCallEnded = {
            mc.invokeMethod("onSystemCallEnded", null)
        }
        HasioNotificationService.onMediaNotificationUpdated = {
            refreshMediaSessions()
            pushMediaStateToFlutter(forceArt = false)
        }

        refreshMediaSessions()

        mc.setMethodCallHandler { call, result ->
            when (call.method) {
                "isListenerEnabled" -> {
                    val enabled = isNotificationListenerEnabled()
                    if (enabled) refreshMediaSessions()
                    result.success(enabled)
                }
                "openListenerSettings" -> {
                    startActivity(Intent(Settings.ACTION_NOTIFICATION_LISTENER_SETTINGS))
                    result.success(true)
                }
                "postSystemTestNotification" -> {
                    val urgent = call.argument<Boolean>("urgent") ?: false
                    val title = call.argument<String>("title") ?: "System Test Alert"
                    val body = call.argument<String>("body")
                        ?: "This is a real Android OS notification intercepted and sent to Hasio Rev13 Alpha."
                    postSystemNotification(urgent, title, body)
                    result.success(true)
                }
                "handleWatchMediaCommand" -> {
                    val cmd = call.argument<String>("cmd") ?: "SYNC"
                    handleWatchMediaCommand(cmd)
                    result.success(true)
                }
                "requestMediaSync" -> {
                    refreshMediaSessions()
                    pushMediaStateToFlutter(forceArt = true)
                    result.success(true)
                }
                "getNotifiableApps" -> {
                    val extra = call.argument<List<String>>("extraPackages")?.toSet() ?: emptySet()
                    bgExecutor.execute {
                        try {
                            val apps = queryNotifiableApps(extra)
                            mainHandler.post { result.success(apps) }
                        } catch (e: Exception) {
                            mainHandler.post { result.error("APP_LIST_ERR", e.message, null) }
                        }
                    }
                }
                "getHssfLogDir" -> {
                    try {
                        val dir = java.io.File(filesDir, "hssf")
                        if (!dir.exists()) dir.mkdirs()
                        result.success(dir.absolutePath)
                    } catch (e: Exception) {
                        result.error("HSSF_DIR_ERR", e.message, null)
                    }
                }
                "exportHssfToDownloads" -> {
                    bgExecutor.execute {
                        try {
                            val outInfo = exportHssfZipToDownloads()
                            mainHandler.post { result.success(outInfo) }
                        } catch (e: Exception) {
                            mainHandler.post { result.error("HSSF_EXPORT_ERR", e.message, null) }
                        }
                    }
                }
                else -> result.notImplemented()
            }
        }

        val wmc = MethodChannel(flutterEngine.dartExecutor.binaryMessenger, weatherChannelName)
        HasioWeatherAlarmScheduler.onScheduledAlarmFired = { slotKey, slotHour ->
            wmc.invokeMethod(
                "onScheduledWeatherTrigger",
                hashMapOf("slotKey" to slotKey, "hour" to slotHour)
            )
        }
        HasioWeatherAlarmScheduler.scheduleNext(applicationContext)

        wmc.setMethodCallHandler { call, result ->
            when (call.method) {
                "secureGet" -> {
                    val key = call.argument<String>("key") ?: ""
                    result.success(secureGetString(key))
                }
                "secureSet" -> {
                    val key = call.argument<String>("key") ?: ""
                    val value = call.argument<String>("value") ?: ""
                    try {
                        securePutString(key, value)
                        result.success(true)
                    } catch (e: Exception) {
                        result.error("KEYSTORE_ERR", e.message, null)
                    }
                }
                "secureDelete" -> {
                    val key = call.argument<String>("key") ?: ""
                    secureDeleteKey(key)
                    result.success(true)
                }
                "getCurrentLocation" -> {
                    val forceFresh = call.argument<Boolean>("forceFresh") ?: false
                    fetchCurrentLocation(forceFresh, result)
                }
                "scheduleDailyWeatherAlarms" -> {
                    try {
                        result.success(HasioWeatherAlarmScheduler.scheduleNext(applicationContext))
                    } catch (e: Exception) {
                        result.error("ALARM_ERR", e.message, null)
                    }
                }
                "releaseScheduledWakeLock" -> {
                    HasioWeatherAlarmScheduler.releaseWakeLock()
                    result.success(true)
                }
                "getTileCacheDir" -> {
                    try {
                        val dir = java.io.File(filesDir, "osm_tile_cache")
                        if (!dir.exists()) dir.mkdirs()
                        result.success(dir.absolutePath)
                    } catch (e: Exception) {
                        result.error("CACHE_DIR_ERR", e.message, null)
                    }
                }
                "composeRadarFrame" -> {
                    @Suppress("UNCHECKED_CAST")
                    val args = call.arguments as? Map<String, Any?>
                    if (args == null) {
                        result.error("ARG_ERR", "Missing args", null)
                    } else {
                        bgExecutor.execute {
                            try {
                                val out = composeRadarFrame(args)
                                mainHandler.post { result.success(out) }
                            } catch (e: Exception) {
                                mainHandler.post { result.error("RADAR_ERR", e.message, null) }
                            }
                        }
                    }
                }
                else -> result.notImplemented()
            }
        }

        val tmc = MethodChannel(flutterEngine.dartExecutor.binaryMessenger, telemetryChannelName)
        tmc.setMethodCallHandler { call, result ->
            when (call.method) {
                "secureGet" -> {
                    val key = call.argument<String>("key") ?: ""
                    result.success(secureGetString(key))
                }
                "secureSet" -> {
                    val key = call.argument<String>("key") ?: ""
                    val value = call.argument<String>("value") ?: ""
                    try {
                        securePutString(key, value)
                        result.success(true)
                    } catch (e: Exception) {
                        result.error("KEYSTORE_ERR", e.message, null)
                    }
                }
                "secureDelete" -> {
                    val key = call.argument<String>("key") ?: ""
                    secureDeleteKey(key)
                    result.success(true)
                }
                else -> result.notImplemented()
            }
        }
    }

    override fun onDestroy() {
        HasioWeatherAlarmScheduler.onScheduledAlarmFired = null
        HasioWeatherAlarmScheduler.releaseWakeLock()
        super.onDestroy()
    }

    private fun refreshMediaSessions() {
        if (!isNotificationListenerEnabled()) return
        try {
            val msm = getSystemService(Context.MEDIA_SESSION_SERVICE) as MediaSessionManager
            val comp = ComponentName(this, HasioNotificationService::class.java)
            if (!sessionListenerRegistered) {
                msm.addOnActiveSessionsChangedListener(sessionsChangedListener, comp, mainHandler)
                sessionListenerRegistered = true
            }
            val list = msm.getActiveSessions(comp)
            bindBestController(list)
        } catch (_: Exception) {
        }
    }

    private fun bindBestController(controllers: List<MediaController>?) {
        val best = controllers?.firstOrNull {
            val st = it.playbackState?.state
            st == PlaybackState.STATE_PLAYING || st == PlaybackState.STATE_BUFFERING
        } ?: controllers?.firstOrNull()

        if (activeController?.sessionToken != best?.sessionToken) {
            try {
                activeController?.unregisterCallback(controllerCallback)
            } catch (_: Exception) {
            }
            activeController = best
            try {
                activeController?.registerCallback(controllerCallback, mainHandler)
            } catch (_: Exception) {
            }
        }
    }

    private fun handleWatchMediaCommand(cmd: String) {
        refreshMediaSessions()
        val am = getSystemService(Context.AUDIO_SERVICE) as AudioManager
        val ctrl = activeController

        when (cmd) {
            "VOL_UP" -> {
                am.adjustStreamVolume(
                    AudioManager.STREAM_MUSIC,
                    AudioManager.ADJUST_RAISE,
                    AudioManager.FLAG_SHOW_UI
                )
            }
            "VOL_DOWN" -> {
                am.adjustStreamVolume(
                    AudioManager.STREAM_MUSIC,
                    AudioManager.ADJUST_LOWER,
                    AudioManager.FLAG_SHOW_UI
                )
            }
            "PLAY_PAUSE" -> {
                if (ctrl != null) {
                    val st = ctrl.playbackState?.state
                    if (st == PlaybackState.STATE_PLAYING || st == PlaybackState.STATE_BUFFERING) {
                        ctrl.transportControls.pause()
                    } else {
                        ctrl.transportControls.play()
                    }
                } else {
                    dispatchMediaKey(am, KeyEvent.KEYCODE_MEDIA_PLAY_PAUSE)
                }
            }
            "NEXT" -> {
                if (ctrl != null) {
                    ctrl.transportControls.skipToNext()
                } else {
                    dispatchMediaKey(am, KeyEvent.KEYCODE_MEDIA_NEXT)
                }
            }
            "PREV" -> {
                if (ctrl != null) {
                    ctrl.transportControls.skipToPrevious()
                } else {
                    dispatchMediaKey(am, KeyEvent.KEYCODE_MEDIA_PREVIOUS)
                }
            }
            "SYNC" -> {
                pushMediaStateToFlutter(forceArt = true)
                return
            }
        }

        pushMediaStateToFlutter(forceArt = false)
        mainHandler.postDelayed({
            refreshMediaSessions()
            pushMediaStateToFlutter(forceArt = false)
        }, 180L)
    }

    private fun dispatchMediaKey(am: AudioManager, keyCode: Int) {
        val now = SystemClock.uptimeMillis()
        am.dispatchMediaKeyEvent(KeyEvent(now, now, KeyEvent.ACTION_DOWN, keyCode, 0))
        am.dispatchMediaKeyEvent(KeyEvent(now, now, KeyEvent.ACTION_UP, keyCode, 0))
    }

    private fun pushMediaStateToFlutter(forceArt: Boolean) {
        val mc = methodChannel ?: return
        val am = getSystemService(Context.AUDIO_SERVICE) as AudioManager
        val curVol = am.getStreamVolume(AudioManager.STREAM_MUSIC)
        val maxVol = am.getStreamMaxVolume(AudioManager.STREAM_MUSIC).coerceAtLeast(1)
        val volPct = ((curVol * 100 + maxVol / 2) / maxVol).coerceIn(0, 100)

        val ctrl = activeController
        val pb = ctrl?.playbackState
        val meta = ctrl?.metadata

        val playing = pb?.state == PlaybackState.STATE_PLAYING ||
                pb?.state == PlaybackState.STATE_BUFFERING
        val posSec = ((pb?.position ?: 0L).coerceAtLeast(0L) / 1000L).toInt()
        val durSec = ((meta?.getLong(MediaMetadata.METADATA_KEY_DURATION) ?: 0L)
            .coerceAtLeast(0L) / 1000L).toInt()

        val appName = resolvePlayerName(ctrl?.packageName ?: "")
        val rawTitle = (meta?.getString(MediaMetadata.METADATA_KEY_TITLE)
            ?: meta?.getString(MediaMetadata.METADATA_KEY_DISPLAY_TITLE)
            ?: "").trim()
        val hasMedia = ctrl != null && rawTitle.isNotEmpty()
        val title = rawTitle
        val artist = (meta?.getString(MediaMetadata.METADATA_KEY_ARTIST)
            ?: meta?.getString(MediaMetadata.METADATA_KEY_ALBUM_ARTIST)
            ?: meta?.getString(MediaMetadata.METADATA_KEY_DISPLAY_SUBTITLE)
            ?: "").trim()

        val artBmp = if (hasMedia) {
            meta?.getBitmap(MediaMetadata.METADATA_KEY_ALBUM_ART)
                ?: meta?.getBitmap(MediaMetadata.METADATA_KEY_ART)
                ?: meta?.getBitmap(MediaMetadata.METADATA_KEY_DISPLAY_ICON)
        } else {
            null
        }
        val artBytes = if (artBmp != null) ditherBitmapToWatch72x72(artBmp) else null

        val payload = HashMap<String, Any>()
        payload["hasMedia"] = hasMedia
        payload["playing"] = playing
        payload["volPct"] = volPct
        payload["posSec"] = posSec
        payload["durSec"] = durSec
        payload["app"] = appName
        payload["title"] = title
        payload["artist"] = artist
        payload["forceArt"] = forceArt
        if (artBytes != null) {
            payload["artBytes"] = artBytes
        }

        mainHandler.post {
            mc.invokeMethod("onMediaStateChanged", payload)
        }
    }

    /**
     * Center-crops [src] to square, downscales to 72x72, applies Floyd-Steinberg
     * error-diffusion dithering into the JDI LPM013M126A 8-color 3-bit RGB palette
     * (R=bit2, G=bit1, B=bit0), and packs 2 pixels/byte (72 * 36 = 2,592 bytes).
     */
    private fun ditherBitmapToWatch72x72(src: Bitmap): ByteArray {
        val w = 72
        val h = 72
        val side = minOf(src.width, src.height).coerceAtLeast(1)
        val x0 = (src.width - side) / 2
        val y0 = (src.height - side) / 2
        val cropped = Bitmap.createBitmap(src, x0, y0, side, side)
        val scaled = Bitmap.createScaledBitmap(cropped, w, h, true)

        val pixels = IntArray(w * h)
        scaled.getPixels(pixels, 0, w, 0, 0, w, h)

        val rBuf = FloatArray(w * h)
        val gBuf = FloatArray(w * h)
        val bBuf = FloatArray(w * h)

        for (i in pixels.indices) {
            val p = pixels[i]
            val r = ((p shr 16) and 0xFF).toFloat()
            val g = ((p shr 8) and 0xFF).toFloat()
            val b = (p and 0xFF).toFloat()
            // Subtle 1.12x contrast expansion around mid-gray so dithered album art pops on MIP LCD
            rBuf[i] = ((r - 128f) * 1.12f + 128f).coerceIn(0f, 255f)
            gBuf[i] = ((g - 128f) * 1.12f + 128f).coerceIn(0f, 255f)
            bBuf[i] = ((b - 128f) * 1.12f + 128f).coerceIn(0f, 255f)
        }

        val indices = IntArray(w * h)
        for (y in 0 until h) {
            for (x in 0 until w) {
                val idx = y * w + x
                val oldR = rBuf[idx].coerceIn(0f, 255f)
                val oldG = gBuf[idx].coerceIn(0f, 255f)
                val oldB = bBuf[idx].coerceIn(0f, 255f)

                val rBit = if (oldR >= 128f) 1 else 0
                val gBit = if (oldG >= 128f) 1 else 0
                val bBit = if (oldB >= 128f) 1 else 0

                // LPM013M126A 3-bit RGB index: Red=4, Green=2, Blue=1
                indices[idx] = (rBit shl 2) or (gBit shl 1) or bBit

                val errR = oldR - if (rBit == 1) 255f else 0f
                val errG = oldG - if (gBit == 1) 255f else 0f
                val errB = oldB - if (bBit == 1) 255f else 0f

                fun diffuse(nx: Int, ny: Int, weight: Float) {
                    if (nx in 0 until w && ny in 0 until h) {
                        val nIdx = ny * w + nx
                        rBuf[nIdx] = (rBuf[nIdx] + errR * weight).coerceIn(0f, 255f)
                        gBuf[nIdx] = (gBuf[nIdx] + errG * weight).coerceIn(0f, 255f)
                        bBuf[nIdx] = (bBuf[nIdx] + errB * weight).coerceIn(0f, 255f)
                    }
                }

                diffuse(x + 1, y, 7f / 16f)
                diffuse(x - 1, y + 1, 3f / 16f)
                diffuse(x, y + 1, 5f / 16f)
                diffuse(x + 1, y + 1, 1f / 16f)
            }
        }

        val packed = ByteArray(h * (w / 2))
        for (y in 0 until h) {
            val rowOff = y * (w / 2)
            for (xb in 0 until (w / 2)) {
                val c0 = indices[y * w + xb * 2] and 0x07
                val c1 = indices[y * w + xb * 2 + 1] and 0x07
                packed[rowOff + xb] = (c0 or (c1 shl 4)).toByte()
            }
        }
        return packed
    }

    private fun resolvePlayerName(pkg: String): String {
        if (pkg.isEmpty()) return "Media"
        val lower = pkg.lowercase()
        return when {
            lower.contains("spotify") -> "Spotify"
            lower.contains("apps.youtube.music") -> "YT Music"
            lower.contains("youtube") -> "YouTube"
            lower.contains("apple.android.music") -> "Apple Music"
            lower.contains("tidal") -> "Tidal"
            lower.contains("deezer") -> "Deezer"
            lower.contains("soundcloud") -> "SoundCloud"
            lower.contains("pandora") -> "Pandora"
            lower.contains("pocketcasts") -> "PocketCasts"
            lower.contains("vlc") -> "VLC"
            else -> {
                try {
                    val ai = packageManager.getApplicationInfo(pkg, 0)
                    packageManager.getApplicationLabel(ai).toString().take(12)
                } catch (_: Exception) {
                    pkg.substringAfterLast('.').take(12)
                }
            }
        }
    }

    private fun isNotificationListenerEnabled(): Boolean {
        val flat = Settings.Secure.getString(contentResolver, "enabled_notification_listeners")
        return flat != null && flat.contains(packageName)
    }

    private fun postSystemNotification(urgent: Boolean, title: String, body: String) {
        val nm = getSystemService(Context.NOTIFICATION_SERVICE) as NotificationManager
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            val ch = NotificationChannel(
                testChannelId,
                "Hasio Test Notifications",
                NotificationManager.IMPORTANCE_HIGH
            )
            nm.createNotificationChannel(ch)
        }

        val builder = NotificationCompat.Builder(this, testChannelId)
            .setSmallIcon(android.R.drawable.stat_notify_chat)
            .setContentTitle(title)
            .setContentText(body)
            .setStyle(NotificationCompat.BigTextStyle().bigText(body))
            .setPriority(NotificationCompat.PRIORITY_HIGH)
            .setAutoCancel(true)

        if (urgent) {
            builder.setCategory(Notification.CATEGORY_CALL)
        } else {
            builder.setCategory(Notification.CATEGORY_MESSAGE)
        }

        nm.notify(testNotifId++, builder.build())
    }

    // =========================================================================
    // Android Keystore (AES-256-GCM) Secret Storage for Weather/Radar API Keys
    // =========================================================================
    private fun getOrCreateKeystoreSecret(): SecretKey {
        val ks = KeyStore.getInstance("AndroidKeyStore")
        ks.load(null)
        val existing = ks.getKey(keystoreAlias, null) as? SecretKey
        if (existing != null) return existing

        val kg = KeyGenerator.getInstance(KeyProperties.KEY_ALGORITHM_AES, "AndroidKeyStore")
        val spec = KeyGenParameterSpec.Builder(
            keystoreAlias,
            KeyProperties.PURPOSE_ENCRYPT or KeyProperties.PURPOSE_DECRYPT
        )
            .setBlockModes(KeyProperties.BLOCK_MODE_GCM)
            .setEncryptionPaddings(KeyProperties.ENCRYPTION_PADDING_NONE)
            .setKeySize(256)
            .build()
        kg.init(spec)
        return kg.generateKey()
    }

    private fun securePutString(key: String, value: String) {
        if (key.isEmpty()) return
        val prefs = getSharedPreferences(securePrefsName, Context.MODE_PRIVATE)
        if (value.isEmpty()) {
            prefs.edit().remove(key).apply()
            return
        }
        val cipher = Cipher.getInstance("AES/GCM/NoPadding")
        cipher.init(Cipher.ENCRYPT_MODE, getOrCreateKeystoreSecret())
        val iv = cipher.iv
        val ct = cipher.doFinal(value.toByteArray(Charsets.UTF_8))
        val combined = ByteArray(1 + iv.size + ct.size)
        combined[0] = iv.size.toByte()
        System.arraycopy(iv, 0, combined, 1, iv.size)
        System.arraycopy(ct, 0, combined, 1 + iv.size, ct.size)
        val encoded = Base64.encodeToString(combined, Base64.NO_WRAP)
        prefs.edit().putString(key, encoded).apply()
    }

    private fun secureGetString(key: String): String? {
        if (key.isEmpty()) return null
        val prefs = getSharedPreferences(securePrefsName, Context.MODE_PRIVATE)
        val encoded = prefs.getString(key, null) ?: return null
        return try {
            val combined = Base64.decode(encoded, Base64.NO_WRAP)
            if (combined.size < 14) return null
            val ivLen = combined[0].toInt() and 0xFF
            if (ivLen <= 0 || combined.size <= 1 + ivLen) return null
            val iv = combined.copyOfRange(1, 1 + ivLen)
            val ct = combined.copyOfRange(1 + ivLen, combined.size)
            val cipher = Cipher.getInstance("AES/GCM/NoPadding")
            cipher.init(Cipher.DECRYPT_MODE, getOrCreateKeystoreSecret(), GCMParameterSpec(128, iv))
            String(cipher.doFinal(ct), Charsets.UTF_8)
        } catch (_: Exception) {
            null
        }
    }

    private fun secureDeleteKey(key: String) {
        if (key.isEmpty()) return
        getSharedPreferences(securePrefsName, Context.MODE_PRIVATE).edit().remove(key).apply()
    }

    // =========================================================================
    // Native Android LocationManager + Best-Effort Reverse Geocoding
    // =========================================================================
    @SuppressLint("MissingPermission")
    private fun fetchCurrentLocation(forceFresh: Boolean, result: MethodChannel.Result) {
        val hasFine = ContextCompat.checkSelfPermission(
            this, Manifest.permission.ACCESS_FINE_LOCATION
        ) == PackageManager.PERMISSION_GRANTED
        val hasCoarse = ContextCompat.checkSelfPermission(
            this, Manifest.permission.ACCESS_COARSE_LOCATION
        ) == PackageManager.PERMISSION_GRANTED

        if (!hasFine && !hasCoarse) {
            result.error("PERM_DENIED", "Location permission not granted", null)
            return
        }

        val lm = getSystemService(Context.LOCATION_SERVICE) as LocationManager
        val providers = buildList {
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S &&
                lm.allProviders.contains(LocationManager.FUSED_PROVIDER)
            ) {
                add(LocationManager.FUSED_PROVIDER)
            }
            if (hasFine && lm.isProviderEnabled(LocationManager.GPS_PROVIDER)) {
                add(LocationManager.GPS_PROVIDER)
            }
            if (lm.isProviderEnabled(LocationManager.NETWORK_PROVIDER)) {
                add(LocationManager.NETWORK_PROVIDER)
            }
            if (lm.allProviders.contains(LocationManager.PASSIVE_PROVIDER)) {
                add(LocationManager.PASSIVE_PROVIDER)
            }
        }

        var bestLast: Location? = null
        for (p in providers) {
            try {
                val loc = lm.getLastKnownLocation(p) ?: continue
                if (bestLast == null || loc.time > bestLast!!.time) {
                    bestLast = loc
                }
            } catch (_: Exception) {
            }
        }

        val nowMs = System.currentTimeMillis()
        if (!forceFresh && bestLast != null && (nowMs - bestLast!!.time) < 5 * 60_000L) {
            finishLocationResult(bestLast!!, result)
            return
        }

        val activeProvider = providers.firstOrNull {
            it != LocationManager.PASSIVE_PROVIDER && lm.isProviderEnabled(it)
        }
        if (activeProvider == null) {
            if (bestLast != null) {
                finishLocationResult(bestLast!!, result)
            } else {
                result.error("NO_PROVIDER", "No enabled location provider found", null)
            }
            return
        }

        var completed = false
        fun deliver(loc: Location?) {
            mainHandler.post {
                if (completed) return@post
                completed = true
                val chosen = loc ?: bestLast
                if (chosen != null) {
                    finishLocationResult(chosen, result)
                } else {
                    result.error("NO_FIX", "Timed out waiting for location fix", null)
                }
            }
        }

        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            val cancelSig = CancellationSignal()
            mainHandler.postDelayed({
                if (!completed) {
                    cancelSig.cancel()
                    deliver(null)
                }
            }, 8000L)
            try {
                lm.getCurrentLocation(activeProvider, cancelSig, mainExecutor) { loc ->
                    deliver(loc)
                }
            } catch (_: Exception) {
                deliver(null)
            }
        } else {
            val listener = object : LocationListener {
                override fun onLocationChanged(location: Location) {
                    try { lm.removeUpdates(this) } catch (_: Exception) {}
                    deliver(location)
                }
                @Deprecated("Deprecated in Java")
                override fun onStatusChanged(provider: String?, status: Int, extras: Bundle?) {}
                override fun onProviderEnabled(provider: String) {}
                override fun onProviderDisabled(provider: String) {}
            }
            mainHandler.postDelayed({
                if (!completed) {
                    try { lm.removeUpdates(listener) } catch (_: Exception) {}
                    deliver(null)
                }
            }, 8000L)
            try {
                @Suppress("DEPRECATION")
                lm.requestSingleUpdate(activeProvider, listener, Looper.getMainLooper())
            } catch (_: Exception) {
                deliver(null)
            }
        }
    }

    private fun finishLocationResult(loc: Location, result: MethodChannel.Result) {
        bgExecutor.execute {
            var placeName = ""
            try {
                if (Geocoder.isPresent()) {
                    val geo = Geocoder(this, Locale.getDefault())
                    @Suppress("DEPRECATION")
                    val list = geo.getFromLocation(loc.latitude, loc.longitude, 1)
                    val addr = list?.firstOrNull()
                    if (addr != null) {
                        placeName = addr.locality
                            ?: addr.subAdminArea
                            ?: addr.adminArea
                            ?: ""
                    }
                }
            } catch (_: Exception) {
            }

            val payload = hashMapOf<String, Any>(
                "lat" to loc.latitude,
                "lon" to loc.longitude,
                "accuracyM" to loc.accuracy.toDouble(),
                "timestampMs" to loc.time,
                "place" to placeName
            )
            mainHandler.post { result.success(payload) }
        }
    }

    // =========================================================================
    // Native CartoDB Positron + Rainbow.ai (dbz_u8) Radar Compositor & MIP Quantizer
    // =========================================================================
    private fun composeRadarFrame(args: Map<String, Any?>): Map<String, Any> {
        val outW = (args["width"] as? Number)?.toInt() ?: 176
        val outH = (args["height"] as? Number)?.toInt() ?: 176
        val originPxX = (args["originPxX"] as? Number)?.toInt() ?: 0
        val originPxY = (args["originPxY"] as? Number)?.toInt() ?: 0
        val centerX = (args["centerX"] as? Number)?.toInt() ?: ((outW * 2 + 1) / 3)
        val centerY = (args["centerY"] as? Number)?.toInt() ?: (outH / 2)

        @Suppress("UNCHECKED_CAST")
        val mapTiles = (args["mapTiles"] as? List<Map<String, Any?>>) ?: emptyList()
        @Suppress("UNCHECKED_CAST")
        val nowTiles = (args["nowTiles"] as? List<Map<String, Any?>>) ?: emptyList()
        @Suppress("UNCHECKED_CAST")
        val fcstTiles = (args["fcstTiles"] as? List<Map<String, Any?>>) ?: emptyList()

        fun stitchTiles(tiles: List<Map<String, Any?>>, fillColor: Int): Bitmap {
            val bmp = Bitmap.createBitmap(outW, outH, Bitmap.Config.ARGB_8888)
            val canvas = Canvas(bmp)
            canvas.drawColor(fillColor)
            for (t in tiles) {
                val tx = (t["tx"] as? Number)?.toInt() ?: continue
                val ty = (t["ty"] as? Number)?.toInt() ?: continue
                val bytes = t["bytes"] as? ByteArray ?: continue
                val decoded = BitmapFactory.decodeByteArray(bytes, 0, bytes.size) ?: continue
                val dx = tx * 256 - originPxX
                val dy = ty * 256 - originPxY
                canvas.drawBitmap(decoded, dx.toFloat(), dy.toFloat(), null)
                decoded.recycle()
            }
            return bmp
        }

        val mapBmp = stitchTiles(mapTiles, Color.rgb(244, 243, 240))
        val nowBmp = stitchTiles(nowTiles, Color.TRANSPARENT)
        val fcstBmp = stitchTiles(fcstTiles, Color.TRANSPARENT)

        val mapPx = IntArray(outW * outH)
        val nowPx = IntArray(outW * outH)
        val fcstPx = IntArray(outW * outH)
        mapBmp.getPixels(mapPx, 0, outW, 0, 0, outW, outH)
        nowBmp.getPixels(nowPx, 0, outW, 0, 0, outW, outH)
        fcstBmp.getPixels(fcstPx, 0, outW, 0, 0, outW, outH)

        // Reflective MIP 8-color preview palette (matches firmware/sim/sim_fb.c)
        val mipPreviewArgb = intArrayOf(
            0xFF1A1E24.toInt(), // 0: LPM_BLACK
            0xFF2858B8.toInt(), // 1: LPM_BLUE
            0xFF2E9E4B.toInt(), // 2: LPM_GREEN
            0xFF3CB8C8.toInt(), // 3: LPM_CYAN
            0xFFD03838.toInt(), // 4: LPM_RED
            0xFFB83CA8.toInt(), // 5: LPM_MAGENTA
            0xFFE6C832.toInt(), // 6: LPM_YELLOW
            0xFFECEFEA.toInt(), // 7: LPM_WHITE
        )

        // 4x4 Bayer threshold matrix for clean water shading on Paper-White MIP
        val bayer4 = arrayOf(
            intArrayOf(0, 8, 2, 10),
            intArrayOf(12, 4, 14, 6),
            intArrayOf(3, 11, 1, 9),
            intArrayOf(15, 7, 13, 5)
        )

        val totalPx = outW * outH
        val indices = IntArray(totalPx)
        val baseIdx = IntArray(totalPx)
        val waterMask = BooleanArray(totalPx)
        val nowMask = FloatArray(totalPx)
        val fcstDbz = FloatArray(totalPx)
        val snowMask = FloatArray(totalPx)
        var rainNowPixels = 0
        var rainFcstPixels = 0

        // Pre-classify blue water pixels in OpenStreetMap PNG tiles (#AAD3DF)
        for (i in 0 until totalPx) {
            val mp = mapPx[i]
            val mr = Color.red(mp)
            val mg = Color.green(mp)
            val mb = Color.blue(mp)
            waterMask[i] = (mb - mr >= 18) && (mb >= 180) && (mg >= 170)
        }

        for (y in 0 until outH) {
            for (x in 0 until outW) {
                val i = y * outW + x
                val mp = mapPx[i]
                val mr = Color.red(mp)
                val mg = Color.green(mp)
                val mb = Color.blue(mp)
                val luma = (mr * 299 + mg * 587 + mb * 114) / 1000
                val maxC = maxOf(mr, maxOf(mg, mb))
                val minC = minOf(mr, minOf(mg, mb))
                val chroma = maxC - minC

                // 1. Dark Inky-Frame-style MIP basemap (no city labels):
                //    - Land -> deep LPM_BLACK
                //    - Water (Thames/estuary/sea) -> deep LPM_BLUE/LPM_BLACK stipple
                //    - Motorways -> bright solid LPM_WHITE
                //    - Secondary / A-roads (one level finer) -> delicate LPM_WHITE/LPM_BLACK spiderweb
                val isWater = waterMask[i]
                val isCoastEdge = (x > 0 && waterMask[i - 1] != isWater) ||
                        (y > 0 && waterMask[i - outW] != isWater)
                val isMotorway = !isWater && luma < 185 &&
                        ((mr - mb >= 35) || (mr - mg >= 35)) && chroma >= 35
                val isARoad = !isWater && !isMotorway &&
                        (mr >= mb + 18) && (mr >= mg + 2) && luma < 246 && chroma >= 22

                baseIdx[i] = when {
                    isWater -> if (bayer4[y and 3][x and 3] < 10) 1 else 0 // deep blue-black water
                    isCoastEdge -> 1 // LPM_BLUE shoreline
                    isMotorway -> 7 // LPM_WHITE motorways
                    isARoad -> if (((x + y) and 1) == 0) 7 else 0 // fine white A-road web
                    else -> 0 // LPM_BLACK land
                }

                // 2. Extract continuous Rainbow.ai dbz_u8 fields (matches rain_radar/server/main.py):
                val np = nowPx[i]
                val na = Color.alpha(np)
                val nowInt = Color.red(np) and 127
                if (na > 0 && nowInt >= 22) {
                    rainNowPixels++
                    nowMask[i] = 1f
                }

                val fp = fcstPx[i]
                val fa = Color.alpha(fp)
                val fr = Color.red(fp)
                val fcstSnow = (fr and 128) != 0
                val fcstInt = fr and 127
                if (fa > 0 && fcstInt >= 22) {
                    rainFcstPixels++
                    // Map [22..127] -> [15..127] so outer rain boundary feathers smoothly from 0..26
                    val clamped = fcstInt.coerceIn(22, 127)
                    fcstDbz[i] = 15f + (clamped - 22f) * (112f / 105f)
                    if (fcstSnow) {
                        snowMask[i] = 1f
                    }
                }
            }
        }

        // Separable 3x3 binomial smoothing ([1, 2, 1] / 4) to emulate main.py's bilinear resize
        fun blur3x3(src: FloatArray, passes: Int): FloatArray {
            var cur = src.copyOf()
            val tmp = FloatArray(totalPx)
            val dst = FloatArray(totalPx)
            repeat(passes) {
                for (y in 0 until outH) {
                    val rOff = y * outW
                    for (x in 0 until outW) {
                        val xm = if (x > 0) cur[rOff + x - 1] else cur[rOff + x]
                        val xc = cur[rOff + x]
                        val xp = if (x + 1 < outW) cur[rOff + x + 1] else cur[rOff + x]
                        tmp[rOff + x] = (xm + 2f * xc + xp) * 0.25f
                    }
                }
                for (y in 0 until outH) {
                    val ymOff = if (y > 0) (y - 1) * outW else y * outW
                    val ycOff = y * outW
                    val ypOff = if (y + 1 < outH) (y + 1) * outW else y * outW
                    for (x in 0 until outW) {
                        dst[ycOff + x] = (tmp[ymOff + x] + 2f * tmp[ycOff + x] + tmp[ypOff + x]) * 0.25f
                    }
                }
                System.arraycopy(dst, 0, cur, 0, totalPx)
            }
            return cur
        }

        val fcstSmooth = blur3x3(fcstDbz, 3)
        val nowSmooth = blur3x3(nowMask, 2)
        val snowSmooth = blur3x3(snowMask, 2)

        // Serpentine Floyd-Steinberg error-diffusion dithering along the rain_radar color stops:
        //   0  -> 0 (LPM_BLACK / basemap roads & water shine through outer halo)
        //   26 -> 1 (LPM_BLUE outer halo & moderate rain)
        //   48 -> 6 (LPM_YELLOW heavy rain)
        //   92 -> 4 (LPM_RED very heavy rain; dithers 50/50 with YELLOW around 70 to form ORANGE!)
        //   127-> 7 (LPM_WHITE extreme peak)
        val rainStopV = floatArrayOf(0f, 26f, 48f, 92f, 127f)
        val rainStopC = intArrayOf(0, 1, 6, 4, 7)
        val snowStopV = floatArrayOf(0f, 26f, 75f, 127f)
        val snowStopC = intArrayOf(0, 3, 7, 7)

        val valBuf = fcstSmooth.copyOf()
        val nowErrB = FloatArray(totalPx)
        val nowErrG = FloatArray(totalPx)

        for (y in 0 until outH) {
            val leftToRight = (y and 1) == 0
            val xStart = if (leftToRight) 0 else (outW - 1)
            val xEnd = if (leftToRight) outW else -1
            val step = if (leftToRight) 1 else -1

            var x = xStart
            while (x != xEnd) {
                val i = y * outW + x
                val rawV = fcstSmooth[i]

                if (rawV < 2.2f) {
                    val nw = nowSmooth[i]
                    if (nw >= 0.12f) {
                        // Organic Floyd-Steinberg dither of "now" footprint:
                        // matches main.py intensity_to_color(INTENSITY_MIN=22) = (0, 102, 153)
                        val tb = nw * 0.48f + nowErrB[i]
                        val tg = nw * 0.22f + nowErrG[i]
                        val c: Int
                        val eb: Float
                        val eg: Float
                        if (tb >= 0.5f && tb >= tg) {
                            c = 1 // LPM_BLUE
                            eb = tb - 1f
                            eg = tg
                        } else if (tg >= 0.5f) {
                            c = 2 // LPM_GREEN
                            eb = tb
                            eg = tg - 1f
                        } else {
                            c = baseIdx[i]
                            eb = tb
                            eg = tg
                        }
                        indices[i] = c

                        fun diffuseNow(nx: Int, ny: Int, w: Float) {
                            if (nx in 0 until outW && ny in 0 until outH) {
                                val ni = ny * outW + nx
                                nowErrB[ni] += eb * w
                                nowErrG[ni] += eg * w
                            }
                        }
                        diffuseNow(x + step, y, 7f / 16f)
                        diffuseNow(x - step, y + 1, 3f / 16f)
                        diffuseNow(x, y + 1, 5f / 16f)
                        diffuseNow(x + step, y + 1, 1f / 16f)
                    } else {
                        indices[i] = baseIdx[i]
                    }
                    x += step
                    continue
                }

                val v = valBuf[i].coerceIn(0f, 127f)
                val isSnow = snowSmooth[i] >= 0.4f
                val stopV = if (isSnow) snowStopV else rainStopV
                val stopC = if (isSnow) snowStopC else rainStopC

                var chosenV = stopV[0]
                var chosenC = stopC[0]
                for (s in 0 until (stopV.size - 1)) {
                    val v0 = stopV[s]
                    val v1 = stopV[s + 1]
                    if (v <= v1 || s == stopV.size - 2) {
                        val mid = 0.5f * (v0 + v1)
                        if (v >= mid) {
                            chosenV = v1
                            chosenC = stopC[s + 1]
                        } else {
                            chosenV = v0
                            chosenC = stopC[s]
                        }
                        break
                    }
                }

                indices[i] = if (chosenC == 0) baseIdx[i] else chosenC
                val err = v - chosenV

                fun diffuseFcst(nx: Int, ny: Int, w: Float) {
                    if (nx in 0 until outW && ny in 0 until outH) {
                        val ni = ny * outW + nx
                        if (fcstSmooth[ni] >= 2.2f) {
                            valBuf[ni] += err * w
                        }
                    }
                }
                diffuseFcst(x + step, y, 7f / 16f)
                diffuseFcst(x - step, y + 1, 3f / 16f)
                diffuseFcst(x, y + 1, 5f / 16f)
                diffuseFcst(x + step, y + 1, 1f / 16f)

                x += step
            }
        }

        // 3. Draw crisp red GPS location pin with thin white outline (matches Inky Frame)
        fun setDot(px: Int, py: Int, idx: Int) {
            if (px in 0 until outW && py in 0 until outH) {
                indices[py * outW + px] = idx
            }
        }
        for (dy in -3..3) {
            for (dx in -3..3) {
                val d2 = dx * dx + dy * dy
                when {
                    d2 <= 4 -> setDot(centerX + dx, centerY + dy, 4) // LPM_RED core
                    d2 <= 9 -> setDot(centerX + dx, centerY + dy, 7) // crisp thin LPM_WHITE ring
                }
            }
        }

        // 4. Pack 2 pixels/byte (low nibble = even x, high nibble = odd x) matching media_app.c ART format
        val rowBytes = outW / 2
        val packed = ByteArray(outH * rowBytes)
        val previewPx = IntArray(outW * outH)
        for (y in 0 until outH) {
            val rOff = y * rowBytes
            for (xb in 0 until rowBytes) {
                val c0 = indices[y * outW + xb * 2] and 0x07
                val c1 = indices[y * outW + xb * 2 + 1] and 0x07
                packed[rOff + xb] = (c0 or (c1 shl 4)).toByte()
                previewPx[y * outW + xb * 2] = mipPreviewArgb[c0]
                previewPx[y * outW + xb * 2 + 1] = mipPreviewArgb[c1]
            }
        }

        fun encodePng(bmp: Bitmap): ByteArray {
            val baos = ByteArrayOutputStream()
            bmp.compress(Bitmap.CompressFormat.PNG, 100, baos)
            return baos.toByteArray()
        }

        val previewBmp = Bitmap.createBitmap(previewPx, outW, outH, Bitmap.Config.ARGB_8888)
        val previewPng = encodePng(previewBmp)

        mapBmp.recycle()
        nowBmp.recycle()
        fcstBmp.recycle()
        previewBmp.recycle()

        return hashMapOf(
            "packed4bpp" to packed,
            "previewPng" to previewPng,
            "rainNowPixels" to rainNowPixels,
            "rainFcstPixels" to rainFcstPixels
        )
    }

    private fun queryNotifiableApps(extraPackages: Set<String>): List<Map<String, Any?>> {
        val pm = packageManager
        val installed = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            pm.getInstalledPackages(
                PackageManager.PackageInfoFlags.of(PackageManager.GET_PERMISSIONS.toLong())
            )
        } else {
            @Suppress("DEPRECATION")
            pm.getInstalledPackages(PackageManager.GET_PERMISSIONS)
        }

        val launcherIntent = Intent(Intent.ACTION_MAIN, null).apply {
            addCategory(Intent.CATEGORY_LAUNCHER)
        }
        val launcherPkgs = HashSet<String>()
        val resolved = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            pm.queryIntentActivities(launcherIntent, PackageManager.ResolveInfoFlags.of(0L))
        } else {
            @Suppress("DEPRECATION")
            pm.queryIntentActivities(launcherIntent, 0)
        }
        for (ri in resolved) {
            ri.activityInfo?.packageName?.let { launcherPkgs.add(it) }
        }

        val out = ArrayList<Map<String, Any?>>()
        for (pi in installed) {
            val pkg = pi.packageName ?: continue
            val ai = pi.applicationInfo ?: continue
            if (!ai.enabled) continue
            if (pkg == "android" || pkg == "com.android.systemui") continue

            val isSystem = (ai.flags and android.content.pm.ApplicationInfo.FLAG_SYSTEM) != 0
            val hasLauncher = launcherPkgs.contains(pkg)
            val requestsPostNotif =
                pi.requestedPermissions?.contains(Manifest.permission.POST_NOTIFICATIONS) == true
            val isSeen = extraPackages.contains(pkg)
            val lowerPkg = pkg.lowercase(Locale.US)
            val isCoreComm = lowerPkg.contains("dialer") ||
                lowerPkg.contains("telecom") ||
                lowerPkg.contains("messaging") ||
                lowerPkg.contains("mms") ||
                lowerPkg.contains("deskclock") ||
                lowerPkg.contains("calendar")

            val isOverlayOrStub = lowerPkg.contains(".overlay") ||
                lowerPkg.contains(".auto_generated_rro") ||
                lowerPkg.contains("iconpack") ||
                lowerPkg.contains("theme.")
            if (isOverlayOrStub && !hasLauncher && !isSeen) continue

            val include = hasLauncher || !isSystem || requestsPostNotif || isSeen || isCoreComm
            if (!include) continue

            val label = try {
                pm.getApplicationLabel(ai).toString().trim()
            } catch (_: Exception) {
                pkg
            }.ifEmpty { pkg }

            val iconPng = renderAppIconPng(pm, ai, 72)
            out.add(
                hashMapOf(
                    "pkg" to pkg,
                    "name" to label,
                    "icon" to iconPng,
                    "isSystem" to isSystem
                )
            )
        }

        out.sortBy { (it["name"] as? String)?.lowercase(Locale.US) ?: "" }
        return out
    }

    private fun renderAppIconPng(
        pm: PackageManager,
        ai: android.content.pm.ApplicationInfo,
        sizePx: Int
    ): ByteArray? {
        return try {
            val drawable = pm.getApplicationIcon(ai)
            val bmp = Bitmap.createBitmap(sizePx, sizePx, Bitmap.Config.ARGB_8888)
            val canvas = Canvas(bmp)
            drawable.setBounds(0, 0, sizePx, sizePx)
            drawable.draw(canvas)
            val baos = ByteArrayOutputStream()
            bmp.compress(Bitmap.CompressFormat.PNG, 90, baos)
            bmp.recycle()
            baos.toByteArray()
        } catch (_: Exception) {
            null
        }
    }

    private fun exportHssfZipToDownloads(): Map<String, Any> {
        val hssfDir = java.io.File(filesDir, "hssf")
        val hssfFiles = hssfDir
            .listFiles { f -> f.isFile && f.name.endsWith(".hssf") }
            ?.sortedBy { it.name }
            ?: emptyList()

        if (hssfFiles.isEmpty()) {
            throw IllegalStateException("No .hssf files available to export yet")
        }

        val stamp = SimpleDateFormat("yyyyMMdd_HHmmss", Locale.US).format(Date())
        val zipName = "Hasio_HSSF_$stamp.zip"
        var totalRawBytes = 0L

        val zipBytes = ByteArrayOutputStream().use { baos ->
            ZipOutputStream(baos).use { zos ->
                for (f in hssfFiles) {
                    val bytes = f.readBytes()
                    totalRawBytes += bytes.size.toLong()
                    val entry = ZipEntry(f.name)
                    entry.time = f.lastModified()
                    zos.putNextEntry(entry)
                    zos.write(bytes)
                    zos.closeEntry()
                }
            }
            baos.toByteArray()
        }

        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
            val values = ContentValues().apply {
                put(MediaStore.Downloads.DISPLAY_NAME, zipName)
                put(MediaStore.Downloads.MIME_TYPE, "application/zip")
                put(MediaStore.Downloads.IS_PENDING, 1)
            }
            val resolver = applicationContext.contentResolver
            val uri = resolver.insert(MediaStore.Downloads.EXTERNAL_CONTENT_URI, values)
                ?: throw IllegalStateException("MediaStore failed to create Downloads entry")
            resolver.openOutputStream(uri)?.use { os ->
                os.write(zipBytes)
            } ?: throw IllegalStateException("Failed to open output stream for $zipName")
            values.clear()
            values.put(MediaStore.Downloads.IS_PENDING, 0)
            resolver.update(uri, values, null, null)
        } else {
            @Suppress("DEPRECATION")
            val dlDir = Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DOWNLOADS)
            if (!dlDir.exists()) dlDir.mkdirs()
            java.io.File(dlDir, zipName).writeBytes(zipBytes)
        }

        return hashMapOf(
            "fileName" to zipName,
            "fileCount" to hssfFiles.size,
            "totalBytes" to totalRawBytes,
            "zipBytes" to zipBytes.size
        )
    }
}
