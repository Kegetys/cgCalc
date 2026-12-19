package com.cgcalc

// The platform side of the shared UI model (UiHost in src/model/UiModel.h)
interface Host {
  fun redraw()
  fun scheduleSave()
  fun startHoldTimer(ms: Int)
  fun stopHoldTimer()
  fun flash(cmd: Int)
  fun openSettings()
  fun showHelp()
  fun setClipboard(text: String)
  fun getClipboard(): String?
}

// The shared C++ model (android/app/src/main/cpp/jni.cpp). Call from the UI thread only.
object Native {
  init { System.loadLibrary("cgcalc") }

  external fun init(host: Host, iniText: String, dark: Boolean)
  external fun setDark(dark: Boolean)

  // The system theme's colors (null: the gray one) and the accent hue for cgCalc VFD (0: none)
  external fun setSystemColors(colors: IntArray?, accent: Int)
  external fun saveText(): String
  external fun rows(): String
  external fun display(nowMs: Long, extraLines: Int): String
  external fun theme(): IntArray
  external fun describe(cmd: Int): String
  external fun base(): Int

  external fun doCommand(cmd: Int)
  external fun pressKey(cmd: Int)
  external fun secondOffAfterClick()
  external fun pressEnded()
  external fun pageState(): Int     // 1 = 2nd on, 2 = vec page on
  private external fun opCmds(): IntArray
  private val ops by lazy { opCmds() }
  val C_SWAP get() = ops[0]
  val C_LASTX get() = ops[1]
  val C_ROLL_DOWN get() = ops[2]
  val C_ROLL_UP get() = ops[3]
  val C_PI get() = ops[4]
  val C_DIV get() = ops[5]
  val C_MUL get() = ops[6]
  val C_SUB get() = ops[7]
  val C_ADD get() = ops[8]
  external fun holdTimer(pointerDown: Boolean, pointerOnKey: Boolean): Boolean

  external fun keyDown(key: Int, shift: Boolean, ctrl: Boolean, alt: Boolean, id: Int, repeat: Boolean): Int
  external fun keyUp(key: Int, id: Int): Int
  external fun onChar(ch: Int, shift: Boolean, ctrl: Boolean, alt: Boolean, id: Int, repeat: Boolean): Int
  external fun focusLost()

  external fun copyLevel(level: Int)
  external fun copyStack()
  external fun paste()
  external fun flipStack()
  external fun recallMemory(i: Int)
  external fun deleteMemory(i: Int)
  external fun clearMemory()
  external fun storeRegister(name: String)    // STO: X under the name
  external fun recallRegister(name: String)   // RCL: the stored value pushed
  external fun canUndo(): Boolean
  external fun canRedo(): Boolean

  external fun version(): String
  external fun byline(): String
  external fun presetNames(): String
  external fun currentPreset(): Int
  external fun applyPreset(i: Int)   // i >= 0: a preset, -1: system theme, -3: the custom theme
  external fun pasteTheme(text: String): Int   // 0: no theme found, 1: custom theme set, 2: system theme
  external fun hasCustomTheme(): Boolean
  external fun setEffects(effects: Int, rounding: Int)
  external fun stackDepth(): Int
  external fun setRowScale(pct: Int)
  external fun hasEntry(): Boolean
  external fun stackSize(): Int
  external fun setStackDepth(depth: Int)
  external fun setWide(wide: Boolean): Boolean
  external fun setFontPct(buttonPct: Int, displayPct: Int)

  // precision, vecPrecision, stickySecond, rollAll, invertRoll, roundSteps, changeCue, showBF16
  external fun calcSettings(): IntArray
  external fun setCalcSettings(values: IntArray)

  // Command ids (src/model/Commands.h)
  const val C_DIGIT = 1
  const val C_UNDO = 25
  const val C_REDO = 26
  const val C_SECOND = 27
  const val C_VEC_PAGE = 28
  const val C_ANGLE = 29
  const val C_SETTINGS = 30
  const val C_LOGO = 35
  const val C_DOT = 20
  const val C_ENTER = 21
  const val C_BACK = 24

  // Button styles (ButtonStyle)
  const val S_FN = 0
  const val S_NUM = 1
  const val S_OP = 2
  const val S_ACCENT = 3
  const val S_DANGER = 4
  const val S_LOGO = 5
  const val S_GAP = 6

  // KeyResult
  const val KEY_NOT_HANDLED = 0
  const val KEY_SWALLOW = 2
}

// --- Data parsed from the model's strings ---

private const val GS = '\u001D'
private const val RS = '\u001E'
private const val US = '\u001F'

class KeyDef(
    val label: String, val cmd: Int, val style: Int, val weight: Float, val active: Boolean, val shifted: Boolean,
    val cmd2: Int, val label2: String, val enabled: Boolean, val enabled2: Boolean,
)

// Native.rows() text (GS / RS / US separated, see jni.cpp) to key rows
fun parseRows(s: String): List<List<KeyDef>> =
    s.split(GS).map { row ->
      row.split(RS).map { k ->
        val f = k.split(US)
        KeyDef(f[0], f[1].toInt(), f[2].toInt(), f[3].toFloat(), f[4] == "1", f[5] == "1",
               f[6].toInt(), f[7], f[8] == "1", f[9] == "1")
      }
    }

class DisplayLine(
    val label: String, val text: String, val isEntry: Boolean, val inexact: Boolean,
    val exact: String, val shortText: String, val bitsVectorN: Int,
)

// Screen orientation setting (Android only): the layout follows it
const val ORIENT_AUTO = 0
const val ORIENT_PORTRAIT = 1
const val ORIENT_LANDSCAPE = 2

class DisplayState(
    val modes: String, val hlStart: Int, val hlLen: Int, val status: String, val statusIsError: Boolean,
    val cursorPos: Int, val cueValues: Boolean, val cueModes: Boolean, val redrawAfterMs: Long,
    val shifted: Boolean, val degrees: Boolean, val stackSize: Int,
    val depth: Int,     // lines the display shows; lines past it are for scrolling
    val levels: Int,    // stack levels there are to show (with the entry)
    val stackRows: Int, // rows the stack uses (at least X's)
    val lines: List<DisplayLine>,
    val memory: List<MemoryLine>,   // oldest first, drawn above the stack (the newest lowest)
    val memoryOnly: Boolean,        // 'm' held on a keyboard: only the memory shown
    val memoryGap: Int,             // empty rows kept between the stack and the memory (Settings::memoryGap)
) {
  // Display row (0 = X) of the newest memory line (UiModel::MemoryFirstRow)
  val memFirst get(): Int {
    val gap = minOf(memoryGap, maxOf(0, depth - stackRows))
    return maxOf(if (stackRows + memory.size <= depth) depth - memory.size else stackRows, stackRows + gap)
  }
  // Rows there are to show: the stack, and the memory above it
  val rows get() = if (memory.isEmpty()) levels else maxOf(levels, memFirst + memory.size)
}

class MemoryLine(val name: String, val texts: List<String>)

// Native.display() text: a header record, then one record per stack line
fun parseDisplay(s: String): DisplayState {
  val recs = s.split(RS)
  val h = recs[0].split(US)
  val memCount = h[15].toInt()
  val lines = recs.subList(1, recs.size - memCount).map { r ->
    val f = r.split(US)
    DisplayLine(f[0], f[1], f[2] == "1", f[3] == "1", f[4], f[5], f[6].toInt())
  }

  val memory = recs.takeLast(memCount).map { r -> val f = r.split(US); MemoryLine(f[0], f.drop(1).dropLast(1)) }
  return DisplayState(h[0], h[1].toInt(), h[2].toInt(), h[3], h[4] == "1", h[5].toInt(), h[6] == "1",
                      h[7] == "1", h[8].toLong(), h[9] == "1", h[10] == "1", h[11].toInt(), h[12].toInt(), h[13].toInt(),
                      h[14].toInt(), lines, memory, h[16] == "1", h[17].toInt())
}

// Theme colors (TC_… order in src/Settings.h) and the numbers after them
// Android's color correction of the theme colors, in % (100 = none).
// Phone screens tend to show the desktop's colors lighter and flatter: gamma > 100 darkens the
// midtones, contrast > 100 spreads the values away from the middle. Saturation changes the theme's
// look without editing its colors.
data class ColorCorrection(val gamma: Int = 100, val contrast: Int = 100, val saturation: Int = 100) {
  companion object {
    // This device's defaults (phone screens look flatter than the desktop's; 100 / 100 / 100 is none)
    val DEFAULT = ColorCorrection(110, 95, 100)
  }

  val none get() = gamma == 100 && contrast == 100 && saturation == 100

  // One color corrected: saturation (HSV), then gamma and contrast per channel
  fun apply(argb: Int): Int {
    if (none) return argb
    var r = ((argb shr 16) and 255) / 255f
    var g = ((argb shr 8) and 255) / 255f
    var b = (argb and 255) / 255f
    if (saturation != 100) {
      val hsv = FloatArray(3)
      android.graphics.Color.RGBToHSV((r * 255 + 0.5f).toInt(), (g * 255 + 0.5f).toInt(), (b * 255 + 0.5f).toInt(), hsv)
      hsv[1] = (hsv[1] * saturation / 100f).coerceIn(0f, 1f)
      val c = android.graphics.Color.HSVToColor(hsv)
      r = ((c shr 16) and 255) / 255f
      g = ((c shr 8) and 255) / 255f
      b = (c and 255) / 255f
    }

    fun ch(v: Float): Int {
      var x = Math.pow(v.toDouble(), gamma / 100.0)
      x = (x - 0.5) * contrast / 100.0 + 0.5
      return (x.coerceIn(0.0, 1.0) * 255 + 0.5).toInt()
    }

    return (argb and 0xFF000000.toInt()) or (ch(r) shl 16) or (ch(g) shl 8) or ch(b)
  }
}

class ThemeData(a: IntArray, cc: ColorCorrection = ColorCorrection()) {
  val c = IntArray(TC_COUNT) { cc.apply(a[it]) }
  val rounding = a[TC_COUNT]
  val effects = a[TC_COUNT + 1]
  val plainDangerKeys = a[TC_COUNT + 2] != 0
  val stackDepth = a[TC_COUNT + 3]
  val rowScale = a[TC_COUNT + 4]
  val buttonFontPct = a[TC_COUNT + 5]
  val displayFontPct = a[TC_COUNT + 6]

  companion object {
    const val BACKGROUND = 0
    const val FN_BUTTON = 1; const val FN_TEXT = 2
    const val NUM_BUTTON = 3; const val NUM_TEXT = 4
    const val OP_BUTTON = 5; const val OP_TEXT = 6
    const val ACCENT = 7; const val ACCENT_TEXT = 8
    const val DANGER = 9; const val DANGER_TEXT = 10
    const val TOGGLE = 11; const val TOGGLE_TEXT = 12
    const val DISPLAY_BG = 13; const val DISPLAY_TEXT = 14; const val DISPLAY_LABEL = 15
    const val RAD_TEXT = 16
    const val SECOND_BUTTON = 17
    const val TOP_BACKGROUND = 18
    const val ACCENT_LINE = 19
    const val DISPLAY_WARNING = 20
    const val SECOND_TEXT = 21
    const val STACK_BUTTON = 22; const val STACK_TEXT = 23
    const val DIGIT_ACCENT = 24
    const val TC_COUNT = 25
  }
}
