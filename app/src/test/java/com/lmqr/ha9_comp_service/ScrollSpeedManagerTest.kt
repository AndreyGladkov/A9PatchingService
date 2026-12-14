package com.lmqr.ha9_comp_service

import com.lmqr.ha9_comp_service.colors.FakeSharedPreferences
import com.lmqr.ha9_comp_service.command_runners.CommandRunner
import com.lmqr.ha9_comp_service.command_runners.Commands
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class ScrollSpeedManagerTest {
    private val reader = "org.koreader.launcher"
    private val browser = "org.mozilla.firefox"

    private class RecordingRunner : CommandRunner {
        val sent = mutableListOf<String>()
        override fun runCommands(cmds: Array<String>) {
            sent += cmds
        }
        override fun onDestroy() = Unit
    }

    private val runner = RecordingRunner()
    private val prefs = FakeSharedPreferences(scrollSpeedKey(browser) to true)
    private val manager = ScrollSpeedManager(prefs, runner)

    @Test
    fun `an app without its own choice follows the default`() {
        manager.onAppChange(reader)
        assertEquals(listOf(Commands.SCROLL_SPEED(false)), runner.sent)
        assertFalse(manager.isEnabled)
    }

    @Test
    fun `an app with its own choice turns scroll speed on when it opens`() {
        manager.onAppChange(reader)
        runner.sent.clear()

        manager.onAppChange(browser)

        assertEquals(listOf(Commands.SCROLL_SPEED(true)), runner.sent)
    }

    @Test
    fun `switching between apps with the same choice sends nothing`() {
        manager.onAppChange(reader)
        runner.sent.clear()

        manager.onAppChange("org.other.app")

        assertEquals(emptyList<String>(), runner.sent)
    }

    @Test
    fun `toggling changes only the current app`() {
        manager.onAppChange(reader)
        runner.sent.clear()

        assertTrue(manager.toggle())

        assertEquals(listOf(Commands.SCROLL_SPEED(true)), runner.sent)
        assertTrue(prefs.scrollSpeedFor(reader))
        assertFalse(prefs.scrollSpeedFor("org.other.app"))
    }

    @Test
    fun `an app can turn scroll speed off while the default is on`() {
        prefs.edit().putBoolean(SCROLL_SPEED_BOOST, true).apply()
        manager.onAppChange(reader)

        assertFalse(manager.toggle())

        assertFalse(prefs.scrollSpeedFor(reader))
        assertTrue(prefs.scrollSpeedFor("org.other.app"))
    }

    @Test
    fun `changing the default reaches the current app that follows it`() {
        manager.onAppChange(reader)
        runner.sent.clear()

        prefs.edit().putBoolean(SCROLL_SPEED_BOOST, true).apply()
        manager.apply()

        assertEquals(listOf(Commands.SCROLL_SPEED(true)), runner.sent)
    }

    @Test
    fun `settings carry the timings and how to clean the scrolled area`() {
        manager.applySettings()
        assertEquals(
            listOf(Commands.SCROLL_SPEED_SETTLE(150), Commands.SCROLL_SPEED_MAX_AFTER_LIFT(800), Commands.SCROLL_CLEAN(false, softly = false)),
            runner.sent,
        )
        runner.sent.clear()

        prefs.edit().putBoolean(SCROLL_CLEAN_AREA, true).apply()
        manager.applySettings()

        assertEquals(Commands.SCROLL_CLEAN(true, softly = false), runner.sent.last())

        prefs.edit().putBoolean(SCROLL_CLEAN_SOFTLY, true).apply()
        manager.applySettings()

        assertEquals(Commands.SCROLL_CLEAN(true, softly = true), runner.sent.last())
    }
}
