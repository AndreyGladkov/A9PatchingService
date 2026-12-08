package com.lmqr.ha9_comp_service

import com.lmqr.ha9_comp_service.offline.StripReveal
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class StripRevealTest {
    @Test
    fun aModeTurnedOnWhileUnlockedShowsItsLabelForAWhile() {
        val reveal = StripReveal(isLocked = false)
        assertTrue(reveal.onShown())
        assertTrue(reveal.isExpanded)
        reveal.onTimeout()
        assertFalse(reveal.isExpanded)
    }

    @Test
    fun theLabelStaysOnTheLockScreenAndOnAod() {
        val reveal = StripReveal(isLocked = true)
        assertFalse(reveal.onShown())
        reveal.onTimeout()
        assertTrue(reveal.isExpanded)
    }

    @Test
    fun lockingBringsTheLabelBackAndUnlockingHidesItAgainAfterAWhile() {
        val reveal = StripReveal(isLocked = false)
        reveal.onShown()
        reveal.onTimeout()
        reveal.onLocked()
        assertTrue(reveal.isExpanded)
        assertTrue(reveal.onUnlocked())
        assertTrue(reveal.isExpanded)
        reveal.onTimeout()
        assertFalse(reveal.isExpanded)
    }

    @Test
    fun aTimeoutThatArrivesAfterLockingLeavesTheLabel() {
        val reveal = StripReveal(isLocked = false)
        reveal.onShown()
        reveal.onLocked()
        reveal.onTimeout()
        assertTrue(reveal.isExpanded)
    }
}
