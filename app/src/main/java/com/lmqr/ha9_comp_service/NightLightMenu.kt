package com.lmqr.ha9_comp_service

import SystemSettingsManager
import android.content.Context
import android.widget.SeekBar
import com.lmqr.ha9_comp_service.databinding.FloatingMenuLayoutBinding

fun FloatingMenuLayoutBinding.bindNightLight(context: Context) {
    warmthSeekbar.max = FRONT_LIGHT_WARMTH.max
    warmthSeekbar.setOnSeekBarChangeListener(object : SeekBar.OnSeekBarChangeListener {
        override fun onProgressChanged(seekBar: SeekBar, progress: Int, fromUser: Boolean) {
            if (fromUser)
                applyWarmth(context, progress)
        }

        override fun onStartTrackingTouch(seekBar: SeekBar) {
        }

        override fun onStopTrackingTouch(seekBar: SeekBar) {
        }
    })
    warmthSeekbar.bindSteps(warmthMinus, warmthPlus, FRONT_LIGHT_WARMTH::colder, FRONT_LIGHT_WARMTH::warmer) {
        applyWarmth(context, it)
    }
    showNightLight(context)
}

fun FloatingMenuLayoutBinding.showNightLight(context: Context) {
    warmthSeekbar.progress = FRONT_LIGHT_WARMTH.positionOf(
        SystemSettingsManager.isNightLightActivated(context),
        SystemSettingsManager.getNightLightTemperature(context),
    )
}

// The services.jar patch sends all light to the white LEDs while Night Light is off,
// so the left end of the warmth bar is Night Light switched off.
private fun applyWarmth(context: Context, position: Int) {
    val isActivated = FRONT_LIGHT_WARMTH.isActivatedAt(position)
    if (isActivated)
        SystemSettingsManager.setNightLightTemperature(context, FRONT_LIGHT_WARMTH.temperatureAt(position))
    if (isActivated != SystemSettingsManager.isNightLightActivated(context))
        SystemSettingsManager.setNightLightActivated(context, isActivated)
}
