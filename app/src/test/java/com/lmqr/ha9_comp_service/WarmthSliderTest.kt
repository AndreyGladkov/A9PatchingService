package com.lmqr.ha9_comp_service

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class WarmthSliderTest {
    private val slider = WarmthSlider(ColorTemperatureRange(coldest = 4082, warmest = 2596), step = 50)

    @Test
    fun theLeftEndIsNightLightOff() {
        assertEquals(WarmthSlider.OFF, slider.positionOf(isActivated = false, temperature = 2850))
        assertFalse(slider.isActivatedAt(WarmthSlider.OFF))
    }

    @Test
    fun nextToTheLeftEndIsTheColdestTemperatureAndTheRightEndTheWarmest() {
        assertTrue(slider.isActivatedAt(1))
        assertEquals(4082, slider.temperatureAt(1))
        assertEquals(2596, slider.temperatureAt(slider.max))
    }

    @Test
    fun anActivatedTemperatureRoundTripsThroughItsPosition() {
        assertEquals(2850, slider.temperatureAt(slider.positionOf(isActivated = true, temperature = 2850)))
    }

    @Test
    fun warmerFromOffTurnsOnAtTheColdestThenStepsUpToTheWarmest() {
        assertEquals(1, slider.warmer(WarmthSlider.OFF))
        assertEquals(51, slider.warmer(1))
        assertEquals(slider.max, slider.warmer(slider.max - 10))
        assertEquals(slider.max, slider.warmer(slider.max))
    }

    @Test
    fun colderStopsAtTheColdestBeforeTurningOff() {
        assertEquals(1, slider.colder(30))
        assertEquals(WarmthSlider.OFF, slider.colder(1))
        assertEquals(WarmthSlider.OFF, slider.colder(WarmthSlider.OFF))
        assertEquals(101, slider.colder(151))
    }
}
