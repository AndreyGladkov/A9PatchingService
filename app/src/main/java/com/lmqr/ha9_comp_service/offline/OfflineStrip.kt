package com.lmqr.ha9_comp_service.offline

import android.annotation.SuppressLint
import android.app.KeyguardManager
import android.content.Context
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.PixelFormat
import android.graphics.Point
import android.graphics.Rect
import android.graphics.Typeface
import android.hardware.display.DisplayManager
import android.os.Handler
import android.os.Looper
import android.util.TypedValue
import android.view.Display
import android.view.Gravity
import android.view.Surface
import android.view.View
import android.view.WindowManager

/* Where the E-Ink button sits on the left side of the A9, as a fraction of the panel height. */
private const val BUTTON_TOP_FRACTION = 0.3125f
private const val BUTTON_HEIGHT_FRACTION = 0.10f
private const val PADDING_DP = 3f
private const val TEXT_SP = 9f
private const val BORDER_DP = 1.5f
private const val COLLAPSE_AFTER_MS = 5_000L
private const val LINE_DP = 4f
private const val DASH_DP = 6f

enum class StripLook { LABELLED, SOLID_LINE, DASHED_LINE }

fun stripLook(kind: OfflineStrip.Kind, expanded: Boolean): StripLook = when {
    expanded -> StripLook.LABELLED
    kind == OfflineStrip.Kind.FULL -> StripLook.SOLID_LINE
    else -> StripLook.DASHED_LINE
}

data class StripPlace(val x: Int, val y: Int, val width: Int, val height: Int)

/**
 * The strip next to the E-Ink button, in the coordinates of the screen as the display is turned by [rotation].
 * [panelWidth] and [panelHeight] are the panel's own, upright.
 */
fun stripPlace(rotation: Int, panelWidth: Int, panelHeight: Int, thickness: Int): StripPlace {
    val top = (panelHeight * BUTTON_TOP_FRACTION).toInt()
    val length = (panelHeight * BUTTON_HEIGHT_FRACTION).toInt()
    return when (rotation) {
        Surface.ROTATION_90 -> StripPlace(top, panelWidth - thickness, length, thickness)
        Surface.ROTATION_180 -> StripPlace(panelWidth - thickness, panelHeight - top - length, thickness, length)
        Surface.ROTATION_270 -> StripPlace(panelHeight - top - length, 0, length, thickness)
        else -> StripPlace(0, top, thickness, length)
    }
}

/**
 * Strip at the left edge next to the E-Ink button while the mode is on: black with OFFLINE in white
 * when the network is off, white with a black border and PARTIAL when only drifting apps are cut off.
 * Once unlocked the label goes after a few seconds and the strip narrows to a line that stays off the content:
 * solid for the full mode, dashed for the partial one.
 */
class OfflineStrip(private val context: Context) {
    enum class Kind(val label: String) { FULL("OFFLINE"), PARTIAL("PARTIAL") }

    private val windowManager = context.getSystemService(Context.WINDOW_SERVICE) as WindowManager
    private val displayManager = context.getSystemService(DisplayManager::class.java)
    private var view: StripView? = null
    private val turns = object : DisplayManager.DisplayListener {
        override fun onDisplayChanged(displayId: Int) {
            if (displayId == Display.DEFAULT_DISPLAY) place()
        }

        override fun onDisplayAdded(displayId: Int) = Unit

        override fun onDisplayRemoved(displayId: Int) = Unit
    }
    private val reveal = StripReveal(context.getSystemService(KeyguardManager::class.java).isKeyguardLocked)
    private val timeout = Runnable {
        reveal.onTimeout()
        follow()
    }

    fun show(kind: Kind?) {
        if (view?.kind == kind) return
        remove()
        if (kind != null) {
            add(kind)
            follow(reveal.onShown())
        }
    }

    fun onLocked() {
        reveal.onLocked()
        follow()
    }

    fun onUnlocked() {
        follow(reveal.onUnlocked())
    }

    fun remove() {
        view?.let {
            it.removeCallbacks(timeout)
            displayManager.unregisterDisplayListener(turns)
            windowManager.removeView(it)
        }
        view = null
    }

    @SuppressLint("RtlHardcoded")
    private fun add(kind: Kind) {
        val strip = StripView(context, kind)
        val params = WindowManager.LayoutParams().apply {
            type = WindowManager.LayoutParams.TYPE_ACCESSIBILITY_OVERLAY
            format = PixelFormat.TRANSLUCENT
            flags = WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE or
                WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE or
                WindowManager.LayoutParams.FLAG_LAYOUT_IN_SCREEN or
                WindowManager.LayoutParams.FLAG_LAYOUT_NO_LIMITS
            gravity = Gravity.TOP or Gravity.LEFT
            placeAt(strip)
        }
        windowManager.addView(strip, params)
        displayManager.registerDisplayListener(turns, Handler(Looper.getMainLooper()))
        view = strip
    }

    private fun place() {
        val strip = view ?: return
        val params = strip.layoutParams as WindowManager.LayoutParams
        val before = listOf(params.x, params.y, params.width, params.height)
        params.placeAt(strip)
        if (listOf(params.x, params.y, params.width, params.height) != before) windowManager.updateViewLayout(strip, params)
    }

    // The overlay is laid out in the coordinates of the turned screen, while the button stays on the panel's left side.
    private fun WindowManager.LayoutParams.placeAt(strip: StripView) {
        @Suppress("DEPRECATION") val display = windowManager.defaultDisplay
        val screen = Point().also { @Suppress("DEPRECATION") display.getRealSize(it) }
        val rotation = display.rotation
        val upright = rotation == Surface.ROTATION_0 || rotation == Surface.ROTATION_180
        val place = stripPlace(
            rotation,
            panelWidth = if (upright) screen.x else screen.y,
            panelHeight = if (upright) screen.y else screen.x,
            thickness = strip.thicknessPx,
        )
        x = place.x
        y = place.y
        width = place.width
        height = place.height
    }

    private fun follow(restartTimeout: Boolean = false) {
        val strip = view ?: return
        if (restartTimeout) {
            strip.removeCallbacks(timeout)
            strip.postDelayed(timeout, COLLAPSE_AFTER_MS)
        } else if (reveal.isExpanded) {
            strip.removeCallbacks(timeout)
        }
        if (strip.isExpanded == reveal.isExpanded) return
        strip.isExpanded = reveal.isExpanded
        place()
    }

    private class StripView(context: Context, val kind: Kind) : View(context) {
        private val ink = if (kind == Kind.FULL) Color.WHITE else Color.BLACK
        private val paper = if (kind == Kind.FULL) Color.BLACK else Color.WHITE
        private val border = Paint().apply {
            color = Color.BLACK
            style = Paint.Style.STROKE
            strokeWidth = px(TypedValue.COMPLEX_UNIT_DIP, BORDER_DP)
        }
        private val text = Paint(Paint.ANTI_ALIAS_FLAG).apply {
            color = ink
            typeface = Typeface.DEFAULT_BOLD
            textSize = px(TypedValue.COMPLEX_UNIT_SP, TEXT_SP)
            letterSpacing = 0.15f
            textAlign = Paint.Align.CENTER
        }
        private val dash = Paint().apply { color = Color.BLACK }
        private val capHeight = Rect().also { text.getTextBounds(kind.label, 0, kind.label.length, it) }.height()
        private val labelledThicknessPx = capHeight + 2 * px(TypedValue.COMPLEX_UNIT_DIP, PADDING_DP).toInt()
        private val lineThicknessPx = px(TypedValue.COMPLEX_UNIT_DIP, LINE_DP).toInt().coerceAtLeast(1)
        private val dashPx = px(TypedValue.COMPLEX_UNIT_DIP, DASH_DP).toInt().coerceAtLeast(1)

        var isExpanded = true
            set(value) {
                field = value
                invalidate()
            }

        val thicknessPx get() = if (isExpanded) labelledThicknessPx else lineThicknessPx

        private val isUpright get() = height >= width

        override fun onDraw(canvas: Canvas) {
            when (stripLook(kind, isExpanded)) {
                StripLook.LABELLED -> drawLabelled(canvas)
                StripLook.SOLID_LINE -> canvas.drawColor(Color.BLACK)
                StripLook.DASHED_LINE -> drawDashes(canvas)
            }
        }

        private fun drawLabelled(canvas: Canvas) {
            canvas.drawColor(paper)
            if (kind == Kind.PARTIAL) {
                val inset = border.strokeWidth / 2
                canvas.drawRect(inset, inset, width - inset, height - inset, border)
            }
            if (isUpright) {
                canvas.rotate(-90f)
                canvas.drawText(kind.label, -height / 2f, (width + capHeight) / 2f, text)
            } else {
                canvas.drawText(kind.label, width / 2f, (height + capHeight) / 2f, text)
            }
        }

        private fun drawDashes(canvas: Canvas) {
            canvas.drawColor(Color.WHITE)
            val length = if (isUpright) height else width
            for (start in 0 until length step 2 * dashPx) {
                val end = minOf(start + dashPx, length).toFloat()
                if (isUpright) canvas.drawRect(0f, start.toFloat(), width.toFloat(), end, dash)
                else canvas.drawRect(start.toFloat(), 0f, end, height.toFloat(), dash)
            }
        }

        private fun px(unit: Int, value: Float) =
            TypedValue.applyDimension(unit, value, resources.displayMetrics)
    }
}
