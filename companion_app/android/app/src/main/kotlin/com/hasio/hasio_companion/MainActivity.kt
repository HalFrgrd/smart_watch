package com.hasio.hasio_companion

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.content.ComponentName
import android.content.Context
import android.content.Intent
import android.graphics.Bitmap
import android.media.AudioManager
import android.media.MediaMetadata
import android.media.session.MediaController
import android.media.session.MediaSessionManager
import android.media.session.PlaybackState
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import android.provider.Settings
import android.view.KeyEvent
import androidx.core.app.NotificationCompat
import io.flutter.embedding.android.FlutterActivity
import io.flutter.embedding.engine.FlutterEngine
import io.flutter.plugin.common.MethodChannel

class MainActivity : FlutterActivity() {
    private val channelName = "com.hasio.hasio_companion/notifications"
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
                else -> result.notImplemented()
            }
        }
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
}
