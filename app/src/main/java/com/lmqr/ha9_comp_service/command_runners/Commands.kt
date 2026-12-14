package com.lmqr.ha9_comp_service.command_runners

object Commands {
    fun BLACK_THRESHOLD(v: Int) = "stb${v}"
    fun WHITE_THRESHOLD(v: Int) = "stw${v}"
    fun CONTRAST(v: Int) = "sco${v}"
    fun SCROLL_SPEED(enabled: Boolean) = if (enabled) "tsc1" else "tsc0"
    fun SCROLL_SPEED_SETTLE(ms: Int) = "tsd${ms}"
    fun SCROLL_SPEED_MAX_AFTER_LIFT(ms: Int) = "tsm${ms}"
    fun SCROLL_CLEAN(enabled: Boolean, softly: Boolean) = when {
        !enabled -> "trc0"
        softly -> "trc4"
        else -> "trc3"
    }
    fun CLEAN_RECT(x: Int, y: Int, width: Int, height: Int) = "rcl $x $y $width $height"

    const val FORCE_CLEAR = "r"
    const val RESET_TOUCH = "tchr"
    const val COMMIT_BITMAP = "cm"
    const val SPEED_CLEAR = "c"
    const val SPEED_BALANCED = "b"
    const val SPEED_SMOOTH = "s"
    const val SPEED_FAST = "p"
}