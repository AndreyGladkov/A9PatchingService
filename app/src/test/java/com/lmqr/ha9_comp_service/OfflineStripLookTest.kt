package com.lmqr.ha9_comp_service

import com.lmqr.ha9_comp_service.offline.OfflineStrip.Kind
import com.lmqr.ha9_comp_service.offline.StripLook
import com.lmqr.ha9_comp_service.offline.stripLook
import org.junit.Assert.assertEquals
import org.junit.Test

class OfflineStripLookTest {
    @Test
    fun showsItsLabelUntilItNarrows() {
        assertEquals(StripLook.LABELLED, stripLook(Kind.FULL, expanded = true))
        assertEquals(StripLook.LABELLED, stripLook(Kind.PARTIAL, expanded = true))
    }

    @Test
    fun narrowsToASolidLineForTheFullMode() {
        assertEquals(StripLook.SOLID_LINE, stripLook(Kind.FULL, expanded = false))
    }

    @Test
    fun narrowsToADashedLineForThePartialMode() {
        assertEquals(StripLook.DASHED_LINE, stripLook(Kind.PARTIAL, expanded = false))
    }
}
