package com.hasio.hasio_companion

import android.app.AlarmManager
import android.app.PendingIntent
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.os.PowerManager
import android.util.Log
import java.util.Calendar
import java.util.Locale

object HasioWeatherAlarmScheduler {
    private const val TAG = "HasioWeatherAlarm"
    const val ACTION_WEATHER_ALARM = "com.hasio.hasio_companion.ACTION_SCHEDULED_WEATHER"
    const val EXTRA_SLOT_KEY = "slot_key"
    const val EXTRA_SLOT_HOUR = "slot_hour"
    private const val REQUEST_CODE = 4206
    private const val WAKE_LOCK_TIMEOUT_MS = 45_000L

    // Local-time weather & rain radar auto-send slots: every 2 hours (00:00..22:00)
    private val SCHEDULED_HOURS = intArrayOf(0, 2, 4, 6, 8, 10, 12, 14, 16, 18, 20, 22)

    private val mainHandler = Handler(Looper.getMainLooper())
    private val lock = Any()
    private var wakeLock: PowerManager.WakeLock? = null

    @Volatile
    var onScheduledAlarmFired: ((slotKey: String, slotHour: Int) -> Unit)? = null

    data class NextSlot(
        val triggerAtMs: Long,
        val hour: Int,
        val slotKey: String,
    )

    fun computeNextSlot(nowMs: Long = System.currentTimeMillis()): NextSlot {
        val guardMs = nowMs + 5_000L
        val cal = Calendar.getInstance().apply { timeInMillis = nowMs }

        for (hour in SCHEDULED_HOURS) {
            val cand = (cal.clone() as Calendar).apply {
                set(Calendar.HOUR_OF_DAY, hour)
                set(Calendar.MINUTE, 0)
                set(Calendar.SECOND, 0)
                set(Calendar.MILLISECOND, 0)
            }
            if (cand.timeInMillis > guardMs) {
                return NextSlot(
                    triggerAtMs = cand.timeInMillis,
                    hour = hour,
                    slotKey = formatSlotKey(cand, hour),
                )
            }
        }

        // Next slot is tomorrow at 06:00 local time
        val tomorrow = (cal.clone() as Calendar).apply {
            add(Calendar.DAY_OF_YEAR, 1)
            set(Calendar.HOUR_OF_DAY, SCHEDULED_HOURS[0])
            set(Calendar.MINUTE, 0)
            set(Calendar.SECOND, 0)
            set(Calendar.MILLISECOND, 0)
        }
        return NextSlot(
            triggerAtMs = tomorrow.timeInMillis,
            hour = SCHEDULED_HOURS[0],
            slotKey = formatSlotKey(tomorrow, SCHEDULED_HOURS[0]),
        )
    }

    private fun formatSlotKey(cal: Calendar, hour: Int): String {
        val y = cal.get(Calendar.YEAR)
        val m = cal.get(Calendar.MONTH) + 1
        val d = cal.get(Calendar.DAY_OF_MONTH)
        return String.format(Locale.US, "%04d-%02d-%02d-%02d", y, m, d, hour)
    }

    fun scheduleNext(context: Context): Map<String, Any> {
        val appCtx = context.applicationContext
        val am = appCtx.getSystemService(Context.ALARM_SERVICE) as AlarmManager
        val next = computeNextSlot()

        val intent = Intent(appCtx, HasioWeatherAlarmReceiver::class.java).apply {
            action = ACTION_WEATHER_ALARM
            putExtra(EXTRA_SLOT_KEY, next.slotKey)
            putExtra(EXTRA_SLOT_HOUR, next.hour)
        }
        val flags = PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE
        val pi = PendingIntent.getBroadcast(appCtx, REQUEST_CODE, intent, flags)

        var exactUsed = false
        try {
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
                if (am.canScheduleExactAlarms()) {
                    am.setExactAndAllowWhileIdle(AlarmManager.RTC_WAKEUP, next.triggerAtMs, pi)
                    exactUsed = true
                } else {
                    am.setAndAllowWhileIdle(AlarmManager.RTC_WAKEUP, next.triggerAtMs, pi)
                }
            } else if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.M) {
                am.setExactAndAllowWhileIdle(AlarmManager.RTC_WAKEUP, next.triggerAtMs, pi)
                exactUsed = true
            } else {
                am.setExact(AlarmManager.RTC_WAKEUP, next.triggerAtMs, pi)
                exactUsed = true
            }
        } catch (se: SecurityException) {
            Log.w(TAG, "Exact alarm denied, falling back to setAndAllowWhileIdle: ${se.message}")
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.M) {
                am.setAndAllowWhileIdle(AlarmManager.RTC_WAKEUP, next.triggerAtMs, pi)
            } else {
                am.set(AlarmManager.RTC_WAKEUP, next.triggerAtMs, pi)
            }
            exactUsed = false
        }

        Log.i(TAG, "Scheduled next weather auto-send: ${next.slotKey} (exact=$exactUsed)")
        return hashMapOf(
            "nextTriggerMs" to next.triggerAtMs,
            "nextHour" to next.hour,
            "slotKey" to next.slotKey,
            "exact" to exactUsed,
        )
    }

    fun acquireWakeLock(context: Context) {
        synchronized(lock) {
            try {
                if (wakeLock?.isHeld == true) {
                    wakeLock?.release()
                }
                val pm = context.applicationContext.getSystemService(Context.POWER_SERVICE) as PowerManager
                val wl = pm.newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "hasio:weather_sched_push")
                wl.setReferenceCounted(false)
                wl.acquire(WAKE_LOCK_TIMEOUT_MS)
                wakeLock = wl
            } catch (e: Exception) {
                Log.w(TAG, "WakeLock acquire note: ${e.message}")
            }
        }
    }

    fun releaseWakeLock() {
        synchronized(lock) {
            try {
                if (wakeLock?.isHeld == true) {
                    wakeLock?.release()
                }
            } catch (_: Exception) {
            } finally {
                wakeLock = null
            }
        }
    }

    fun dispatchAlarmToFlutter(context: Context, slotKey: String, slotHour: Int) {
        val cb = onScheduledAlarmFired
        if (cb != null) {
            acquireWakeLock(context)
            mainHandler.post {
                val activeCb = onScheduledAlarmFired
                if (activeCb != null) {
                    activeCb.invoke(slotKey, slotHour)
                } else {
                    releaseWakeLock()
                }
            }
        } else {
            Log.i(TAG, "Alarm $slotKey fired while Flutter engine inactive; starting background service.")
            HasioCompanionService.startIfPermitted(context)
        }
    }
}

class HasioWeatherAlarmReceiver : BroadcastReceiver() {
    override fun onReceive(context: Context, intent: Intent?) {
        val action = intent?.action ?: return
        when (action) {
            HasioWeatherAlarmScheduler.ACTION_WEATHER_ALARM -> {
                // Immediately arm the next daily slot (06:00 -> 12:00 -> 18:00 -> tomorrow 06:00)
                HasioWeatherAlarmScheduler.scheduleNext(context)
                val nowCal = Calendar.getInstance()
                val fallbackHour = nowCal.get(Calendar.HOUR_OF_DAY)
                val slotHour = intent.getIntExtra(
                    HasioWeatherAlarmScheduler.EXTRA_SLOT_HOUR,
                    fallbackHour,
                )
                val slotKey = intent.getStringExtra(HasioWeatherAlarmScheduler.EXTRA_SLOT_KEY)
                    ?: String.format(
                        Locale.US,
                        "%04d-%02d-%02d-%02d",
                        nowCal.get(Calendar.YEAR),
                        nowCal.get(Calendar.MONTH) + 1,
                        nowCal.get(Calendar.DAY_OF_MONTH),
                        slotHour,
                    )
                HasioWeatherAlarmScheduler.dispatchAlarmToFlutter(context, slotKey, slotHour)
            }
            Intent.ACTION_BOOT_COMPLETED,
            Intent.ACTION_MY_PACKAGE_REPLACED -> {
                HasioWeatherAlarmScheduler.scheduleNext(context)
                HasioCompanionService.startIfPermitted(context)
            }
            Intent.ACTION_TIME_CHANGED,
            Intent.ACTION_TIMEZONE_CHANGED,
            AlarmManager.ACTION_SCHEDULE_EXACT_ALARM_PERMISSION_STATE_CHANGED -> {
                HasioWeatherAlarmScheduler.scheduleNext(context)
            }
        }
    }
}
