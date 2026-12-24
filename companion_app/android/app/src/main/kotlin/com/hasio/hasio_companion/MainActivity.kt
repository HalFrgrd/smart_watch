package com.hasio.hasio_companion

import android.content.Context
import io.flutter.embedding.android.FlutterActivity
import io.flutter.embedding.engine.FlutterEngine

/**
 * UI entry Activity that attaches to the persistent cached [FlutterEngine] hosted by
 * [HasioEngineHost] / [HasioCompanionService], so swiping the app away from Recents
 * never tears down the watch BLE connection or notification bridge.
 */
class MainActivity : FlutterActivity() {
    override fun provideFlutterEngine(context: Context): FlutterEngine {
        return HasioEngineHost.ensureStarted(context.applicationContext)
    }

    override fun shouldDestroyEngineWithHost(): Boolean {
        return false
    }

    override fun onResume() {
        super.onResume()
        HasioCompanionService.startIfPermitted(applicationContext)
        HasioEngineHost.refreshMediaSessionsNow()
    }
}
