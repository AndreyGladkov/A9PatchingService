package com.lmqr.ha9_comp_service.offline

import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.content.pm.PackageManager

/**
 * InkLine OS Settings, a privileged app of the InkLine OS image, owns the offline mode and switches the network;
 * the E-Ink button only asks it to toggle, and the strip follows the state it announces. Both directions
 * are guarded by its CONTROL permission, which the image grants to this app.
 */
class InkLineOffline(private val context: Context) {
    private var receiver: BroadcastReceiver? = null

    val isInstalled: Boolean get() = isInstalled(context)

    fun toggle() = context.sendBroadcast(Intent(ACTION_TOGGLE).setPackage(PACKAGE))

    fun listen(onState: (OfflineStrip.Kind?) -> Unit) {
        receiver = object : BroadcastReceiver() {
            override fun onReceive(context: Context, intent: Intent) = onState(
                when {
                    !intent.getBooleanExtra(EXTRA_ON, false) -> null
                    intent.getBooleanExtra(EXTRA_PARTIAL, false) -> OfflineStrip.Kind.PARTIAL
                    else -> OfflineStrip.Kind.FULL
                },
            )
        }.also { context.registerReceiver(it, IntentFilter(ACTION_STATE), PERMISSION_CONTROL, null) }
        if (isInstalled) context.sendBroadcast(Intent(ACTION_REQUEST_STATE).setPackage(PACKAGE))
    }

    fun stop() {
        receiver?.let(context::unregisterReceiver)
        receiver = null
    }

    companion object {
        private const val PACKAGE = "io.github.andreygladkov.inklineos.settings"
        private const val PERMISSION_CONTROL = "$PACKAGE.permission.CONTROL"
        private const val ACTION_TOGGLE = "$PACKAGE.action.TOGGLE_OFFLINE"
        private const val ACTION_REQUEST_STATE = "$PACKAGE.action.REQUEST_OFFLINE_STATE"
        private const val ACTION_STATE = "$PACKAGE.action.OFFLINE_STATE"
        private const val EXTRA_ON = "on"
        private const val EXTRA_PARTIAL = "partial"

        fun isInstalled(context: Context): Boolean = try {
            context.packageManager.getPackageInfo(PACKAGE, 0)
            true
        } catch (_: PackageManager.NameNotFoundException) {
            false
        }
    }
}
