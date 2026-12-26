package com.lmqr.ha9_comp_service

import com.lmqr.ha9_comp_service.command_runners.CommandRunner
import com.lmqr.ha9_comp_service.command_runners.Commands

// ShutdownThread asks SystemUI for its shutdown screen before it sends ACTION_SHUTDOWN, but the
// dialog is drawn asynchronously; the panel keeps the last frame once power is gone, so that frame
// has to be the shutdown screen, fully refreshed, before the broadcast is let go.
const val SHUTDOWN_SCREEN_DRAWN_MS = 1000L
// eink_daemon runs the refresh after the socket write returns, so the power must stay on a while
// longer; ShutdownThread waits up to 10 s for ACTION_SHUTDOWN receivers.
const val SHUTDOWN_CLEAR_SETTLE_MS = 1200L

class ShutdownClear(
    private val commandRunner: CommandRunner,
    private val schedule: (delayMs: Long, action: () -> Unit) -> Unit,
) {
    fun onShutdown(release: () -> Unit) {
        schedule(SHUTDOWN_SCREEN_DRAWN_MS) {
            commandRunner.runCommands(arrayOf(Commands.FORCE_CLEAR))
            schedule(SHUTDOWN_CLEAR_SETTLE_MS, release)
        }
    }
}
