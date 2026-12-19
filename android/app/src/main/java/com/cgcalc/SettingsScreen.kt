package com.cgcalc

import androidx.compose.material3.OutlinedButton
import androidx.compose.ui.platform.LocalContext
import android.content.Context
import android.content.ClipboardManager
import android.os.Build
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.foundation.gestures.waitForUpOrCancellation
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.runtime.mutableStateOf
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.input.pointer.PointerEventPass
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.safeDrawing
import androidx.compose.foundation.layout.windowInsetsPadding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.FilterChip
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Slider
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.darkColorScheme
import androidx.compose.material3.lightColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.ui.platform.LocalUriHandler
import androidx.compose.ui.platform.LocalView
import androidx.core.view.WindowCompat
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextDecoration
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlin.math.roundToInt

private val KEEP_SCREEN_CHOICES = listOf(0, 1, 2, 5, 10, 15)

// Settings: Android's own ones (haptics, screen) and the theme of the shared settings.
// The calculator stays drawn under it; this covers the whole window.
@OptIn(ExperimentalLayoutApi::class)
@Composable
fun SettingsScreen(act: MainActivity) {
  // System bar icons for this screen's background; the calculator sets its own again when this closes
  val dark = act.isDark()
  val rootView = LocalView.current
  DisposableEffect(dark) {
    WindowCompat.getInsetsController(act.window, rootView).apply {
      isAppearanceLightStatusBars = !dark
      isAppearanceLightNavigationBars = !dark
    }

    onDispose { act.bump() }
  }

  val v = act.version
  val theme = remember(v, act.colorCorrection) { ThemeData(Native.theme(), act.colorCorrection) }
  val presets = remember { Native.presetNames().split('\u001F') }
  val current = remember(v) { Native.currentPreset() }
  val systemTheme = current == -1

  // (the Material You system theme has its own effects and rounding; the gray one has fixed ones)
  val shapeLocked = systemTheme && !hasMaterialYou()
  fun setShape(e: Int, r: Int) = if (systemTheme) act.updateSystemShape(e, r) else Native.setEffects(e, r)

  // Peek: while a slider is dragged or a theme is held, only that control stays (on a translucent
  // patch) and the calculator shows through, to see the change on it
  var peek by remember { mutableStateOf<String?>(null) }

  MaterialTheme(colorScheme = if (dark) darkColorScheme() else lightColorScheme()) {
    val bg = MaterialTheme.colorScheme.background

    // What a control (id) or other content (null) looks like while peeking
    fun item(id: String?): Modifier = when (peek) {
      null -> Modifier
      id -> Modifier.background(bg.copy(alpha = 0.85f), RoundedCornerShape(12.dp))
      else -> Modifier.alpha(0f)
    }

    // Holding a theme chip shows that theme on the calculator
    fun Modifier.holdPeek(id: String, onHold: () -> Unit) = pointerInput(id) {
      awaitEachGesture {
        awaitFirstDown(requireUnconsumed = false, pass = PointerEventPass.Initial)
        val up = withTimeoutOrNull(200) { waitForUpOrCancellation(PointerEventPass.Initial) }
        if (up == null) {
          onHold()
          peek = id
          waitForUpOrCancellation(PointerEventPass.Initial)
          peek = null
        }
      }
    }

    // A slider shows the calculator while it is dragged
    @Composable
    fun PeekSlider(id: String, label: String, value: Float, range: ClosedFloatingPointRange<Float>,
                   enabled: Boolean = true, onChange: (Float) -> Unit) {
      Column(item(id).padding(horizontal = 4.dp)) {
        Label(label, enabled)
        SliderRow(null, value, range, 0, enabled = enabled,
                  onChange = { peek = id; onChange(it) }, onDone = { peek = null })
      }
    }

    Column(
        Modifier.fillMaxSize().background(if (peek == null) bg else Color.Transparent)
            // (touches don't fall through to the calculator's keys under this screen)
            .pointerInput(Unit) { awaitPointerEventScope { while (true) awaitPointerEvent() } }
            .windowInsetsPadding(WindowInsets.safeDrawing)
    ) {
      Row(item(null).fillMaxWidth().padding(8.dp), verticalAlignment = Alignment.CenterVertically) {
        Text("Settings", fontSize = 22.sp, fontWeight = FontWeight.Bold, color = MaterialTheme.colorScheme.onBackground,
             modifier = Modifier.weight(1f).padding(start = 8.dp))
        TextButton(onClick = { act.settingsOpen = false }) { Text("Done") }
      }

      HorizontalDivider(item(null))
      Column(Modifier.verticalScroll(rememberScrollState()).padding(16.dp)) {
        Column(item(null)) {
          Section("Haptic feedback")

          // Vibration length in milliseconds: phones differ a lot in how a given length feels
          var haptic by remember { mutableFloatStateOf(act.hapticMs.toFloat()) }
          SliderRow(if (haptic.roundToInt() == 0) "off" else "${haptic.roundToInt()} ms",
                    haptic, 0f..60f, 0,
                    onChange = { haptic = it },
                    onDone = { act.updateHapticMs(haptic.roundToInt()); act.haptic(force = true) })
          Note("Vibration length of a key press. Holding a key gives a second pulse when it does something " +
               "(arguments kept, modes reset).")

          Section("Keep screen on")
          FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            for (m in KEEP_SCREEN_CHOICES)
              FilterChip(selected = act.keepScreenMin == m, onClick = { act.updateKeepScreenMin(m) },
                         label = { Text(if (m == 0) "off" else "$m min") })
          }

          Note("The screen stays on this long after the last touch or key.")

          Section("Orientation")
          FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            for ((o, name) in listOf(ORIENT_AUTO to "Auto", ORIENT_PORTRAIT to "Portrait", ORIENT_LANDSCAPE to "Landscape"))
              FilterChip(selected = act.orientation == o, onClick = { act.updateOrientation(o) },
                         label = { Text(name) })
          }

          Note("Landscape puts the display and the upper rows on the left, the enter and digit rows on the " +
               "right. Auto turns with the device and uses it when the screen is clearly wider than tall.")

          Section("Calculator")

          // (the shared ini's settings, as in the desktop's settings dialog)
          var cs by remember { mutableStateOf(Native.calcSettings().toList()) }
          fun set(i: Int, value: Int) {
            cs = cs.toMutableList().also { it[i] = value }
            Native.setCalcSettings(cs.toIntArray())
            act.bump()
          }

          Label("Precision: ${cs[0]} digits")
          SliderRow(null, cs[0].toFloat(), 3f..17f, 13, onChange = { set(0, it.roundToInt()) }, onDone = {})
          Note("Significant digits shown for decimal numbers. Only the display is rounded, not the values.")
          Label("Vector precision: ${cs[1]} digits")
          SliderRow(null, cs[1].toFloat(), 3f..17f, 13, onChange = { set(1, it.roundToInt()) }, onDone = {})
          Note("Used instead for a vector whose line would get too small to read.")
          SwitchRow("2nd stays on", "When off, 2nd turns off after one function.", cs[2] != 0) { set(2, if (it) 1 else 0) }
          SwitchRow("Roll whole stack", "When off, ↑ / ↓ roll only the visible lines.", cs[3] != 0) { set(3, if (it) 1 else 0) }
          SwitchRow("Invert rolling", "↑ / ↓ roll the other way, as if a cursor moved over the stack.", cs[4] != 0) { set(4, if (it) 1 else 0) }
          SwitchRow("Round every step in float modes", "Multi-step functions round each intermediate result (GPU style).", cs[5] != 0) { set(5, if (it) 1 else 0) }
          SwitchRow("Change cue", "Display text that changed fades briefly, so a change is easy to notice.", cs[6] != 0) { set(6, if (it) 1 else 0) }
          SwitchRow("Show bf16 button", "Adds a bf16 (bfloat16) button to the float mode row.", cs[7] != 0) { set(7, if (it) 1 else 0) }
          Label("Memory gap lines: ${cs[8]}")
          SliderRow(null, cs[8].coerceAtMost(16).toFloat(), 0f..16f, 15, onChange = { set(8, it.roundToInt()) }, onDone = {})
          Note("Empty stack lines always kept between the stack and the memory lines, at most the empty lines " +
               "on the display: a big number keeps the memory just above it, scroll up to see it.")

          Section("Layout")
        }

        var rowScale by remember(v) { mutableFloatStateOf(theme.rowScale.toFloat()) }
        PeekSlider("rows", "Upper button rows: ${rowScale.roundToInt()} %", rowScale, 50f..100f) {
          rowScale = it; Native.setRowScale(it.roundToInt()); act.bump()
        }

        Column(item(null)) {
          Note("Height of the rows above the enter row, of a digit row's height.")
        }

        var buttonFont by remember(v) { mutableFloatStateOf(theme.buttonFontPct.toFloat()) }
        var displayFont by remember(v) { mutableFloatStateOf(theme.displayFontPct.toFloat()) }
        PeekSlider("buttonFont", "Button font: ${buttonFont.roundToInt()} %", buttonFont, 50f..200f) {
          buttonFont = it; Native.setFontPct(it.roundToInt(), displayFont.roundToInt()); act.bump()
        }

        PeekSlider("displayFont", "Display font: ${displayFont.roundToInt()} %", displayFont, 50f..200f) {
          displayFont = it; Native.setFontPct(buttonFont.roundToInt(), it.roundToInt()); act.bump()
        }

        Column(item(null)) {
          Note("Text size of the keys and of the stack lines (148 % is the display's default). " +
               "The display font also sizes the stack lines.")
          Section("Theme")
        }

        FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
          FilterChip(selected = systemTheme, onClick = { Native.applyPreset(-1); act.bump() },
                     label = { Text(if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) "System (Material You)" else "System (light / dark)") },
                     modifier = item("theme-1").holdPeek("theme-1") { Native.applyPreset(-1); act.bump() })
          for ((i, name) in presets.withIndex())
            FilterChip(selected = current == i, onClick = { Native.applyPreset(i); act.bump() },
                       label = { Text(name) },
                       modifier = item("theme$i").holdPeek("theme$i") { Native.applyPreset(i); act.bump() })

          // A theme pasted from a desktop cgCalc.ini (shown once there is one)
          if (remember(v) { Native.hasCustomTheme() })
            FilterChip(selected = current == -3, onClick = { Native.applyPreset(-3); act.bump() },
                       label = { Text("Custom") },
                       modifier = item("theme-3").holdPeek("theme-3") { Native.applyPreset(-3); act.bump() })
        }

        Note("Hold a theme to see it on the calculator.", item(null))

        // Paste a [Theme] section copied from the desktop version's cgCalc.ini: it becomes the custom theme
        var pasteNote by remember { mutableStateOf("") }
        val context = LocalContext.current
        Column(item(null)) {
          OutlinedButton(onClick = {
            val cm = context.getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager
            val text = cm.primaryClip?.takeIf { it.itemCount > 0 }?.getItemAt(0)?.coerceToText(context)?.toString() ?: ""
            pasteNote = when (Native.pasteTheme(text)) {
              1 -> "custom theme set"
              2 -> "that is the system theme: chosen"
              else -> "no theme in the clipboard (copy the [Theme] section of a desktop cgCalc.ini)"
            }
            act.bump()
          }, modifier = Modifier.padding(top = 4.dp)) { Text("Paste theme") }
          if (pasteNote.isNotEmpty()) Note(pasteNote)
        }

        var effects by remember(v) { mutableFloatStateOf(theme.effects.toFloat()) }
        var rounding by remember(v) { mutableFloatStateOf(theme.rounding.toFloat()) }
        Spacer(Modifier.height(8.dp))
        PeekSlider("effects", "Effects: ${effects.roundToInt()} %", effects, 0f..100f, !shapeLocked) {
          effects = it; setShape(it.roundToInt(), rounding.roundToInt()); act.bump()
        }

        PeekSlider("rounding", "Rounding: ${rounding.roundToInt()} %", rounding, 0f..150f, !shapeLocked) {
          rounding = it; setShape(effects.roundToInt(), it.roundToInt()); act.bump()
        }

        if (shapeLocked) Note("The system theme has fixed effects; pick a theme to change them.", item(null))

        Column(item(null)) { Section("Color correction") }
        val cc = act.colorCorrection
        PeekSlider("gamma", "Gamma: ${"%.2f".format(cc.gamma / 100f)}", cc.gamma.toFloat(), 70f..160f) {
          act.updateColorCorrection(cc.copy(gamma = it.roundToInt()))
        }

        PeekSlider("contrast", "Contrast: ${"%.2f".format(cc.contrast / 100f)}", cc.contrast.toFloat(), 80f..140f) {
          act.updateColorCorrection(cc.copy(contrast = it.roundToInt()))
        }

        PeekSlider("saturation", "Saturation: ${cc.saturation} %", cc.saturation.toFloat(), 0f..200f) {
          act.updateColorCorrection(cc.copy(saturation = it.roundToInt()))
        }

        Column(item(null)) {
          Row(verticalAlignment = Alignment.CenterVertically) {
            Note("Applied to all theme colors on this device. Defaults: 1.10, 0.95, 100 %; " +
                 "1.00, 1.00, 100 % is none (as on the desktop).", Modifier.weight(1f))
            TextButton(onClick = { act.updateColorCorrection(ColorCorrection.DEFAULT) }) { Text("Defaults") }
          }

          ColorPreview(theme)

          Spacer(Modifier.height(24.dp))
          Text(Native.byline(), color = MaterialTheme.colorScheme.onSurface, fontSize = 13.sp,
               modifier = Modifier.clickable { act.showHelp() })
          val uri = LocalUriHandler.current
          Text("www.kegetys.fi/cgCalc", color = MaterialTheme.colorScheme.primary, fontSize = 13.sp,
               textDecoration = TextDecoration.Underline,
               modifier = Modifier.padding(top = 4.dp).clickable { uri.openUri("https://www.kegetys.fi/cgCalc") })
        }
      }
    }
  }
}

// The theme's main colors as corrected, to compare while adjusting
@Composable
private fun ColorPreview(t: ThemeData) {
  val idx = listOf(ThemeData.TOP_BACKGROUND, ThemeData.DISPLAY_BG, ThemeData.BACKGROUND, ThemeData.FN_BUTTON,
                   ThemeData.NUM_BUTTON, ThemeData.OP_BUTTON, ThemeData.ACCENT, ThemeData.DANGER)
  Row(Modifier.fillMaxWidth().padding(top = 8.dp).height(28.dp)) {
    for (i in idx) Box(Modifier.weight(1f).fillMaxHeight().background(Color(t.c[i])))
  }
}

// A switch with its title and a note under it; the whole row toggles it
@Composable
private fun SwitchRow(title: String, note: String, checked: Boolean, onChange: (Boolean) -> Unit) {
  Row(Modifier.fillMaxWidth().clickable { onChange(!checked) }.padding(vertical = 4.dp),
      verticalAlignment = Alignment.CenterVertically) {
    Column(Modifier.weight(1f)) {
      Text(title, color = MaterialTheme.colorScheme.onBackground)
      Text(note, fontSize = 13.sp, color = MaterialTheme.colorScheme.onSurfaceVariant)
    }

    Switch(checked = checked, onCheckedChange = onChange)
  }
}

// Small layout helpers of the settings screen
@Composable
private fun Section(title: String) {
  Spacer(Modifier.height(16.dp))
  Text(title, fontSize = 17.sp, fontWeight = FontWeight.Bold, color = MaterialTheme.colorScheme.primary)
  Spacer(Modifier.height(4.dp))
}

@Composable
private fun Label(text: String, enabled: Boolean = true) {
  Text(text, color = MaterialTheme.colorScheme.onBackground.copy(alpha = if (enabled) 1f else 0.4f))
}

@Composable
private fun Note(text: String, modifier: Modifier = Modifier) {
  Text(text, fontSize = 13.sp, color = MaterialTheme.colorScheme.onSurfaceVariant, modifier = modifier.padding(top = 4.dp))
}

@Composable
private fun SliderRow(label: String?, value: Float, range: ClosedFloatingPointRange<Float>, steps: Int,
                      enabled: Boolean = true, onChange: (Float) -> Unit, onDone: () -> Unit) {
  Row(verticalAlignment = Alignment.CenterVertically) {
    Slider(value = value, onValueChange = onChange, onValueChangeFinished = onDone, valueRange = range, steps = steps,
           enabled = enabled, modifier = Modifier.weight(1f))
    if (label != null)
      Text(label, color = MaterialTheme.colorScheme.onBackground, modifier = Modifier.padding(start = 12.dp))
  }
}
