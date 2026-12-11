package com.cgcalc

import android.content.Context
import android.os.Build
import androidx.compose.material3.ColorScheme
import androidx.compose.material3.dynamicDarkColorScheme
import androidx.compose.material3.dynamicLightColorScheme
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.toArgb

// The "System" theme on Android 12+: Material You colors (from the wallpaper) in place of the
// Windows-style grays, in the style of a Material calculator. Older Android
// versions keep the gray system theme. (cgCalc VFD keeps its own display colors on Android: no accent.)
// effects, rounding: the user's own (Android-only settings; flat and square by default)
fun hasMaterialYou() = Build.VERSION.SDK_INT >= Build.VERSION_CODES.S

// The system theme to the model: Material You colors on Android 12+, otherwise null (Windows-style grays)
fun applySystemColors(context: Context, dark: Boolean, effects: Int, rounding: Int) {
  if (!hasMaterialYou()) { Native.setSystemColors(null, 0); return }

  val s = if (dark) dynamicDarkColorScheme(context) else dynamicLightColorScheme(context)
  Native.setSystemColors(materialTheme(s, effects, rounding), 0)
}

// Theme colors (ThemeData order), then effects and rounding
private fun materialTheme(s: ColorScheme, effects: Int, rounding: Int): IntArray {
  val c = arrayOfNulls<Color>(ThemeData.DIGIT_ACCENT + 1)
  c[ThemeData.BACKGROUND] = s.surfaceContainer
  c[ThemeData.FN_BUTTON] = s.surfaceContainerHigh;        c[ThemeData.FN_TEXT] = s.onSurface
  c[ThemeData.NUM_BUTTON] = s.surfaceContainerHighest;    c[ThemeData.NUM_TEXT] = s.onSurface
  c[ThemeData.OP_BUTTON] = s.secondaryContainer;          c[ThemeData.OP_TEXT] = s.onSecondaryContainer
  c[ThemeData.ACCENT] = s.primary;                        c[ThemeData.ACCENT_TEXT] = s.onPrimary
  c[ThemeData.DANGER] = s.tertiaryContainer;              c[ThemeData.DANGER_TEXT] = s.onTertiaryContainer
  c[ThemeData.TOGGLE] = s.primaryContainer;               c[ThemeData.TOGGLE_TEXT] = s.onPrimaryContainer
  c[ThemeData.DISPLAY_BG] = s.surface
  c[ThemeData.DISPLAY_TEXT] = s.onSurface
  c[ThemeData.DISPLAY_LABEL] = s.onSurfaceVariant
  c[ThemeData.RAD_TEXT] = s.tertiary
  c[ThemeData.SECOND_BUTTON] = s.tertiaryContainer
  c[ThemeData.SECOND_TEXT] = s.onTertiaryContainer
  c[ThemeData.TOP_BACKGROUND] = s.surface
  c[ThemeData.ACCENT_LINE] = s.surfaceContainer          // (= background: no line)
  c[ThemeData.DISPLAY_WARNING] = s.error
  c[ThemeData.STACK_BUTTON] = s.surfaceContainerHigh;     c[ThemeData.STACK_TEXT] = s.primary
  c[ThemeData.DIGIT_ACCENT] = s.surfaceContainerHighest   // (= digit button: none)
  return IntArray(c.size + 2) { i ->
    when (i) {
      c.size -> effects
      c.size + 1 -> rounding
      else -> c[i]!!.toArgb()
    }
  }
}
