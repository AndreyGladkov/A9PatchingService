package com.lmqr.ha9_comp_service

import android.content.SharedPreferences
import android.graphics.Typeface
import com.lmqr.ha9_comp_service.command_runners.CommandRunner
import com.lmqr.ha9_comp_service.command_runners.Commands
import com.lmqr.ha9_comp_service.databinding.FloatingMenuLayoutBinding

const val SCROLL_SPEED_BOOST = "scroll_speed_boost"
const val SCROLL_SPEED_SETTLE = "scroll_speed_settle"
const val SCROLL_SPEED_MAX_AFTER_LIFT = "scroll_speed_max_after_lift"
const val SCROLL_CLEAN_AREA = "scroll_clean_area"
const val SCROLL_CLEAN_SOFTLY = "scroll_clean_softly"

class ScrollSpeedManager(
    private val sharedPreferences: SharedPreferences,
    private val commandRunner: CommandRunner,
) {
    private var currentPackage = ""
    private var applied: Boolean? = null

    val isEnabled
        get() = sharedPreferences.scrollSpeedFor(currentPackage)

    fun onAppChange(packageName: String) {
        if (packageName != currentPackage) {
            currentPackage = packageName
            apply()
        }
    }

    fun toggle(): Boolean {
        val enabled = !isEnabled
        sharedPreferences.edit().putBoolean(scrollSpeedKey(currentPackage), enabled).apply()
        apply()
        return enabled
    }

    fun apply() {
        val enabled = isEnabled
        if (enabled != applied) {
            commandRunner.runCommands(arrayOf(Commands.SCROLL_SPEED(enabled)))
            applied = enabled
        }
    }

    fun applySettings() = sharedPreferences.run {
        commandRunner.runCommands(
            arrayOf(
                Commands.SCROLL_SPEED_SETTLE(getString(SCROLL_SPEED_SETTLE, null)?.toIntOrNull() ?: 150),
                Commands.SCROLL_SPEED_MAX_AFTER_LIFT(getString(SCROLL_SPEED_MAX_AFTER_LIFT, null)?.toIntOrNull() ?: 800),
                Commands.SCROLL_CLEAN(getBoolean(SCROLL_CLEAN_AREA, false), getBoolean(SCROLL_CLEAN_SOFTLY, false)),
            )
        )
    }
}

fun scrollSpeedKey(packageName: String) = "$SCROLL_SPEED_BOOST:package:$packageName"

fun SharedPreferences.scrollSpeedFor(packageName: String) =
    getBoolean(scrollSpeedKey(packageName), getBoolean(SCROLL_SPEED_BOOST, false))

fun FloatingMenuLayoutBinding.bindScrollSpeed(manager: ScrollSpeedManager) {
    scrollSpeedToggle.setOnClickListener {
        manager.toggle()
        showScrollSpeed(manager)
    }
    showScrollSpeed(manager)
}

fun FloatingMenuLayoutBinding?.showScrollSpeed(manager: ScrollSpeedManager) = this?.run {
    val enabled = manager.isEnabled
    scrollSpeedToggle.setText(if (enabled) R.string.scroll_speed_on else R.string.scroll_speed_off)
    scrollSpeedToggle.setTypeface(null, if (enabled) Typeface.BOLD else Typeface.NORMAL)
}
