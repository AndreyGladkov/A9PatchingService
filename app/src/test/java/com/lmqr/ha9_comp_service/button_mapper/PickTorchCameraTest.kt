package com.lmqr.ha9_comp_service.button_mapper

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

class PickTorchCameraTest {
    @Test
    fun theBackCameraFlashIsPreferred() {
        val cameras = listOf(
            CameraFlash("1", hasFlash = true, facesBack = false),
            CameraFlash("0", hasFlash = true, facesBack = true),
        )
        assertEquals("0", pickTorchCamera(cameras))
    }

    @Test
    fun aFrontFlashIsUsedWhenTheBackCameraHasNone() {
        val cameras = listOf(
            CameraFlash("0", hasFlash = false, facesBack = true),
            CameraFlash("1", hasFlash = true, facesBack = false),
        )
        assertEquals("1", pickTorchCamera(cameras))
    }

    @Test
    fun noCameraWithAFlashMeansNoTorch() {
        assertNull(pickTorchCamera(listOf(CameraFlash("0", hasFlash = false, facesBack = true))))
        assertNull(pickTorchCamera(emptyList()))
    }
}
