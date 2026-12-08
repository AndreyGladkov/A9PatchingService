package com.lmqr.ha9_comp_service

import android.annotation.SuppressLint
import android.view.MotionEvent
import android.view.View
import android.widget.SeekBar

private const val REPEAT_MS = 150L

fun SeekBar.bindSteps(
    minus: View,
    plus: View,
    down: (Int) -> Int,
    up: (Int) -> Int,
    onStep: (Int) -> Unit,
) {
    fun step(next: (Int) -> Int) {
        val position = next(progress).coerceIn(min, max)
        if (position == progress)
            return
        progress = position
        onStep(position)
    }
    minus.repeatWhileHeld { step(down) }
    plus.repeatWhileHeld { step(up) }
}

@SuppressLint("ClickableViewAccessibility")
private fun View.repeatWhileHeld(action: () -> Unit) {
    val repeat = object : Runnable {
        override fun run() {
            action()
            postDelayed(this, REPEAT_MS)
        }
    }
    setOnClickListener { action() }
    setOnLongClickListener {
        post(repeat)
        true
    }
    setOnTouchListener { _, event ->
        if (event.actionMasked == MotionEvent.ACTION_UP || event.actionMasked == MotionEvent.ACTION_CANCEL)
            removeCallbacks(repeat)
        false
    }
}
