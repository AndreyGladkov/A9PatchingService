package com.lmqr.ha9_comp_service

data class ColorTemperatureRange(val coldest: Int, val warmest: Int) {
    val warmthSteps get() = coldest - warmest

    fun warmthOf(temperature: Int) = coldest - temperature.coerceIn(warmest, coldest)

    fun temperatureOf(warmth: Int) = coldest - warmth.coerceIn(0, warmthSteps)
}

// patch_system_img.py splits the front light between the white and yellow LEDs linearly over
// 2596..4082 K (the AOSP Night Light bounds); outside it one channel would go negative.
val FRONT_LIGHT_TEMPERATURES = ColorTemperatureRange(coldest = 4082, warmest = 2596)

class WarmthSlider(private val range: ColorTemperatureRange, private val step: Int) {
    val max get() = range.warmthSteps + 1

    fun positionOf(isActivated: Boolean, temperature: Int) =
        if (isActivated) range.warmthOf(temperature) + 1 else OFF

    fun isActivatedAt(position: Int) = position > OFF

    fun temperatureAt(position: Int) = range.temperatureOf(position - 1)

    fun warmer(position: Int) = if (position == OFF) OFF + 1 else minOf(position + step, max)

    fun colder(position: Int) = if (position <= OFF + 1) OFF else maxOf(position - step, OFF + 1)

    companion object {
        const val OFF = 0
    }
}

val FRONT_LIGHT_WARMTH = WarmthSlider(FRONT_LIGHT_TEMPERATURES, step = 50)
