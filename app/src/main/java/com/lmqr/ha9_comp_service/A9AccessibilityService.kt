package com.lmqr.ha9_comp_service

import SystemSettingsManager
import android.accessibilityservice.AccessibilityService
import android.annotation.SuppressLint
import android.content.ActivityNotFoundException
import android.app.KeyguardManager
import android.content.BroadcastReceiver
import android.content.ComponentName
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.content.SharedPreferences
import android.content.pm.PackageManager
import android.graphics.Color
import android.graphics.Typeface
import android.graphics.PixelFormat
import android.graphics.Point
import android.net.Uri
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.os.VibrationEffect
import android.os.Vibrator
import android.provider.Settings
import android.util.Log
import android.view.Gravity
import android.view.KeyEvent
import android.view.LayoutInflater
import android.view.MotionEvent
import android.view.View
import android.view.WindowManager
import android.view.accessibility.AccessibilityEvent
import android.widget.Button
import android.widget.SeekBar
import android.widget.TextView
import androidx.preference.PreferenceManager
import com.lmqr.ha9_comp_service.button_mapper.ButtonActionManager
import com.lmqr.ha9_comp_service.button_mapper.SinglePressState
import com.lmqr.ha9_comp_service.button_mapper.singlePressState
import com.lmqr.ha9_comp_service.colors.AppColorsManager
import com.lmqr.ha9_comp_service.colors.ColorKeys
import com.lmqr.ha9_comp_service.colors.bindColors
import com.lmqr.ha9_comp_service.colors.showColorsSection
import com.lmqr.ha9_comp_service.colors.showColors
import com.lmqr.ha9_comp_service.command_runners.CommandRunner
import com.lmqr.ha9_comp_service.command_runners.Commands
import com.lmqr.ha9_comp_service.command_runners.UnixSocketCommandRunner
import com.lmqr.ha9_comp_service.databinding.FloatingMenuLayoutBinding
import com.lmqr.ha9_comp_service.offline.InkLineOffline
import com.lmqr.ha9_comp_service.offline.OfflineStrip
import kotlin.math.max

// SystemUI draws the always-on display within about 0.5 s of screen off (DozeUi pushes a second
// frame after 500 ms); an earlier clear would refresh the app that was on screen instead.
private const val CLEAR_ON_LOCK_DELAY_MS = 1000L
private const val OFFLINE_VIBRATION_MS = 40L


class A9AccessibilityService : AccessibilityService(),
    SharedPreferences.OnSharedPreferenceChangeListener {
    private lateinit var commandRunner: CommandRunner
    private lateinit var refreshModeManager: RefreshModeManager
    private lateinit var scrollSpeedManager: ScrollSpeedManager
    private lateinit var staticAODOpacityManager: StaticAODOpacityManager
    private lateinit var sharedPreferences: SharedPreferences
    private lateinit var buttonActionManager: ButtonActionManager
    private lateinit var appColorsManager: AppColorsManager
    private lateinit var inkLineOffline: InkLineOffline
    private lateinit var offlineStrip: OfflineStrip
    private lateinit var shutdownClear: ShutdownClear
    private var isScreenOn = true

    private val receiver: BroadcastReceiver = object : BroadcastReceiver() {
        override fun onReceive(context: Context, intent: Intent) {
            when (intent.action) {
                Intent.ACTION_SCREEN_OFF -> {
                    isScreenOn = false
                    offlineStrip.onLocked()
                    menuBinding.close()
                    if (sharedPreferences.getBoolean("refresh_on_lock", false))
                        handler.postDelayed({
                            commandRunner.runCommands(arrayOf(Commands.SPEED_CLEAR))
                        }, 150)
                    if (sharedPreferences.getBoolean("clear_on_lock", false))
                        handler.postDelayed({
                            if (!isScreenOn)
                                commandRunner.runCommands(arrayOf(Commands.FORCE_CLEAR))
                        }, CLEAR_ON_LOCK_DELAY_MS)
                }
                Intent.ACTION_SCREEN_ON -> {
                    isScreenOn = true
                    if (!getSystemService(KeyguardManager::class.java).isKeyguardLocked) offlineStrip.onUnlocked()
                    if (sharedPreferences.getBoolean("refresh_on_lock", false))
                        refreshModeManager.applyMode()
                }
                Intent.ACTION_USER_PRESENT -> offlineStrip.onUnlocked()
                Intent.ACTION_SHUTDOWN -> goAsync().let { result -> shutdownClear.onShutdown(result::finish) }
            }
        }
    }
    private val receiverEink: BroadcastReceiver = object : BroadcastReceiver() {
        override fun onReceive(context: Context, intent: Intent) {
            if(!sharedPreferences.getBoolean("allow_custom_broadcast", false))
                return

            when (intent.action) {
                "EINK_FORCE_CLEAR" -> {
                    commandRunner.runCommands(arrayOf(Commands.FORCE_CLEAR))
                }

                "EINK_CLEAN_RECT" -> {
                    commandRunner.runCommands(arrayOf(Commands.CLEAN_RECT(
                        intent.getIntExtra("x", 0),
                        intent.getIntExtra("y", 0),
                        intent.getIntExtra("width", 0),
                        intent.getIntExtra("height", 0),
                    )))
                }

                "EINK_REFRESH_SPEED_CLEAR" -> {
                    refreshModeManager.changeMode(RefreshMode.CLEAR)
                }

                "EINK_REFRESH_SPEED_BALANCED" -> {
                    refreshModeManager.changeMode(RefreshMode.BALANCED)
                }

                "EINK_REFRESH_SPEED_SMOOTH" -> {
                    refreshModeManager.changeMode(RefreshMode.SMOOTH)
                }

                "EINK_REFRESH_SPEED_FAST" -> {
                    refreshModeManager.changeMode(RefreshMode.SPEED)
                }

                "EINK_REFRESH_TEMPORARY" -> {
                    val mode = intent.getStringExtra("mode")
                        ?.let { name -> RefreshMode.entries.firstOrNull { it.name == name } }
                        ?: return
                    refreshModeManager.overrideTemporarily(mode)
                }

                "EINK_REFRESH_RESTORE" -> {
                    refreshModeManager.clearTemporaryMode()
                }
            }
        }
    }

    private val handler = Handler(Looper.getMainLooper())

    override fun onCreate() {
        super.onCreate()
        commandRunner =
            UnixSocketCommandRunner()
        sharedPreferences = PreferenceManager.getDefaultSharedPreferences(this)
        sharedPreferences.registerOnSharedPreferenceChangeListener(this)
        refreshModeManager = RefreshModeManager(
            sharedPreferences,
            commandRunner
        )
        scrollSpeedManager = ScrollSpeedManager(sharedPreferences, commandRunner)
        staticAODOpacityManager = StaticAODOpacityManager(
            sharedPreferences,
            commandRunner,
            resources.getStringArray(R.array.static_lockscreen_opacity_values).map(Integer::parseInt).toIntArray(),
            resources.getStringArray(R.array.static_lockscreen_bg_opacity_values).map(Integer::parseInt).toIntArray(),
        )

        buttonActionManager = ButtonActionManager(commandRunner, this)
        appColorsManager = AppColorsManager(sharedPreferences, commandRunner)
        inkLineOffline = InkLineOffline(this)
        offlineStrip = OfflineStrip(this)
        shutdownClear = ShutdownClear(commandRunner) { delayMs, action -> handler.postDelayed(action, delayMs) }

        val filterScreen = IntentFilter()
        filterScreen.addAction(Intent.ACTION_SCREEN_ON)
        filterScreen.addAction(Intent.ACTION_SCREEN_OFF)
        filterScreen.addAction(Intent.ACTION_USER_PRESENT)
        filterScreen.addAction(Intent.ACTION_SHUTDOWN)
        registerReceiver(receiver, filterScreen)

        val filterEink = IntentFilter()
        filterEink.addAction("EINK_FORCE_CLEAR")
        filterEink.addAction("EINK_CLEAN_RECT")
        filterEink.addAction("EINK_REFRESH_SPEED_CLEAR")
        filterEink.addAction("EINK_REFRESH_SPEED_BALANCED")
        filterEink.addAction("EINK_REFRESH_SPEED_SMOOTH")
        filterEink.addAction("EINK_REFRESH_SPEED_FAST")
        filterEink.addAction("EINK_REFRESH_TEMPORARY")
        filterEink.addAction("EINK_REFRESH_RESTORE")
        registerReceiver(receiverEink, filterEink, RECEIVER_EXPORTED)

        updateColorScheme(sharedPreferences)
        staticAODOpacityManager.applyMode()
        staticAODOpacityManager.applyReader()
        updateMaxBrightness(sharedPreferences)
        scrollSpeedManager.applySettings()
        scrollSpeedManager.apply()
    }

    override fun onInterrupt() {

    }

    private val hardwareGestureDetector = HardwareGestureDetector(
        object: HardwareGestureDetector.OnGestureListener{
            override fun onSinglePress() {
                val isLocked = getSystemService(KeyguardManager::class.java).isKeyguardLocked
                when (singlePressState(isScreenOn, isLocked)) {
                    SinglePressState.UNLOCKED -> buttonActionManager.executeSinglePress(this@A9AccessibilityService)
                    SinglePressState.LOCKED -> buttonActionManager.executeSinglePressLocked(this@A9AccessibilityService)
                    SinglePressState.SCREEN_OFF -> buttonActionManager.executeSinglePressScreenOff(this@A9AccessibilityService)
                }
            }

            override fun onDoublePress() {
                if(isScreenOn && !getSystemService(KeyguardManager::class.java).isKeyguardLocked)
                    buttonActionManager.executeDoublePress(this@A9AccessibilityService)
                else
                    buttonActionManager.executeDoublePressScreenOff(this@A9AccessibilityService)
            }

            override fun onLongPress() {
                if(isScreenOn)
                    buttonActionManager.executeLongPress(this@A9AccessibilityService)
                else
                    buttonActionManager.executeLongPressScreenOff(this@A9AccessibilityService)
            }
        }
    )

    override fun onKeyEvent(event: KeyEvent): Boolean {
        if(event.scanCode == 766){
            if (!Settings.canDrawOverlays(baseContext))
                    requestOverlayPermission()
            else
                hardwareGestureDetector.onKeyEvent(event.action, event.eventTime)
        }
        return super.onKeyEvent(event)
    }


    private fun requestOverlayPermission() {
        val intent = Intent(
            Settings.ACTION_MANAGE_OVERLAY_PERMISSION,
            Uri.parse("package:$packageName")
        )
        intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
        try {
            startActivity(intent)
        } catch (e: ActivityNotFoundException) {
            Log.e("OverlayPermission", "Activity not found exception", e)
        }
    }

    private fun getAppUsableScreenSize(context: Context): Point {
        val windowManager = context.getSystemService(WINDOW_SERVICE) as WindowManager
        val display = windowManager.defaultDisplay
        val size = Point()
        display.getSize(size)
        return size
    }

    private fun getRealScreenSize(context: Context): Point {
        val windowManager = context.getSystemService(WINDOW_SERVICE) as WindowManager
        val display = windowManager.defaultDisplay
        val size = Point()
        display.getRealSize(size)
        return size
    }

    private fun getNavBarHeight(): Int {
        val appUsableSize: Point = getAppUsableScreenSize(this)
        val realScreenSize: Point = getRealScreenSize(this)

        if (appUsableSize.y < realScreenSize.y)
            return (realScreenSize.y - appUsableSize.y)

        return 0
    }

    private var menuBinding: FloatingMenuLayoutBinding? = null

    @SuppressLint("ClickableViewAccessibility", "InflateParams")
    fun openFloatingMenu() {
        try {
            menuBinding?.run {
                if (root.visibility == View.VISIBLE) {
                    root.visibility = View.GONE
                } else {
                    root.visibility = View.VISIBLE
                    lightSeekbar.progress = max(SystemSettingsManager.getBrightnessFromSetting(this@A9AccessibilityService) - 1, 0)
                    showNightLight(this@A9AccessibilityService)
                    updateButtons(refreshModeManager.currentMode)
                    val staticAodVisibility =
                        if(!sharedPreferences.getBoolean("disable_show_per_app_aod_settings", false))
                            View.VISIBLE
                        else
                            View.GONE
                    enableReaderModeText.setIsReader(staticAODOpacityManager.isReader)
                    staticAodText.visibility = staticAodVisibility
                    staticAodLinearLayout.visibility = staticAodVisibility
                    showScrollSpeed(scrollSpeedManager)
                    showColorsSection(sharedPreferences)
                    updateButtons(staticAODOpacityManager.currentOpacity, staticAODOpacityManager.isReader)
                    showColors(appColorsManager)
                }
            } ?: run {

                val wm = getSystemService(WINDOW_SERVICE) as WindowManager
                val inflater = LayoutInflater.from(this)
                val view = inflater.inflate(R.layout.floating_menu_layout, null, false)

                val layoutParams = WindowManager.LayoutParams().apply {
                    type = WindowManager.LayoutParams.TYPE_ACCESSIBILITY_OVERLAY
                    format = PixelFormat.TRANSLUCENT
                    flags =
                        flags or WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE or WindowManager.LayoutParams.FLAG_WATCH_OUTSIDE_TOUCH
                    width = WindowManager.LayoutParams.MATCH_PARENT
                    height = WindowManager.LayoutParams.WRAP_CONTENT
                    gravity = Gravity.BOTTOM
                    y = menuBottomOffset(
                        Settings.Secure.getInt(contentResolver, NAVIGATION_MODE, 0),
                        getNavBarHeight(),
                    )
                }

                menuBinding = FloatingMenuLayoutBinding.bind(view).apply {
                    applyMenuShape(this@A9AccessibilityService)
                    keepControlsAboveSystemGestures(this@A9AccessibilityService)
                    root.setOnTouchListener { _, event ->
                        if (event.action == MotionEvent.ACTION_OUTSIDE)
                            close()
                        false
                    }

                    button1.setOnClickListener {
                        refreshModeManager.changeMode(RefreshMode.CLEAR)
                        updateButtons(refreshModeManager.currentMode)
                    }
                    button2.setOnClickListener {
                        refreshModeManager.changeMode(RefreshMode.BALANCED)
                        updateButtons(refreshModeManager.currentMode)
                    }
                    button3.setOnClickListener {
                        refreshModeManager.changeMode(RefreshMode.SMOOTH)
                        updateButtons(refreshModeManager.currentMode)
                    }
                    button4.setOnClickListener {
                        refreshModeManager.changeMode(RefreshMode.SPEED)
                        updateButtons(refreshModeManager.currentMode)
                    }

                    buttonTransparent.setOnClickListener{
                        staticAODOpacityManager.changeMode(AODOpacity.CLEAR)
                        updateButtons(staticAODOpacityManager.currentOpacity, staticAODOpacityManager.isReader)
                    }
                    buttonSemiTransparent.setOnClickListener{
                        staticAODOpacityManager.changeMode(AODOpacity.SEMICLEAR)
                        updateButtons(staticAODOpacityManager.currentOpacity, staticAODOpacityManager.isReader)
                    }
                    buttonSemiOpaque.setOnClickListener{
                        staticAODOpacityManager.changeMode(AODOpacity.SEMIOPAQUE)
                        updateButtons(staticAODOpacityManager.currentOpacity, staticAODOpacityManager.isReader)
                    }
                    buttonOpaque.setOnClickListener{
                        staticAODOpacityManager.changeMode(AODOpacity.OPAQUE)
                        updateButtons(staticAODOpacityManager.currentOpacity, staticAODOpacityManager.isReader)
                    }
                    val staticAodVisibility =
                        if(!sharedPreferences.getBoolean("disable_show_per_app_aod_settings", false))
                            View.VISIBLE
                        else
                            View.GONE
                    staticAodText.visibility = staticAodVisibility
                    staticAodLinearLayout.visibility = staticAodVisibility

                    settingsIcon.setOnClickListener {
                        val settingsIntent = Intent(
                            this@A9AccessibilityService,
                            SettingsActivity::class.java
                        )
                        settingsIntent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
                        close()
                        startActivity(settingsIntent)
                    }

                    enableReaderModeText.run{
                        setOnClickListener{
                            setIsReader(staticAODOpacityManager.toggleIsReader())
                            updateButtons(staticAODOpacityManager.currentOpacity, staticAODOpacityManager.isReader)
                        }
                    }
                    enableReaderModeText.setIsReader(staticAODOpacityManager.isReader)

                    lightSeekbar.min = 0
                    lightSeekbar.max = 254
                    lightSeekbar.progress = max(SystemSettingsManager.getBrightnessFromSetting(this@A9AccessibilityService) - 1, 0)
                    lightSeekbar.setOnSeekBarChangeListener(
                        object : SeekBar.OnSeekBarChangeListener {
                            override fun onProgressChanged(
                                seekBar: SeekBar?,
                                progress: Int,
                                fromUser: Boolean
                            ) {
                                if(fromUser)
                                    SystemSettingsManager.setBrightnessSetting(this@A9AccessibilityService, progress + 1)
                            }

                            override fun onStartTrackingTouch(seekBar: SeekBar?) {
                            }

                            override fun onStopTrackingTouch(seekBar: SeekBar?) {
                            }

                        }
                    )
                    lightSeekbar.bindSteps(lightMinus, lightPlus, { it - 1 }, { it + 1 }) {
                        SystemSettingsManager.setBrightnessSetting(this@A9AccessibilityService, it + 1)
                    }

                    bindNightLight(this@A9AccessibilityService)

                    updateButtons(refreshModeManager.currentMode)
                    updateButtons(staticAODOpacityManager.currentOpacity, staticAODOpacityManager.isReader)
                    bindColors(appColorsManager, sharedPreferences)
                    bindScrollSpeed(scrollSpeedManager)

                    wm.addView(root, layoutParams)
                }
            }
        } catch (ex: Exception) {
            ex.printStackTrace()
        }
    }

    fun toggleOffline() {
        if (!inkLineOffline.isInstalled)
            return
        inkLineOffline.toggle()
        @Suppress("DEPRECATION")
        (getSystemService(VIBRATOR_SERVICE) as Vibrator?)
            ?.vibrate(VibrationEffect.createOneShot(OFFLINE_VIBRATION_MS, VibrationEffect.DEFAULT_AMPLITUDE))
    }

    override fun onDestroy() {
        inkLineOffline.stop()
        offlineStrip.remove()
        commandRunner.onDestroy()
        sharedPreferences.unregisterOnSharedPreferenceChangeListener(this)
        unregisterReceiver(receiver)
        super.onDestroy()
    }

    override fun onServiceConnected() {
        inkLineOffline.listen(offlineStrip::show)
    }

    override fun onAccessibilityEvent(event: AccessibilityEvent?) {
        event.letPackageNameClassName { pkgName, clsName ->
            val componentName = ComponentName(
                pkgName,
                clsName
            )
            try {
                packageManager.getActivityInfo(componentName, 0)
                refreshModeManager.onAppChange(pkgName)
                menuBinding.updateButtons(refreshModeManager.currentMode)
                staticAODOpacityManager.onAppChange(pkgName)
                menuBinding.updateButtons(staticAODOpacityManager.currentOpacity, staticAODOpacityManager.isReader)
                appColorsManager.onAppChange(pkgName)
                menuBinding.showColors(appColorsManager)
                scrollSpeedManager.onAppChange(pkgName)
                menuBinding.showScrollSpeed(scrollSpeedManager)
            } catch (_: PackageManager.NameNotFoundException) {
            }
        }
    }

    private fun updateColorScheme(sharedPreferences: SharedPreferences) = sharedPreferences.run {
        val command = ColorSchemeCommand.of(
            getString("color_scheme_type", ColorSchemeCommand.SYSTEM_THEME),
            getInt("color_scheme_color", 20).progressToHex()
        ) ?: return@run
        commandRunner.runCommands(arrayOf(command))
    }

    private fun updateMaxBrightness(sharedPreferences: SharedPreferences) = sharedPreferences.run {
        try{
            val brightness = Integer.parseInt(getString("override_max_brightness", "2000")?:"2000")
            commandRunner.runCommands(arrayOf("smb$brightness"))
        } catch (e: NumberFormatException) {
            e.printStackTrace()
        }
    }

    override fun onSharedPreferenceChanged(sharedPreferences: SharedPreferences?, key: String?) {
        when (key) {
            SCROLL_SPEED_BOOST -> {
                scrollSpeedManager.apply()
                menuBinding.showScrollSpeed(scrollSpeedManager)
            }

            SCROLL_SPEED_SETTLE, SCROLL_SPEED_MAX_AFTER_LIFT, SCROLL_CLEAN_AREA, SCROLL_CLEAN_SOFTLY -> {
                scrollSpeedManager.applySettings()
            }

            "override_max_brightness" -> {
                sharedPreferences?.let { updateMaxBrightness(it) }
            }

            "static_lockscreen_opacity", "static_lockscreen_type", "static_lockscreen_bg_opacity", "static_lockscreen_mix_color" -> {
                staticAODOpacityManager.applyMode()
            }

            ColorKeys.EPD_CONTRAST, ColorKeys.EPD_BLACK, ColorKeys.EPD_WHITE -> {
                appColorsManager.applyPanelLevels()
            }

            "color_scheme_type", "color_scheme_color" -> {
                sharedPreferences?.let { updateColorScheme(it) }
            }

            "close_status_bar" -> if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
                performGlobalAction(GLOBAL_ACTION_DISMISS_NOTIFICATION_SHADE)
            }

            "run_clear_screen" -> if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
                performGlobalAction(GLOBAL_ACTION_DISMISS_NOTIFICATION_SHADE)
                handler.postDelayed({
                    commandRunner.runCommands(arrayOf(Commands.FORCE_CLEAR))
                }, 700)
            }
        }
    }
}

fun AccessibilityEvent?.letPackageNameClassName(block: (String, String) -> Unit) {
    this?.run {
        if (eventType == AccessibilityEvent.TYPE_WINDOW_STATE_CHANGED)
            this.className?.let { clsName ->
                this.packageName?.let { pkgName -> block(pkgName.toString(), clsName.toString()) }
            }
    }
}

fun FloatingMenuLayoutBinding?.close() = this?.run {
    root.visibility = View.GONE
}

fun FloatingMenuLayoutBinding?.updateButtons(mode: RefreshMode) = this?.run {
    listOf(button1, button2, button3, button4).forEach(Button::deselect)
    when (mode) {
        RefreshMode.CLEAR -> button1
        RefreshMode.BALANCED -> button2
        RefreshMode.SMOOTH -> button3
        RefreshMode.SPEED -> button4
    }.select()
}

fun FloatingMenuLayoutBinding?.updateButtons(mode: AODOpacity, isReader: Boolean) = this?.run {
    listOf(buttonTransparent, buttonSemiTransparent, buttonSemiOpaque, buttonOpaque).forEach(Button::deselect)
    if(!isReader)
        when (mode) {
            AODOpacity.CLEAR-> buttonTransparent
            AODOpacity.SEMICLEAR -> buttonSemiTransparent
            AODOpacity.SEMIOPAQUE -> buttonSemiOpaque
            AODOpacity.OPAQUE -> buttonOpaque
            else -> null
        }?.select()
}

fun Button.deselect() {
    setBackgroundColor(Color.TRANSPARENT)
    setTextColor(Color.BLACK)
}

fun Button.select() {
    setBackgroundColor(Color.BLACK)
    setTextColor(Color.WHITE)
}

fun TextView.setIsReader(isReader: Boolean) {
    setText(if (isReader) R.string.reader_on else R.string.reader_off)
    setTypeface(null, if (isReader) Typeface.BOLD else Typeface.NORMAL)
}