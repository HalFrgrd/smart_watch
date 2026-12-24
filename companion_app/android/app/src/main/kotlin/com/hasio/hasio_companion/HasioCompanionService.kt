package com.hasio.hasio_companion

import android.Manifest
import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.Service
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.content.pm.ServiceInfo
import android.os.Build
import android.os.IBinder
import android.util.Log
import androidx.core.app.NotificationCompat
import androidx.core.app.ServiceCompat
import androidx.core.content.ContextCompat

/**
 * Persistent `connectedDevice` Foreground Service that keeps the cached FlutterEngine
 * and Android BluetoothGatt (`autoConnect`) handle alive across screen-off, Doze,
 * Recents swipe-away, and phone reboots.
 */
class HasioCompanionService : Service() {
    companion object {
        private const val TAG = "HasioCompanionSvc"
        const val NOTIF_CHANNEL_ID = "hasio_watch_link"
        const val NOTIF_ID = 100

        private const val EXTRA_TITLE = "title"
        private const val EXTRA_TEXT = "text"
        private const val DEFAULT_TITLE = "Hasio Watch"
        private const val DEFAULT_TEXT = "Maintaining watch connection"

        @Volatile
        private var running = false

        @Volatile
        private var lastTitle = DEFAULT_TITLE

        @Volatile
        private var lastText = DEFAULT_TEXT

        fun hasBluetoothConnectPermission(context: Context): Boolean {
            if (Build.VERSION.SDK_INT < Build.VERSION_CODES.S) return true
            return ContextCompat.checkSelfPermission(
                context,
                Manifest.permission.BLUETOOTH_CONNECT
            ) == PackageManager.PERMISSION_GRANTED
        }

        fun isAutoReconnectEnabledInPrefs(context: Context): Boolean {
            return try {
                val prefs = context.applicationContext.getSharedPreferences(
                    "FlutterSharedPreferences",
                    Context.MODE_PRIVATE
                )
                prefs.getBoolean("flutter.hasio_auto_reconnect", true)
            } catch (_: Exception) {
                true
            }
        }

        fun startIfPermitted(context: Context) {
            val appCtx = context.applicationContext
            if (!hasBluetoothConnectPermission(appCtx)) {
                Log.i(TAG, "Skipping foreground service start: BLUETOOTH_CONNECT not granted yet")
                return
            }
            if (!isAutoReconnectEnabledInPrefs(appCtx) && !running) {
                return
            }
            startOrUpdate(appCtx, lastTitle, lastText)
        }

        fun startOrUpdate(context: Context, title: String, text: String) {
            val appCtx = context.applicationContext
            val cleanTitle = title.ifBlank { DEFAULT_TITLE }
            val cleanText = text.ifBlank { DEFAULT_TEXT }
            lastTitle = cleanTitle
            lastText = cleanText

            if (!hasBluetoothConnectPermission(appCtx)) {
                return
            }

            if (running) {
                try {
                    val nm = appCtx.getSystemService(Context.NOTIFICATION_SERVICE) as NotificationManager
                    ensureChannel(nm)
                    nm.notify(NOTIF_ID, buildNotification(appCtx, cleanTitle, cleanText))
                    return
                } catch (_: Exception) {
                }
            }

            val intent = Intent(appCtx, HasioCompanionService::class.java).apply {
                putExtra(EXTRA_TITLE, cleanTitle)
                putExtra(EXTRA_TEXT, cleanText)
            }
            try {
                ContextCompat.startForegroundService(appCtx, intent)
            } catch (e: Exception) {
                Log.w(TAG, "startForegroundService deferred/blocked: ${e.message}")
            }
        }

        fun stop(context: Context) {
            val appCtx = context.applicationContext
            running = false
            try {
                appCtx.stopService(Intent(appCtx, HasioCompanionService::class.java))
            } catch (_: Exception) {
            }
        }

        private fun ensureChannel(nm: NotificationManager) {
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
                val existing = nm.getNotificationChannel(NOTIF_CHANNEL_ID)
                if (existing == null) {
                    val ch = NotificationChannel(
                        NOTIF_CHANNEL_ID,
                        "Watch Connection",
                        NotificationManager.IMPORTANCE_MIN
                    ).apply {
                        description = "Keeps the Hasio watch connected in the background"
                        setShowBadge(false)
                        setSound(null, null)
                        enableVibration(false)
                    }
                    nm.createNotificationChannel(ch)
                }
            }
        }

        private fun buildNotification(context: Context, title: String, text: String): Notification {
            val openIntent = Intent(context, MainActivity::class.java).apply {
                flags = Intent.FLAG_ACTIVITY_SINGLE_TOP or Intent.FLAG_ACTIVITY_CLEAR_TOP
            }
            val piFlags = PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE
            val pendingIntent = PendingIntent.getActivity(context, 0, openIntent, piFlags)

            return NotificationCompat.Builder(context, NOTIF_CHANNEL_ID)
                .setSmallIcon(android.R.drawable.stat_sys_data_bluetooth)
                .setContentTitle(title)
                .setContentText(text)
                .setOngoing(true)
                .setOnlyAlertOnce(true)
                .setSilent(true)
                .setPriority(NotificationCompat.PRIORITY_MIN)
                .setCategory(NotificationCompat.CATEGORY_SERVICE)
                .setContentIntent(pendingIntent)
                .build()
        }
    }

    override fun onBind(intent: Intent?): IBinder? = null

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        val title = intent?.getStringExtra(EXTRA_TITLE)?.ifBlank { lastTitle } ?: lastTitle
        val text = intent?.getStringExtra(EXTRA_TEXT)?.ifBlank { lastText } ?: lastText
        lastTitle = title
        lastText = text

        if (!hasBluetoothConnectPermission(applicationContext)) {
            Log.w(TAG, "Stopping foreground service: missing BLUETOOTH_CONNECT")
            running = false
            stopSelf()
            return START_NOT_STICKY
        }

        val nm = getSystemService(Context.NOTIFICATION_SERVICE) as NotificationManager
        ensureChannel(nm)
        val notif = buildNotification(applicationContext, title, text)

        try {
            val fgsType = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
                ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE
            } else {
                0
            }
            ServiceCompat.startForeground(this, NOTIF_ID, notif, fgsType)
            running = true
        } catch (e: Exception) {
            Log.e(TAG, "Failed to enter foreground (connectedDevice): ${e.message}")
            running = false
            stopSelf()
            return START_NOT_STICKY
        }

        // Ensure the persistent Dart BLE / notification / weather engine is running.
        HasioEngineHost.ensureStarted(applicationContext)
        return START_STICKY
    }

    override fun onTaskRemoved(rootIntent: Intent?) {
        // Keep running when the user swipes MainActivity away from Recents.
        super.onTaskRemoved(rootIntent)
    }

    override fun onDestroy() {
        running = false
        super.onDestroy()
    }
}
