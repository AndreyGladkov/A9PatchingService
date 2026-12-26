package com.lmqr.ha9_comp_service

import com.lmqr.ha9_comp_service.command_runners.CommandRunner
import com.lmqr.ha9_comp_service.command_runners.Commands
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class ShutdownClearTest {
    private class RecordingRunner : CommandRunner {
        val sent = mutableListOf<String>()
        override fun runCommands(cmds: Array<String>) {
            sent += cmds
        }
        override fun onDestroy() = Unit
    }

    private class ManualClock {
        var now = 0L
        private val pending = mutableListOf<Pair<Long, () -> Unit>>()

        fun schedule(delayMs: Long, action: () -> Unit) {
            pending += now + delayMs to action
        }

        fun advanceTo(time: Long) {
            while (true) {
                val next = pending.filter { it.first <= time }.minByOrNull { it.first } ?: break
                pending.remove(next)
                now = next.first
                next.second()
            }
            now = time
        }
    }

    private val runner = RecordingRunner()
    private val clock = ManualClock()
    private val shutdownClear = ShutdownClear(runner, clock::schedule)

    @Test
    fun `nothing is refreshed before the shutdown screen is drawn`() {
        shutdownClear.onShutdown {}
        clock.advanceTo(SHUTDOWN_SCREEN_DRAWN_MS - 1)
        assertEquals(emptyList<String>(), runner.sent)
    }

    @Test
    fun `the shutdown screen gets one full refresh`() {
        shutdownClear.onShutdown {}
        clock.advanceTo(SHUTDOWN_SCREEN_DRAWN_MS)
        assertEquals(listOf(Commands.FORCE_CLEAR), runner.sent)
    }

    @Test
    fun `shutdown goes on only after the refresh has settled`() {
        var released = false
        shutdownClear.onShutdown { released = true }
        clock.advanceTo(SHUTDOWN_SCREEN_DRAWN_MS + SHUTDOWN_CLEAR_SETTLE_MS - 1)
        assertFalse(released)
        clock.advanceTo(SHUTDOWN_SCREEN_DRAWN_MS + SHUTDOWN_CLEAR_SETTLE_MS)
        assertTrue(released)
    }
}
