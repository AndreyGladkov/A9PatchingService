package com.lmqr.ha9_comp_service.button_mapper

import android.content.Context
import android.hardware.camera2.CameraAccessException
import android.hardware.camera2.CameraCharacteristics
import android.hardware.camera2.CameraManager
import android.os.Handler
import android.os.Looper

class ToggleFlashlightAction(context: Context) : ButtonAction {
    private val cameraManager = context.getSystemService(CameraManager::class.java)
    private val cameraId = pickTorchCamera(cameraFlashes())
    private var isOn = false

    init {
        cameraManager.registerTorchCallback(object : CameraManager.TorchCallback() {
            override fun onTorchModeChanged(id: String, enabled: Boolean) {
                if (id == cameraId) isOn = enabled
            }

            override fun onTorchModeUnavailable(id: String) {
                if (id == cameraId) isOn = false
            }
        }, Handler(Looper.getMainLooper()))
    }

    override fun execute(context: Context) {
        val id = cameraId ?: return
        try {
            cameraManager.setTorchMode(id, !isOn)
        } catch (e: CameraAccessException) {
            e.printStackTrace()
        }
    }

    private fun cameraFlashes(): List<CameraFlash> = try {
        cameraManager.cameraIdList.map { id ->
            val characteristics = cameraManager.getCameraCharacteristics(id)
            CameraFlash(
                id = id,
                hasFlash = characteristics.get(CameraCharacteristics.FLASH_INFO_AVAILABLE) == true,
                facesBack = characteristics.get(CameraCharacteristics.LENS_FACING) == CameraCharacteristics.LENS_FACING_BACK,
            )
        }
    } catch (e: CameraAccessException) {
        e.printStackTrace()
        emptyList()
    }
}

data class CameraFlash(val id: String, val hasFlash: Boolean, val facesBack: Boolean)

fun pickTorchCamera(cameras: List<CameraFlash>): String? {
    val withFlash = cameras.filter { it.hasFlash }
    return (withFlash.firstOrNull { it.facesBack } ?: withFlash.firstOrNull())?.id
}
