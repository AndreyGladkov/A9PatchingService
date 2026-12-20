package com.lmqr.ha9_comp_service

import com.lmqr.ha9_comp_service.offline.StripPlace
import com.lmqr.ha9_comp_service.offline.stripPlace
import org.junit.Assert.assertEquals
import org.junit.Test

private const val WIDTH = 824
private const val HEIGHT = 1648
private const val THICKNESS = 20
private const val BUTTON_TOP = 515
private const val BUTTON_LENGTH = 164

class OfflineStripPlaceTest {
    @Test
    fun liesAlongTheLeftEdgeNextToTheButtonUpright() {
        assertEquals(
            StripPlace(x = 0, y = BUTTON_TOP, width = THICKNESS, height = BUTTON_LENGTH),
            stripPlace(rotation = 0, WIDTH, HEIGHT, THICKNESS),
        )
    }

    @Test
    fun followsTheButtonToTheBottomEdgeWhenTurnedCounterClockwise() {
        assertEquals(
            StripPlace(x = BUTTON_TOP, y = WIDTH - THICKNESS, width = BUTTON_LENGTH, height = THICKNESS),
            stripPlace(rotation = 1, WIDTH, HEIGHT, THICKNESS),
        )
    }

    @Test
    fun followsTheButtonToTheRightEdgeUpsideDown() {
        assertEquals(
            StripPlace(x = WIDTH - THICKNESS, y = HEIGHT - BUTTON_TOP - BUTTON_LENGTH, width = THICKNESS, height = BUTTON_LENGTH),
            stripPlace(rotation = 2, WIDTH, HEIGHT, THICKNESS),
        )
    }

    @Test
    fun followsTheButtonToTheTopEdgeWhenTurnedClockwise() {
        assertEquals(
            StripPlace(x = HEIGHT - BUTTON_TOP - BUTTON_LENGTH, y = 0, width = BUTTON_LENGTH, height = THICKNESS),
            stripPlace(rotation = 3, WIDTH, HEIGHT, THICKNESS),
        )
    }
}
