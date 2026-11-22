package com.hasio.hasio_companion

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.content.Context
import android.content.Intent
import android.os.Build
import android.provider.Settings
import androidx.core.app.NotificationCompat
import io.flutter.embedding.android.FlutterActivity
import io.flutter.embedding.engine.FlutterEngine
import io.flutter.plugin.common.MethodChannel

class MainActivity : FlutterActivity() {
    private val channelName = "com.hasio.hasio_companion/notifications"
    private val testChannelId = "hasio_test_alerts"
    private var methodChannel: MethodChannel? = null
    private var testNotifId = 1001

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

        mc.setMethodCallHandler { call, result ->
            when (call.method) {
                "isListenerEnabled" -> {
                    result.success(isNotificationListenerEnabled())
                }
                "openListenerSettings" -> {
                    startActivity(Intent(Settings.ACTION_NOTIFICATION_LISTENER_SETTINGS))
                    result.success(true)
                }
                "postSystemTestNotification" -> {
                    val urgent = call.argument<Boolean>("urgent") ?: false
                    val title = call.argument<String>("title") ?: "System Test Alert"
                    val body = call.argument<String>("body")
                        ?: "This is a real Android OS notification intercepted and sent to SW-rev13."
                    postSystemNotification(urgent, title, body)
                    result.success(true)
                }
                else -> result.notImplemented()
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
