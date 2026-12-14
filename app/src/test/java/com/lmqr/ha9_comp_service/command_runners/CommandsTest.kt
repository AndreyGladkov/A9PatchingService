package com.lmqr.ha9_comp_service.command_runners

import org.junit.Assert.assertEquals
import org.junit.Test

class CommandsTest {
    @Test
    fun scrollSpeedCommandsMatchTheDaemonProtocol() {
        assertEquals("tsc1", Commands.SCROLL_SPEED(true))
        assertEquals("tsc0", Commands.SCROLL_SPEED(false))
        assertEquals("tsd300", Commands.SCROLL_SPEED_SETTLE(300))
        assertEquals("tsm800", Commands.SCROLL_SPEED_MAX_AFTER_LIFT(800))
        assertEquals("trc3", Commands.SCROLL_CLEAN(true, softly = false))
        assertEquals("trc4", Commands.SCROLL_CLEAN(true, softly = true))
        assertEquals("trc0", Commands.SCROLL_CLEAN(false, softly = true))
    }

    @Test
    fun theTouchResetMatchesTheDaemonProtocol() {
        assertEquals("tchr", Commands.RESET_TOUCH)
    }

    @Test
    fun theRectCleanMatchesTheDaemonProtocol() {
        assertEquals("rcl 0 1448 824 200", Commands.CLEAN_RECT(0, 1448, 824, 200))
    }
}
