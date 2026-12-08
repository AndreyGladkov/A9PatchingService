package com.lmqr.ha9_comp_service.offline

/**
 * When the offline strip shows its label: always while the phone is locked, on AOD and the lock screen, and for a
 * few seconds after it is unlocked or the mode changes. Each event that returns true asks for [onTimeout] later.
 */
class StripReveal(private var isLocked: Boolean) {
    var isExpanded = true
        private set

    fun onShown(): Boolean {
        isExpanded = true
        return !isLocked
    }

    fun onLocked() {
        isLocked = true
        isExpanded = true
    }

    fun onUnlocked(): Boolean {
        isLocked = false
        isExpanded = true
        return true
    }

    fun onTimeout() {
        if (!isLocked) isExpanded = false
    }
}
