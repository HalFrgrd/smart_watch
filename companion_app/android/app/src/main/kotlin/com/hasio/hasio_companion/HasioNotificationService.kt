package com.hasio.hasio_companion

import android.app.Notification
import android.os.Handler
import android.os.Looper
import android.service.notification.NotificationListenerService
import android.service.notification.StatusBarNotification
import java.nio.charset.StandardCharsets
import java.security.MessageDigest
import java.util.concurrent.ConcurrentHashMap

/**
 * PRIVACY INVARIANT (FOR FUTURE AGENTS):
 * Treat all phone notification titles, senders, and message bodies as sensitive user data.
 * Never store plaintext notification content in long-lived static state or write it to logs;
 * always hash "$pkg|$rawTitle|$rawBody" with SHA-256 for deduplication.
 */
class HasioNotificationService : NotificationListenerService() {
    companion object {
        private val mainHandler = Handler(Looper.getMainLooper())
        var onSystemNotification: ((Map<String, Any>) -> Unit)? = null
        var onSystemCallEnded: (() -> Unit)? = null
        var onMediaNotificationUpdated: (() -> Unit)? = null

        // Maps active Android status-bar notification key (sbn.key) -> SHA-256("$pkg|$rawTitle|$rawBody")
        // so grouped notification refreshes (Telegram, WhatsApp, Slack) never re-emit already-visible messages.
        private val activeHashesBySbnKey = ConcurrentHashMap<String, String>()

        // Short cooldown map (SHA-256 -> timestamp ms) in case an app briefly cancels and re-posts
        // an existing child notification while rebuilding a notification group.
        private val recentEmittedAtByHash = ConcurrentHashMap<String, Long>()

        private fun sha256Hex(input: String): String {
            val digest = MessageDigest.getInstance("SHA-256")
                .digest(input.toByteArray(StandardCharsets.UTF_8))
            val sb = StringBuilder(digest.size * 2)
            for (b in digest) {
                sb.append(String.format("%02x", b))
            }
            return sb.toString()
        }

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

        fun emitMediaUpdated() {
            mainHandler.post {
                onMediaNotificationUpdated?.invoke()
            }
        }
    }

    override fun onListenerConnected() {
        super.onListenerConnected()
        seedActiveNotificationHashes()
        HasioCompanionService.startIfPermitted(applicationContext)
        emitMediaUpdated()
    }

    private fun seedActiveNotificationHashes() {
        try {
            val current = activeNotifications ?: return
            for (sbn in current) {
                val n = sbn.notification ?: continue
                if ((n.flags and Notification.FLAG_GROUP_SUMMARY) != 0) continue
                val extras = n.extras ?: continue
                val rawTitle = extras.getCharSequence(Notification.EXTRA_TITLE)?.toString()?.trim() ?: ""
                val bigText = extras.getCharSequence(Notification.EXTRA_BIG_TEXT)?.toString()?.trim()
                val stdText = extras.getCharSequence(Notification.EXTRA_TEXT)?.toString()?.trim()
                val rawBody = (if (!bigText.isNullOrEmpty()) bigText else stdText) ?: ""
                if (rawTitle.isEmpty() && rawBody.isEmpty()) continue
                val pkg = sbn.packageName ?: ""
                val sbnKey = sbn.key ?: continue
                activeHashesBySbnKey[sbnKey] = sha256Hex("$pkg|$rawTitle|$rawBody")
            }
        } catch (_: Exception) {
        }
    }

    override fun onNotificationPosted(sbn: StatusBarNotification?) {
        if (sbn == null) return
        val n = sbn.notification ?: return
        val extras = n.extras

        // If this is a media transport notification, trigger media session refresh
        if (extras != null && extras.containsKey(Notification.EXTRA_MEDIA_SESSION)) {
            emitMediaUpdated()
            return
        }

        // Ignore group summary headers
        if ((n.flags and Notification.FLAG_GROUP_SUMMARY) != 0) return

        val category = n.category ?: ""
        val isCallOrAlarm = category == Notification.CATEGORY_CALL ||
                category == Notification.CATEGORY_ALARM

        // Ignore persistent ongoing background service banners unless it's an incoming call/alarm
        val isOngoing = (n.flags and Notification.FLAG_ONGOING_EVENT) != 0
        if (isOngoing && !isCallOrAlarm) return

        if (extras == null) return
        val rawTitle = extras.getCharSequence(Notification.EXTRA_TITLE)?.toString()?.trim() ?: ""
        val bigText = extras.getCharSequence(Notification.EXTRA_BIG_TEXT)?.toString()?.trim()
        val stdText = extras.getCharSequence(Notification.EXTRA_TEXT)?.toString()?.trim()
        val rawBody = (if (!bigText.isNullOrEmpty()) bigText else stdText) ?: ""

        if (rawTitle.isEmpty() && rawBody.isEmpty()) return

        val pkg = sbn.packageName ?: ""
        // Ignore our own persistent foreground service notification
        if (pkg == packageName && sbn.id == HasioCompanionService.NOTIF_ID) return
        // Ignore Android system/Bluetooth/USB ongoing noise
        if (pkg == "android" || pkg == "com.android.systemui") return

        val sbnKey = sbn.key ?: "$pkg|$rawTitle"
        val contentHash = sha256Hex("$pkg|$rawTitle|$rawBody")
        val now = System.currentTimeMillis()

        // 1. Suppress if this exact notification content is already visible in the Android shade
        //    (e.g. Telegram/WhatsApp re-posting all active child chats when one chat receives a message).
        val prevSlotHash = activeHashesBySbnKey[sbnKey]
        val alreadyActiveInShade = (prevSlotHash == contentHash) ||
                activeHashesBySbnKey.containsValue(contentHash)
        activeHashesBySbnKey[sbnKey] = contentHash
        if (alreadyActiveInShade && !isCallOrAlarm) {
            return
        }

        // 2. Suppress if this exact content hash was emitted within the last 15s (e.g. if an app
        //    briefly cancelled and re-created the notification slot while rebuilding a group).
        recentEmittedAtByHash.entries.removeIf { (now - it.value) > 60_000L }
        val lastEmittedAt = recentEmittedAtByHash[contentHash]
        if (lastEmittedAt != null && (now - lastEmittedAt) < 15_000L && !isCallOrAlarm) {
            return
        }
        recentEmittedAtByHash[contentHash] = now

        val sourceLabel = resolveSourceLabel(pkg, isCallOrAlarm)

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
        sbn.key?.let { key ->
            val removedHash = activeHashesBySbnKey.remove(key)
            if (removedHash != null) {
                recentEmittedAtByHash.remove(removedHash)
            }
        }
        val n = sbn.notification ?: return
        if (n.category == Notification.CATEGORY_CALL) {
            emitCallEnded()
        }
    }

    private fun resolveSourceLabel(pkg: String, isCall: Boolean): String {
        if (isCall) return "Phone Call"
        val lower = pkg.lowercase()
        return when {
            lower.contains("whatsapp") -> "WhatsApp"
            lower.contains("messaging") || lower.contains("mms") || lower.contains("sms") -> "Messages"
            lower.contains("telegram") -> "Telegram"
            lower.contains("signal") -> "Signal"
            lower.contains("gm") || lower.contains("mail") -> "Email"
            lower.contains("calendar") -> "Calendar"
            lower.contains("Slack", ignoreCase = true) -> "Slack"
            lower.contains("discord") -> "Discord"
            lower.contains("hasio_companion") -> "Phone OS"
            else -> {
                try {
                    val ai = packageManager.getApplicationInfo(pkg, 0)
                    packageManager.getApplicationLabel(ai).toString()
                } catch (_: Exception) {
                    pkg.substringAfterLast('.')
                }
            }
        }
    }
}
