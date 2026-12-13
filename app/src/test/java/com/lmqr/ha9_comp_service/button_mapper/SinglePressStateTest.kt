package com.lmqr.ha9_comp_service.button_mapper

import org.junit.Assert.assertEquals
import org.junit.Test

class SinglePressStateTest {
    @Test
    fun aLockedPhoneTakesTheLockedActionWhetherTheScreenIsOnOrShowsTheAlwaysOnDisplay() {
        assertEquals(SinglePressState.LOCKED, singlePressState(isScreenOn = true, isLocked = true))
        assertEquals(SinglePressState.LOCKED, singlePressState(isScreenOn = false, isLocked = true))
    }

    @Test
    fun anUnlockedPhoneTakesTheActionOfItsScreen() {
        assertEquals(SinglePressState.UNLOCKED, singlePressState(isScreenOn = true, isLocked = false))
        assertEquals(SinglePressState.SCREEN_OFF, singlePressState(isScreenOn = false, isLocked = false))
    }
}
