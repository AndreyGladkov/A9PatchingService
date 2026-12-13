package com.lmqr.ha9_comp_service.button_mapper

import android.content.Context
import android.os.VibrationEffect
import android.os.Vibrator
import com.lmqr.ha9_comp_service.command_runners.CommandRunner
import com.lmqr.ha9_comp_service.command_runners.Commands

private const val RESET_VIBRATION_MS = 40L

/** A frozen touchscreen gives no other sign that the press was taken, so the reset is felt as a short buzz. */
class ResetTouchButtonAction(private val commandRunner: CommandRunner) : ButtonAction {
    override fun execute(context: Context) {
        commandRunner.runCommands(arrayOf(Commands.RESET_TOUCH))
        context.getSystemService(Vibrator::class.java)
            ?.vibrate(VibrationEffect.createOneShot(RESET_VIBRATION_MS, VibrationEffect.DEFAULT_AMPLITUDE))
    }
}
