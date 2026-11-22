package com.hasio.hasio_companion

import android.app.Notification
import android.os.Handler
import android.os.Looper
import android.service.notification.NotificationListenerService
import android.service.notification.StatusBarNotification

class HasioNotificationService : NotificationListenerService() {
    companion object {
        private val mainHandler = Handler(Looper.getMainLooper())
        var onSystemNotification: ((Map<String, Any>) -> Unit)? = null
        var onSystemCallEnded: (() -> Unit)? = null
        private var lastKey: String = ""
        private var lastTs: Long = 0L

        fun emitPosted(payload: Map<String, Any>) {
            mainHandler.post {
                onSystemNotification?.invoke(payload)
            }
        }

        fun emitCallEnded() {
            mainHandler.post {
                onSystemCallEnded?.invoke()
            }
        }
    }

    override fun onNotificationPosted(sbn: StatusBarNotification?) {
        if (sbn == null) return
        val n = sbn.notification ?: return

        // Ignore group summary headers
        if ((n.flags and Notification.FLAG_GROUP_SUMMARY) != 0) return

        val category = n.category ?: ""
        val isCallOrAlarm = category == Notification.CATEGORY_CALL ||
                category == Notification.CATEGORY_ALARM

        // Ignore persistent ongoing background service banners unless it's an incoming call/alarm
        val isOngoing = (n.flags and Notification.FLAG_ONGOING_EVENT) != 0
        if (isOngoing && !isCallOrAlarm) return

        val extras = n.extras ?: return
        val rawTitle = extras.getCharSequence(Notification.EXTRA_TITLE)?.toString()?.trim() ?: ""
        val bigText = extras.getCharSequence(Notification.EXTRA_BIG_TEXT)?.toString()?.trim()
        val stdText = extras.getCharSequence(Notification.EXTRA_TEXT)?.toString()?.trim()
        val rawBody = (if (!bigText.isNullOrEmpty()) bigText else stdText) ?: ""

        if (rawTitle.isEmpty() && rawBody.isEmpty()) return

        val pkg = sbn.packageName ?: ""
        // Ignore Android system/Bluetooth/USB ongoing noise
        if (pkg == "android" || pkg == "com.android.systemui") return

        val sourceLabel = resolveSourceLabel(pkg, isCallOrAlarm)
        val dedupKey = "$pkg|$rawTitle|$rawBody"
        val now = System.currentTimeMillis()
        if (dedupKey == lastKey && (now - lastTs) < 1500L) return
        lastKey = dedupKey
        lastTs = now

        emitPosted(
            mapOf(
                "urgent" to isCallOrAlarm,
                "source" to sourceLabel,
                "title" to (if (rawTitle.isNotEmpty()) rawTitle else sourceLabel),
                "body" to (if (rawBody.isNotEmpty()) rawBody else rawTitle),
                "pkg" to pkg,
            )
        )
    }

    override fun onNotificationRemoved(sbn: StatusBarNotification?) {
        if (sbn == null) return
        val n = sbn.notification ?: return
        if (n.category == Notification.CATEGORY_CALL) {
            emitCallEnded()
        }
    }

    private fun resolveSourceLabel(pkg: String, isCall: Boolean): String {
        if (isCall) return "PHONE CALL"
        val lower = pkg.lowercase()
        return when {
            lower.contains("whatsapp") -> "WHATSAPP"
            lower.contains("messaging") || lower.contains("mms") || lower.contains("sms") -> "MESSAGES"
            lower.contains("telegram") -> "TELEGRAM"
            lower.contains("signal") -> "SIGNAL"
            lower.contains("gm") || lower.contains("mail") -> "EMAIL"
            lower.contains("calendar") -> "CALENDAR"
            lower.contains("Slack", ignoreCase = true) -> "SLACK"
            lower.contains("discord") -> "DISCORD"
            lower.contains("hasio_companion") -> "PHONE OS"
            else -> {
                try {
                    val ai = packageManager.getApplicationInfo(pkg, 0)
                    packageManager.getApplicationLabel(ai).toString().uppercase()
                } catch (_: Exception) {
                    pkg.substringAfterLast('.').uppercase()
                }
            }
        }
    }
}
