package com.lmqr.ha9_comp_service.button_mapper

import android.content.Context
import androidx.preference.PreferenceManager
import com.lmqr.ha9_comp_service.command_runners.CommandRunner

class ButtonActionManager(commandRunner: CommandRunner, context: Context) {
    private val buttonCommands = mapOf(
        "clear" to ClearScreenButtonAction(commandRunner),
        "next_track" to NextTrackButtonAction(),
        "toggle_music" to TogglePauseButtonAction(),
        "back" to BackButtonAction(),
        "home" to HomeButtonAction(),
        "recents" to RecentsButtonAction(),
        "open_menu" to ToggleMenuButtonAction(),
        "toggle_night_light" to ToggleNightLightAction(),
        "toggle_backlight" to ToggleBacklightAction(),
        "offline" to ToggleOfflineAction(),
        "flashlight" to ToggleFlashlightAction(context),
        "reset_touch" to ResetTouchButtonAction(commandRunner),
    ).withDefault { DummyButtonAction() }

    fun executeLongPress(context: Context){
        buttonCommands[PreferenceManager.getDefaultSharedPreferences(context).getString("long_press_eink_action", "offline")]?.execute(context)
    }

    fun executeDoublePress(context: Context){
        buttonCommands[PreferenceManager.getDefaultSharedPreferences(context).getString("double_press_eink_action", "open_menu")]?.execute(context)
    }

    fun executeSinglePress(context: Context){
        buttonCommands[PreferenceManager.getDefaultSharedPreferences(context).getString("single_press_eink_action", "clear")]?.execute(context)
    }

    fun executeLongPressScreenOff(context: Context){
        buttonCommands[PreferenceManager.getDefaultSharedPreferences(context).getString("long_press_eink_action_screen_off", "dummy")]?.execute(context)
    }

    fun executeDoublePressScreenOff(context: Context){
        buttonCommands[PreferenceManager.getDefaultSharedPreferences(context).getString("double_press_eink_action_screen_off", "flashlight")]?.execute(context)
    }

    fun executeSinglePressLocked(context: Context){
        buttonCommands[PreferenceManager.getDefaultSharedPreferences(context).getString("single_press_eink_action_locked", "reset_touch")]?.execute(context)
    }

    fun executeSinglePressScreenOff(context: Context){
        buttonCommands[PreferenceManager.getDefaultSharedPreferences(context).getString("single_press_eink_action_screen_off", "dummy")]?.execute(context)
    }
}

enum class SinglePressState { UNLOCKED, LOCKED, SCREEN_OFF }

/** Locked wins over screen off: on the always-on display the phone is both, and a single press resets the touchscreen there. */
fun singlePressState(isScreenOn: Boolean, isLocked: Boolean): SinglePressState = when {
    isLocked -> SinglePressState.LOCKED
    isScreenOn -> SinglePressState.UNLOCKED
    else -> SinglePressState.SCREEN_OFF
}
