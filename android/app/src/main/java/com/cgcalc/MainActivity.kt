package com.cgcalc

import android.content.ClipData
import android.content.ClipboardManager
import android.content.Context
import android.content.pm.ActivityInfo
import android.content.res.Configuration
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.os.VibrationEffect
import android.os.Vibrator
import android.os.VibratorManager
import android.os.Build
import android.view.MotionEvent
import android.view.ViewConfiguration
import android.view.WindowManager
import android.view.KeyEvent
import android.widget.Toast
import androidx.activity.ComponentActivity
import androidx.activity.OnBackPressedCallback
import androidx.activity.SystemBarStyle
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import java.io.File
import kotlin.math.max

// The pointer pressing a key: read by the hold timer
class PressState {
  var pointerId = -1L     // -1 = none
  var index = -1          // button index in the layout
  var cmd = 0
  var onKey = false

  // 2nd / vec: the finger can slide to a key of the page it opened; on release that key runs and
  // the page toggles go back to how they were (slideTarget: the key under the finger, -1 = none).
  // Sliding over the other page key turns that page on too, until the release.
  var pageBit = 0         // 0 = not a page key
  var pagesBefore = 0     // Native.pageState() at the press
  var slidPages = 0       // pages turned on by sliding over their key
  var slid = false
  var slideTarget = -1

  // . (STO) / π (RCL): held a moment or slid off, the keys around become memory registers; the
  // release on one stores X there / pushes its value. A plain tap types the dot / pushes π.
  var memKey = 0          // 0 = not a memory key, 1 = STO, 2 = RCL
  var memTarget = -1      // the register key under the finger
}

private const val REPEAT_MS = 110L

class MainActivity : ComponentActivity(), Host {
  // Bumped when the model's state changes: the UI reads the model again
  var version by mutableIntStateOf(0)
  var flashCmd by mutableIntStateOf(0)
  var pressedIdx by mutableIntStateOf(-1)     // the key drawn pressed
    private set

  var regMode by mutableIntStateOf(0)         // keys drawn as memory registers: 1 = STO, 2 = RCL
  fun showPressed(idx: Int) { pressedIdx = idx }
  fun clearPressed() { pressedIdx = -1 }
  private var helpState = mutableStateOf(false)
  var helpOpen: Boolean
    get() = helpState.value
    set(v) { helpState.value = v; backCallback.isEnabled = v || settingsOpen }
  private var settingsState = mutableStateOf(false)
  var settingsOpen: Boolean
    get() = settingsState.value
    set(v) { settingsState.value = v; backCallback.isEnabled = v || helpOpen }

  // Back (key or gesture) closes the settings screen first
  private val backCallback = object : OnBackPressedCallback(false) {
    override fun handleOnBackPressed() {
      if (helpOpen) helpOpen = false else settingsOpen = false
      bump()
    }
  }

  // Android-only settings (the rest are in the shared ini)
  private val prefs by lazy { getSharedPreferences("cgcalc", MODE_PRIVATE) }
  var hapticMs by mutableIntStateOf(0)       // key press vibration, 0 = off
    private set
  var keepScreenMin by mutableIntStateOf(0)  // keep the screen on this long after the last touch, 0 = off
    private set
  val press = PressState()

  private val handler = Handler(Looper.getMainLooper())
  private val iniFile by lazy { File(filesDir, "cgCalc.ini") }

  private val holdRunnable = Runnable {
    // A second pulse when the hold does something (arguments kept, modes reset)
    if (Native.holdTimer(press.pointerId >= 0, press.pointerId >= 0 && press.onKey)) haptic()
    bump()
  }

  private val screenOffRunnable = Runnable { window.clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON) }

  private val vibrator: Vibrator by lazy {
    if (Build.VERSION.SDK_INT >= 31) (getSystemService(Context.VIBRATOR_MANAGER_SERVICE) as VibratorManager).defaultVibrator
    else @Suppress("DEPRECATION") (getSystemService(Context.VIBRATOR_SERVICE) as Vibrator)
  }

  // The last input was a finger or a pen on the screen: haptics only then (not for a mouse or a
  // hardware keyboard)
  var touchInput = true

  // force: also after mouse / keyboard input (the settings slider's sample)
  fun haptic(ms: Int = hapticMs, force: Boolean = false) {
    if (ms <= 0 || (!touchInput && !force) || !vibrator.hasVibrator()) return
    vibrator.vibrate(VibrationEffect.createOneShot(ms.toLong(), VibrationEffect.DEFAULT_AMPLITUDE))
  }

  // Settings screen setters: the value, and saved to the prefs
  fun updateHapticMs(ms: Int) {
    hapticMs = ms
    prefs.edit().putInt("hapticMs", ms).apply()
  }

  // Color correction of the theme colors on this device
  var colorCorrection by mutableStateOf(ColorCorrection())
    private set

  fun updateColorCorrection(cc: ColorCorrection) {
    colorCorrection = cc
    prefs.edit().putInt("colorGamma", cc.gamma).putInt("colorContrast", cc.contrast)
        .putInt("colorSaturation", cc.saturation).apply()
  }

  // ORIENT_AUTO: the screen turns with the device and the layout follows the window's shape;
  // portrait / landscape: that orientation and layout (large screens may not allow the lock:
  // the layout is still that one)
  var orientation by mutableIntStateOf(ORIENT_AUTO)
    private set

  fun updateOrientation(o: Int) {
    orientation = o
    prefs.edit().putInt("orientation", o).apply()
    applyOrientation()
  }

  private fun applyOrientation() {
    requestedOrientation = when (orientation) {
      ORIENT_PORTRAIT -> ActivityInfo.SCREEN_ORIENTATION_USER_PORTRAIT
      ORIENT_LANDSCAPE -> ActivityInfo.SCREEN_ORIENTATION_USER_LANDSCAPE
      else -> ActivityInfo.SCREEN_ORIENTATION_UNSPECIFIED
    }
  }

  fun updateKeepScreenMin(min: Int) {
    keepScreenMin = min
    prefs.edit().putInt("keepScreenMin", min).apply()
    noteActivity()
  }

  // A touch or a key: the screen stays on for keepScreenMin from now
  private fun noteActivity() {
    handler.removeCallbacks(screenOffRunnable)
    if (keepScreenMin <= 0) { screenOffRunnable.run(); return }

    window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
    handler.postDelayed(screenOffRunnable, keepScreenMin * 60_000L)
  }

  override fun dispatchTouchEvent(ev: MotionEvent): Boolean {
    if (ev.actionMasked == MotionEvent.ACTION_DOWN) noteActivity()
    return super.dispatchTouchEvent(ev)
  }

  private val flashRunnable = Runnable { flashCmd = 0 }

  // Key repeat for a held key (backspace): Android repeats only real key events, so this uses the
  // system's repeat timings. Repeats while the finger stays on the key.
  private var repeatCmd = 0
  private val repeatRunnable = object : Runnable {
    override fun run() {
      if (repeatCmd == 0 || press.pointerId < 0) return

      // (slower than the system's key repeat, about 50 ms: easier to stop at the right character)
      val step = max(REPEAT_MS, ViewConfiguration.getKeyRepeatDelay().toLong())
      var delay = step
      if (press.onKey) {
        val wasEntry = Native.hasEntry()
        val before = Native.stackSize()
        Native.doCommand(repeatCmd)

        // (nothing left to delete: no buzz)
        if (wasEntry || Native.stackSize() != before) haptic()
        bump()

        // The last digit went: a pause before whole stack lines start to go, and they go slower
        delay = when {
          wasEntry && !Native.hasEntry() -> ViewConfiguration.getKeyRepeatTimeout().toLong()
          !wasEntry -> step * 2
          else -> step
        }
      }

      handler.postDelayed(this, delay)
    }
  }

  // A long press (the undo | redo key): action after the system's long press time (or delayMs),
  // unless cancelled. The action may start the next one (repeat).
  private var longPressRunnable: Runnable? = null

  fun startLongPress(delayMs: Long = ViewConfiguration.getLongPressTimeout().toLong(), action: () -> Unit) {
    cancelLongPress()
    val r = Runnable { longPressRunnable = null; action() }
    longPressRunnable = r
    handler.postDelayed(r, delayMs)
  }

  // Held redo: the first repeat after the key repeat timeout, then a step a bit slower than backspace's
  val holdRepeatFirstMs get() = ViewConfiguration.getKeyRepeatTimeout().toLong()
  val holdRepeatStepMs get() = max(REPEAT_MS, ViewConfiguration.getKeyRepeatDelay().toLong()) * 2

  fun cancelLongPress() {
    longPressRunnable?.let { handler.removeCallbacks(it) }
    longPressRunnable = null
  }

  // Held backspace: repeats after the system's key repeat timeout
  fun startRepeat(cmd: Int) {
    repeatCmd = cmd
    handler.removeCallbacks(repeatRunnable)
    handler.postDelayed(repeatRunnable, ViewConfiguration.getKeyRepeatTimeout().toLong())
  }

  fun stopRepeat() {
    repeatCmd = 0
    handler.removeCallbacks(repeatRunnable)
  }

  private val saveRunnable = Runnable { save() }

  // The model changed: recompose
  fun bump() { version++ }

  override fun onCreate(savedInstanceState: Bundle?) {
    super.onCreate(savedInstanceState)
    // The button navigation bar without its scrim: the keypad background shows through it
    // (the icons follow the theme, see CalcScreen)
    enableEdgeToEdge(navigationBarStyle = SystemBarStyle.auto(android.graphics.Color.TRANSPARENT, android.graphics.Color.TRANSPARENT))
    if (android.os.Build.VERSION.SDK_INT >= 29) window.isNavigationBarContrastEnforced = false
    onBackPressedDispatcher.addCallback(this, backCallback)
    val text = try { if (iniFile.exists()) iniFile.readText() else "" } catch (e: Exception) { "" }
    Native.init(this, text, isDark())
    sysEffects = prefs.getInt("sysEffects", 0)
    sysRounding = prefs.getInt("sysRounding", 0)
    applySystemColors(this, isDark(), sysEffects, sysRounding)
    hapticMs = prefs.getInt("hapticMs", 20)
    keepScreenMin = prefs.getInt("keepScreenMin", 5)
    orientation = prefs.getInt("orientation", ORIENT_AUTO)
    applyOrientation()
    colorCorrection = ColorCorrection(prefs.getInt("colorGamma", ColorCorrection.DEFAULT.gamma),
                                      prefs.getInt("colorContrast", ColorCorrection.DEFAULT.contrast),
                                      prefs.getInt("colorSaturation", ColorCorrection.DEFAULT.saturation))
    noteActivity()
    setContent {
      CalcScreen(this)
      if (settingsOpen) SettingsScreen(this)
    }
  }

  // Effects and rounding of the Material You system theme (Android-only, not in the ini)
  var sysEffects = 0
    private set
  var sysRounding = 0
    private set

  // Effects / rounding of the Material You theme changed
  fun updateSystemShape(effects: Int, rounding: Int) {
    sysEffects = effects
    sysRounding = rounding
    prefs.edit().putInt("sysEffects", effects).putInt("sysRounding", rounding).apply()
    applySystemColors(this, isDark(), effects, rounding)
    bump()
  }

  // The system is in dark mode
  fun isDark() =
      (resources.configuration.uiMode and Configuration.UI_MODE_NIGHT_MASK) == Configuration.UI_MODE_NIGHT_YES

  override fun onConfigurationChanged(newConfig: Configuration) {
    super.onConfigurationChanged(newConfig)
    Native.setDark(isDark())
    applySystemColors(this, isDark(), sysEffects, sysRounding)
    bump()
  }

  override fun onResume() {
    super.onResume()
    noteActivity()
  }

  override fun onPause() {
    super.onPause()
    handler.removeCallbacks(screenOffRunnable)
    window.clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
    Native.focusLost()
    handler.removeCallbacks(saveRunnable)
    save()
  }

  // The ini written to a temporary file first, then renamed over the old one
  fun save() {
    try {
      val tmp = File(filesDir, "cgCalc.ini.tmp")
      tmp.writeText(Native.saveText())
      tmp.renameTo(iniFile)
    } catch (e: Exception) {
      Toast.makeText(this, "could not save the state", Toast.LENGTH_SHORT).show()
    }
  }

  // --- Host ---
  override fun redraw() = bump()
  override fun scheduleSave() {
    handler.removeCallbacks(saveRunnable)
    handler.postDelayed(saveRunnable, 1500)
  }

  override fun startHoldTimer(ms: Int) {
    handler.removeCallbacks(holdRunnable)
    handler.postDelayed(holdRunnable, ms.toLong())
  }

  override fun stopHoldTimer() = handler.removeCallbacks(holdRunnable)
  override fun flash(cmd: Int) {
    flashCmd = cmd
    handler.removeCallbacks(flashRunnable)
    handler.postDelayed(flashRunnable, 110)
  }

  override fun openSettings() { settingsOpen = true }
  override fun showHelp() { helpOpen = true }
  override fun setClipboard(text: String) {
    val cm = getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager
    cm.setPrimaryClip(ClipData.newPlainText("cgCalc", text))
  }

  override fun getClipboard(): String? {
    val cm = getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager
    val clip = cm.primaryClip ?: return null
    if (clip.itemCount == 0) return null
    return clip.getItemAt(0).coerceToText(this)?.toString()
  }

  // --- Hardware keyboard: the same mapping as the desktop (it is in the model) ---
  override fun dispatchKeyEvent(e: KeyEvent): Boolean {
    val code = e.keyCode
    if (e.action == KeyEvent.ACTION_DOWN) { noteActivity(); touchInput = false }

    // The settings screen and dialogs take the keys as usual
    if (settingsOpen || helpOpen) {
      if (code == KeyEvent.KEYCODE_BACK || code == KeyEvent.KEYCODE_ESCAPE) {
        if (e.action == KeyEvent.ACTION_UP) backCallback.handleOnBackPressed()
        return true
      }

      return super.dispatchKeyEvent(e)
    }

    if (code == KeyEvent.KEYCODE_BACK || code == KeyEvent.KEYCODE_VOLUME_UP ||
        code == KeyEvent.KEYCODE_VOLUME_DOWN || code == KeyEvent.KEYCODE_HOME)
      return super.dispatchKeyEvent(e)
    val key = mapKey(code)
    val id = e.scanCode
    when (e.action) {
      KeyEvent.ACTION_DOWN -> {
        val r = Native.keyDown(key, e.isShiftPressed, e.isCtrlPressed, e.isAltPressed, id, e.repeatCount > 0)
        var handled = r != Native.KEY_NOT_HANDLED
        if (r != Native.KEY_SWALLOW) {
          var ch = e.unicodeChar
          if (ch == 0) ch = when (code) {
            KeyEvent.KEYCODE_ENTER, KeyEvent.KEYCODE_NUMPAD_ENTER -> 13
            KeyEvent.KEYCODE_DEL -> 8
            KeyEvent.KEYCODE_ESCAPE -> 27
            KeyEvent.KEYCODE_TAB -> 9
            else -> 0
          }

          if (ch == 10) ch = 13
          if (ch != 0 && (ch and android.view.KeyCharacterMap.COMBINING_ACCENT) == 0) {
            if (Native.onChar(ch, e.isShiftPressed, e.isCtrlPressed, e.isAltPressed, id, e.repeatCount > 0)
                != Native.KEY_NOT_HANDLED) handled = true
          }
        }

        bump()
        if (handled) return true
      }

      KeyEvent.ACTION_UP -> {
        val r = Native.keyUp(key, id)
        bump()
        if (r != Native.KEY_NOT_HANDLED) return true
      }
    }

    return super.dispatchKeyEvent(e)
  }

  // Android key code → the model's Key code (src/model/UiModel.h)
  private fun mapKey(code: Int): Int = when (code) {
    in KeyEvent.KEYCODE_0..KeyEvent.KEYCODE_9 -> '0'.code + (code - KeyEvent.KEYCODE_0)
    in KeyEvent.KEYCODE_A..KeyEvent.KEYCODE_Z -> 'A'.code + (code - KeyEvent.KEYCODE_A)
    in KeyEvent.KEYCODE_F1..KeyEvent.KEYCODE_F12 -> 0x120 + (code - KeyEvent.KEYCODE_F1)
    KeyEvent.KEYCODE_DEL -> 8
    KeyEvent.KEYCODE_TAB -> 9
    KeyEvent.KEYCODE_ENTER, KeyEvent.KEYCODE_NUMPAD_ENTER -> 13
    KeyEvent.KEYCODE_ESCAPE -> 27
    KeyEvent.KEYCODE_DPAD_LEFT -> 0x100
    KeyEvent.KEYCODE_DPAD_RIGHT -> 0x101
    KeyEvent.KEYCODE_DPAD_UP -> 0x102
    KeyEvent.KEYCODE_DPAD_DOWN -> 0x103
    KeyEvent.KEYCODE_MOVE_HOME -> 0x104
    KeyEvent.KEYCODE_MOVE_END -> 0x105
    KeyEvent.KEYCODE_FORWARD_DEL -> 0x106
    KeyEvent.KEYCODE_NUMPAD_MULTIPLY -> 0x107
    KeyEvent.KEYCODE_NUMPAD_DIVIDE -> 0x108
    KeyEvent.KEYCODE_SHIFT_LEFT, KeyEvent.KEYCODE_SHIFT_RIGHT -> 0x109
    KeyEvent.KEYCODE_CTRL_LEFT, KeyEvent.KEYCODE_CTRL_RIGHT -> 0x10A
    KeyEvent.KEYCODE_ALT_LEFT, KeyEvent.KEYCODE_ALT_RIGHT -> 0x10B
    else -> 0
  }
}
