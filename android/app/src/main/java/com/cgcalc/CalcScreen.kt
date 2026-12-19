package com.cgcalc

import android.os.SystemClock
import android.view.HapticFeedbackConstants
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.animation.core.animate
import androidx.compose.foundation.gestures.Orientation
import androidx.compose.foundation.gestures.detectHorizontalDragGestures
import androidx.compose.foundation.gestures.rememberScrollableState
import androidx.compose.foundation.gestures.scrollable
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.displayCutout
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.width
import androidx.compose.ui.Alignment
import androidx.compose.ui.platform.LocalLayoutDirection
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.safeDrawing
import androidx.compose.foundation.layout.tappableElement
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.windowInsetsPadding
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.darkColorScheme
import androidx.compose.material3.lightColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.SideEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Rect
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.geometry.RoundRect
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.PathFillType
import androidx.compose.ui.graphics.PathOperation
import androidx.compose.ui.graphics.ShaderBrush
import androidx.compose.ui.graphics.toArgb
import androidx.compose.ui.text.font.FontStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.drawscope.clipRect
import androidx.compose.ui.graphics.drawscope.withTransform
import androidx.compose.ui.graphics.Matrix
import androidx.compose.ui.graphics.lerp
import androidx.compose.ui.input.pointer.PointerType
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalView
import androidx.compose.ui.text.AnnotatedString
import androidx.compose.ui.text.SpanStyle
import androidx.compose.ui.text.TextLayoutResult
import androidx.compose.ui.text.TextMeasurer
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.drawText
import androidx.compose.ui.text.rememberTextMeasurer
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.dp
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Surface
import androidx.compose.ui.input.pointer.PointerEventPass
import androidx.compose.ui.input.pointer.PointerEventType
import androidx.compose.ui.input.pointer.isSecondaryPressed
import androidx.compose.ui.unit.DpOffset
import androidx.compose.ui.unit.IntRect
import androidx.compose.ui.unit.IntSize
import androidx.compose.ui.unit.LayoutDirection
import androidx.compose.ui.unit.sp
import androidx.compose.ui.window.Popup
import androidx.compose.ui.window.PopupPositionProvider
import androidx.core.view.WindowCompat
import kotlinx.coroutines.delay
import kotlin.math.abs
import kotlin.math.ceil
import kotlin.math.floor
import kotlin.math.hypot
import kotlin.math.max
import kotlin.math.min
import kotlin.math.round
import kotlin.math.roundToInt

// One key on the screen (both halves of a split key are buttons of their own)
class Btn(
    val rc: Rect, val full: Rect, val label: String, val cmd: Int, val style: Int,
    val active: Boolean, val shifted: Boolean, val enabled: Boolean, val split: Int,
    val otherLabel: String = "",    // upper / lower half: the other half's label (both get one size)
    val upper: Boolean = false,     // in the rows above the digit block (2nd … enter): stronger effects
)

// keyTop: where the top background changes to the keypad background; handle: the bar there for
// dragging the stack depth, handleHit: where a drag on it starts
class Layout(val buttons: List<Btn>, val display: Rect, val unit: Float, val keyTop: Float,
             val handle: Rect, val handleHit: Rect, val margin: Float, val marginX: Float, val bottomRows: Float, val keysLeft: Float, val keysRight: Float,
             val keysBottom: Float,
             // Landscape: display and upper rows on the left, enter and digit rows on the right
             // (colX: middle of the gap between the columns, keysTop: top of the right column)
             val wide: Boolean = false, val colX: Float = 0f, val keysTop: Float = 0f,
             // Portrait on a wide screen: everything is in a column contentLeft..contentRight, black
             // beside it (0, 0: the whole width)
             val contentLeft: Float = 0f, val contentRight: Float = 0f) {
  val narrow get() = contentRight > contentLeft

  // The same layout moved right by dx, in a column of its width
  fun shifted(dx: Float, width: Float): Layout {
    fun Rect.mv() = translate(dx, 0f)
    return Layout(buttons.map { Btn(it.rc.mv(), it.full.mv(), it.label, it.cmd, it.style, it.active, it.shifted, it.enabled, it.split, it.otherLabel, it.upper) },
                  display.mv(), unit, keyTop, handle.mv(), handleHit.mv(), margin, marginX, bottomRows,
                  keysLeft + dx, keysRight + dx, keysBottom, wide, colX + dx, keysTop, dx, dx + width)
  }
}

// Keys get at most this wide for their height (a weight-1 key of the digit rows): on a wide screen
// (a foldable opened) the keypad keeps its shape in the middle, the display as wide, black beside them
private const val MAX_KEY_ASPECT = 1.7f

// ... and at least this wide, as far as narrower gaps between them allow
private const val KEY_ASPECT = 1.0f
private const val MIN_HGAP = 0.35f

// The handle's zone between the display and the keys, in key rows
private const val HANDLE_ROWS = 0.22f

// Cursor drag on the display: one step per this much, in key rows
private const val CURSOR_STEP_ROWS = 0.38f
private const val KEY_LEFT = 0x100
private const val KEY_RIGHT = 0x101

// Empty background under the keypad frame, in key rows
private const val BOTTOM_ROWS = 0.09f

// The keypad's side margins (and the accent line in them), of the normal margin
private const val SIDE_MARGIN = 0.75f

// Space above the display, of the margin (the desktop has its drag handle there: here it is under the display)
private const val TOP_MARGIN = 0.3f
const val MAX_STACK_DEPTH = 12

// Dragging the handle
class DragState {
  var pointerId = -1L
  var startY = 0f
  var startDepth = 0
  var linePx = 1f
}

// The undo | redo key, anywhere on it: a short press undoes (at release), a long press redoes (when
// it has been held long enough). Drawn split as before: the half that will act looks pressed.
// The same for the landscape x⇄y / LASTx key (shortCmd / longCmd).
class UndoPress {
  var shortCmd = 0
  var longCmd = 0
  var pointerId = -1L
  var redone = false
  var onKey = true
  var key = Rect.Zero
  var undoIdx = -1
  var redoIdx = -1
}

private const val DISPLAY_STATUS_ROWS = 0.45f
private const val DISPLAY_LINE_ROWS = 0.6f * 1.12f
private const val CUE_ALPHA = 0.85f
private const val TOOLTIP_DELAY_MS = 1000L    // (as on the desktop)
private val VERSION by lazy { Native.version() }

// Stack line height scale from the display font size (smaller fonts shrink the lines less)
private fun lineScale(t: ThemeData): Float {
  val f = t.displayFontPct / 148f
  return if (f >= 1f) f else 1f - 0.6f * (1f - f)
}

// Auto orientation: the landscape layout for windows this much wider than tall
private const val WIDE_ASPECT = 1.2f

// Landscape: the margin under the keys, of the normal margin, and the empty strip under that, of BOTTOM_ROWS
private const val WIDE_BOTTOM_MARGIN = 0.75f
private const val WIDE_BOTTOM_ROWS = 0.3f

// Portrait layout: the display on top, the keypad rows under it. The row heights follow the
// desktop (src/desktop/DesktopView.cpp), but this is Android's own code: change it freely.
// navButtons: the system's button bar (back, home …) is under the window: no extra bottom strip.
// orientation: ORIENT_AUTO (landscape layout for a wide window), _PORTRAIT or _LANDSCAPE.
fun buildLayout(rows: List<List<KeyDef>>, base: Int, t: ThemeData, w: Float, h: Float, navButtons: Boolean,
                orientation: Int = ORIENT_AUTO, dpPx: Float = 1f): Layout {
  val bottomRows = if (navButtons) 0f else BOTTOM_ROWS
  val rk = min(1f, t.rounding / 100f)
  val gapR = 0.03f + 0.11f * rk
  val marginR = 0.24f * (0.35f + 0.65f * rk)
  val upper = t.rowScale / 100f
  val top = max(0.42f, upper * upper)
  val firstDigitRow = rows.size - 4

  // ("Upper button rows" scales the rows above the enter row; unlike the desktop the enter row
  // stays as tall as the digit rows)
  val enterRow = firstDigitRow - 1
  fun rowH(i: Int) = if (i <= 1) top else if (i < enterRow) upper else 1f
  val dispRows = DISPLAY_STATUS_ROWS + t.stackDepth * DISPLAY_LINE_ROWS * lineScale(t)
  val wide = if (orientation == ORIENT_AUTO) w > h * WIDE_ASPECT else orientation == ORIENT_LANDSCAPE
  if (wide && enterRow > 0) {
    // Landscape: the upper rows under the display on the left, the enter and digit rows on the
    // right, all equally tall there. The display's share is sized for 4 stack lines whatever the
    // line count (as on the desktop): more lines just get smaller.
    val lineRows = DISPLAY_LINE_ROWS * lineScale(t)

    // Less room under the keys (and the accent line) than in portrait
    val bottomW = bottomRows * WIDE_BOTTOM_ROWS
    var leftSum = (WIDE_BOTTOM_MARGIN + TOP_MARGIN + 0.25f) * marginR + DISPLAY_STATUS_ROWS + 4 * lineRows + HANDLE_ROWS +
                  enterRow * gapR + bottomW
    for (i in 0 until enterRow) leftSum += rowH(i)
    val rightCount = rows.size - enterRow
    val rightSum = (1 + WIDE_BOTTOM_MARGIN) * marginR + rightCount + (rightCount - 1) * gapR + bottomW
    val u = min(h / leftSum, h / rightSum)
    val gap = u * gapR
    val m = u * marginR
    val mx = m * SIDE_MARGIN
    val keysBottom = h - m * WIDE_BOTTOM_MARGIN - bottomW * u

    // Two equally wide columns with a margin-wide gap
    val lx0 = mx
    val rx1 = w - mx
    val half = (rx1 - lx0 - m) * 0.5f
    val lx1 = lx0 + half
    val rx0 = lx1 + m
    val buttons = ArrayList<Btn>()
    var rowsH = gap * (enterRow - 1)
    for (i in 0 until enterRow) rowsH += u * rowH(i)
    var y = keysBottom - rowsH
    val hz = u * HANDLE_ROWS
    val display = Rect(lx0 - m * 0.15f, m * TOP_MARGIN, lx1 + m * 0.15f, y - gap - hz)
    val keyTop = display.bottom + (gap + hz) * 0.5f
    val cx = (display.left + display.right) * 0.5f
    val hw = u * 0.5f
    val th = max(2f, u * 0.05f)
    val handle = Rect(cx - hw, keyTop - th * 0.5f, cx + hw, keyTop + th * 0.5f)
    val handleHit = Rect(cx - u * 1.6f, display.bottom, cx + u * 1.6f, y + gap)
    for (i in 0 until enterRow) {
      val rh = u * rowH(i)
      placeRow(rows[i], lx0, lx1, y, rh, gap, buttons, upper = true)
      y += rh + gap
    }

    // The accent line over the right block level with the top of the display's background (the
    // window's top), the keys as far under it as elsewhere
    val keysTop = accentSideW(u, dpPx) * 0.5f + m - accentInsetY(u, m, rk, dpPx)
    val rh = (keysBottom - keysTop - gap * (rightCount - 1)) / rightCount

    // The enter row here: backspace, EE, ± over the first three digit-block columns, enter wide
    // from the 9 column to the edge. LASTx moves onto the x⇄y key (its lower half, long press).
    val enterKeys = rows[enterRow]
    val lastX = enterKeys.firstOrNull { it.cmd == Native.C_LASTX }
    val back = enterKeys.firstOrNull { it.cmd == Native.C_BACK }
    val enter = enterKeys.firstOrNull { it.cmd == Native.C_ENTER }
    val others = enterKeys.filter { it !== lastX && it !== back && it !== enter }

    // (the digit block's columns from its second row: no split keys there)
    val colRow = firstDigitRow + 1
    val custom = lastX != null && back != null && enter != null && others.size == 2 && colRow < rows.size
    y = keysTop
    for (i in enterRow until rows.size) {
      val r = rh
      if (custom && i == enterRow) {
        // The digit block's columns
        val cols = ArrayList<Btn>()
        placeRow(rows[colRow], rx0, rx1, y, r, gap, cols)
        val xs = cols.map { it.full }.distinct()
        fun one(k: KeyDef, x0: Float, x1: Float) = placeRow(listOf(k), x0, x1, y, r, gap, buttons, upper = true)
        one(back!!, xs[0].left, xs[0].right)
        one(others[0], xs[1].left, xs[1].right)
        one(others[1], xs[2].left, xs[2].right)
        one(enter!!, xs[3].left, rx1)
      } else if (custom) {
        val row = rows[i].map { k ->
          if (k.cmd == Native.C_SWAP && k.cmd2 == 0)
            KeyDef(k.label, k.cmd, k.style, k.weight, k.active, k.shifted, lastX!!.cmd, lastX.label, k.enabled, lastX.enabled)
          else k
        }

        placeRow(row, rx0, rx1, y, r, gap, buttons, i < firstDigitRow)
      } else {
        placeRow(rows[i], rx0, rx1, y, r, gap, buttons, i < firstDigitRow)
      }

      y += r + gap
    }

    // x⇄y over LASTx: the halves one above the other
    if (custom) for (j in buttons.indices) {
      val o = buttons[j]
      if (!(o.split == 0 && o.cmd == Native.C_SWAP) && !(o.split == 1 && o.cmd == Native.C_LASTX)) continue
      val f = o.full
      val mid = (f.top + f.bottom) * 0.5f
      val rc = if (o.split == 0) Rect(f.left, f.top, f.right, mid) else Rect(f.left, mid, f.right, f.bottom)
      val other = if (o.split == 0) lastX!!.label else buttons.first { (it.split == 0 || it.split == 2) && it.cmd == Native.C_SWAP }.label
      buttons[j] = Btn(rc, f, o.label, o.cmd, o.style, o.active, o.shifted, o.enabled, o.split + 2, other, o.upper)
    }

    return Layout(buttons, display, u, keyTop, handle, handleHit, m, mx, bottomW, lx0, rx1, keysBottom,
                  wide = true, colX = (lx1 + rx0) * 0.5f, keysTop = keysTop)
  }

  var sum = 0f
  for (i in 0 until firstDigitRow) sum += rowH(i)
  sum += 4f
  val gaps = (firstDigitRow + 4).toFloat()   // display-to-keys gap + between rows
  val u = h / ((1 + TOP_MARGIN + 0.25f) * marginR + dispRows + sum + gapR * gaps + HANDLE_ROWS + bottomRows)
  val gap = u * gapR
  val m = u * marginR
  val mx = m * SIDE_MARGIN

  // (the display is a bit taller than its rows, as on the desktop)
  val display = Rect(m * 0.4f, m * TOP_MARGIN, w - m * 0.4f, m * (TOP_MARGIN + 0.25f) + dispRows * u)
  val buttons = ArrayList<Btn>()
  val hz = u * HANDLE_ROWS
  var y = display.bottom + gap + hz

  // (a bit above the middle of the gap: less top background under the display)
  val keyTop = display.bottom + (gap + hz) * 0.4f
  val hw = u * 0.5f
  val th = max(2f, u * 0.05f)
  val handle = Rect(w * 0.5f - hw, keyTop - th * 0.5f, w * 0.5f + hw, keyTop + th * 0.5f)
  val digitCols = rows.last().sumOf { it.weight.toDouble() }.toFloat()

  // A tall, narrow screen: high rounding makes wide gaps (they follow the row height) and the keys
  // thin strips. Then the gaps between the keys get narrower (down to MIN_HGAP of their size)
  // until the keys are about KEY_ASPECT wide for their height. The margins stay: the accent line
  // keeps its distance from the keys.
  var hGap = gap
  val need = KEY_ASPECT * u * digitCols - (w - 2 * mx - gap * (digitCols - 1))
  if (need > 0) {
    val avail = gap * (digitCols - 1) * (1 - MIN_HGAP)
    val r = (need / avail).coerceIn(0f, 1f)
    hGap = gap * (1 - r * (1 - MIN_HGAP))
  }

  val kw = min(w - 2 * mx, digitCols * MAX_KEY_ASPECT * u + hGap * (digitCols - 1))

  // Keys capped: the whole layout in a column as wide as the keypad (with its margins), centered
  val cw = kw + 2 * mx
  if (cw < w - 1f)
    return buildLayout(rows, base, t, cw, h, navButtons, ORIENT_PORTRAIT).shifted((w - cw) * 0.5f, cw)
  val kx0 = (w - kw) * 0.5f
  val kx1 = kx0 + kw
  val handleHit = Rect(w * 0.5f - u * 1.6f, display.bottom, w * 0.5f + u * 1.6f, y + gap)

  for ((i, row) in rows.withIndex()) {
    val rh = u * rowH(i)
    placeRow(row, kx0, kx1, y, rh, hGap, buttons, i < firstDigitRow)
    y += rh + gap
  }

  return Layout(buttons, display, u, keyTop, handle, handleHit, m, mx, bottomRows, kx0, kx1, y - gap)
}

// One row of keys between x0 and x1, widths by weight; split keys become two Btns
private fun placeRow(row: List<KeyDef>, x0In: Float, x1In: Float, y: Float, rh: Float, gap: Float, out: MutableList<Btn>,
                     upper: Boolean = false) {
  var x0 = x0In
  var x1 = x1In
  var first = 0

  // Logo row: the logo takes the place of the dec key below it, the other keys line up with hex..bin
  if (row.isNotEmpty() && row[0].style == Native.S_LOGO) {
    val quarter = (x1 - x0 - gap * 3) * 0.25f
    val r = Rect(x0, y, x0 + quarter, y + rh)
    out.add(Btn(r, r, row[0].label, row[0].cmd, Native.S_LOGO, false, false, true, -1, upper = upper))
    val inset = gap * 0.75f
    x0 += quarter + gap + inset
    x1 -= inset
    first = 1
  }

  var total = 0f
  for (i in first until row.size) total += row[i].weight
  val col = (x1 - x0 - gap * (total - 1)) / total
  var x = x0
  for (i in first until row.size) {
    val k = row[i]
    val bw = col * k.weight + gap * (k.weight - 1)
    if (k.style == Native.S_GAP) { x += bw + gap; continue }

    val full = Rect(x, y, x + bw, y + rh)
    if (k.cmd2 != 0) {
      val mid = x + bw * 0.5f
      out.add(Btn(Rect(x, y, mid, y + rh), full, k.label, k.cmd, k.style, false, false, k.enabled, 0, upper = upper))
      out.add(Btn(Rect(mid, y, x + bw, y + rh), full, k.label2, k.cmd2, k.style, false, false, k.enabled2, 1, upper = upper))
    } else {
      out.add(Btn(full, full, k.label, k.cmd, k.style, k.active, k.shifted, k.enabled, -1, upper = upper))
    }

    x += bw + gap
  }
}

private fun mix(a: Color, b: Color, t: Float) = lerp(a, b, t)

// A key's corner radius per its smaller side. Rounding over 100 % rounds only the keys more: at
// 150 % they are pills (the display, gaps and margins stay as at 100 %).
private fun keyRadiusK(rounding: Int) =
    if (rounding <= 100) 0.16f * rounding / 100f else 0.16f + (0.5f - 0.16f) * min(1f, (rounding - 100) / 50f)

// The calculator: layout, drawing on a Canvas and all pointer input (touch, mouse, slides from 2nd / vec)
@Composable
fun CalcScreen(act: MainActivity) {
  val v = act.version
  val rows = remember(v) { parseRows(Native.rows()) }
  val theme = remember(v, act.colorCorrection) { ThemeData(Native.theme(), act.colorCorrection) }
  val base = remember(v) { Native.base() }

  // Stack scroll (a vertical drag on the display): pixels the lines are moved down, to see the
  // levels above the display's depth. extraLines: the lines past the depth that are needed for it.
  var scrollPx by remember { mutableFloatStateOf(0f) }
  var extraLines by remember { mutableIntStateOf(0) }
  val disp = remember(v, extraLines) { parseDisplay(Native.display(SystemClock.uptimeMillis(), extraLines)) }

  // Any change to what the display shows (a key, a command) scrolls back to X
  val shownSig = remember(disp) { disp.levels.toString() + "/" + disp.memory.size + disp.lines.take(disp.depth).joinToString("|") { it.text } }
  LaunchedEffect(shownSig) {
    if (scrollPx > 0f) animate(scrollPx, 0f) { x, _ -> scrollPx = x }
  }

  // The change cue fades out: draw again when it ends
  LaunchedEffect(v, disp.redrawAfterMs) {
    if (disp.redrawAfterMs >= 0) { delay(max(1L, disp.redrawAfterMs)); act.bump() }
  }

  val col = { i: Int -> Color(theme.c[i]) }
  val lum = { i: Int -> Color(theme.c[i]).let { 0.2126f * it.red + 0.7152f * it.green + 0.0722f * it.blue } }
  val dark = lum(ThemeData.BACKGROUND) < 0.5f

  // System bar icons dark on a light background: the status bar is over the top background,
  // the navigation bar over the keypad background
  val window = act.window
  val rootView = LocalView.current

  // (narrow: the layout is in a column with black beside it, where the status bar's ends are)
  var narrow by remember { mutableStateOf(false) }
  SideEffect {
    WindowCompat.getInsetsController(window, rootView).apply {
      isAppearanceLightStatusBars = !narrow && lum(ThemeData.TOP_BACKGROUND) >= 0.5f
      isAppearanceLightNavigationBars = !dark
    }
  }

  MaterialTheme(colorScheme = if (dark) darkColorScheme() else lightColorScheme()) {
    Box(Modifier.fillMaxSize().background(col(ThemeData.BACKGROUND))) {
      BoxWithConstraints(Modifier.fillMaxSize().windowInsetsPadding(WindowInsets.safeDrawing)) {
        val density = LocalDensity.current
        val w = with(density) { maxWidth.toPx() }
        val h = with(density) { maxHeight.toPx() }

        // Button navigation has a tappable bar at the bottom; gesture navigation has none
        val navButtons = WindowInsets.tappableElement.getBottom(density) > 0
        val layout = remember(v, w, h, navButtons, act.orientation) { buildLayout(rows, base, theme, w, h, navButtons, act.orientation, density.density) }
        narrow = layout.narrow

        // Portrait and landscape have their own stack depth: the display follows the layout
        LaunchedEffect(layout.wide) { if (Native.setWide(layout.wide)) act.bump() }

        // (the pointer handler stays across layout changes: a drag changes the layout)
        val dispNow by rememberUpdatedState(disp)
        val layoutNow by rememberUpdatedState(layout)
        val drag = remember { DragState() }
        val undo = remember { UndoPress() }
        var dragging by remember { mutableStateOf(false) }
        val measurer = rememberTextMeasurer(cacheSize = 64)
        val view = LocalView.current

        // Mouse (DeX, a mouse on the phone): tooltips on hover, the context menu on a right click
        // anywhere, the wheel over the display scrolls the stack. Seen before the keys and the
        // display (Initial pass), so a right click presses no key.
        var menu by remember { mutableStateOf(false) }
        var menuPos by remember { mutableStateOf(Offset.Zero) }
        var menuMem by remember { mutableIntStateOf(-1) }   // the memory line long-pressed, or -1

        // The stack scrolled by delta px (> 0: towards the levels above); returns the part used
        fun scrollStack(delta: Float): Float {
          val lh = stackLineHeight(layoutNow, dispNow.depth)
          val maxPx = max(0, dispNow.rows - dispNow.depth) * lh
          val old = scrollPx.coerceIn(0f, maxPx)
          val now = (old + delta).coerceIn(0f, maxPx)
          scrollPx = now
          val need = if (now > 0f && lh > 0f) ceil(now / lh).toInt() + 1 else 0
          if (need != extraLines) extraLines = need
          return now - old
        }

        var hoverIdx by remember { mutableIntStateOf(-1) }
        var hoverPos by remember { mutableStateOf(Offset.Zero) }
        var tipShown by remember { mutableStateOf(false) }
        var tipBlocked by remember { mutableIntStateOf(-1) }   // pressed: no tip until another key
        LaunchedEffect(hoverIdx) {
          tipShown = false
          if (hoverIdx >= 0) { delay(TOOLTIP_DELAY_MS); tipShown = true }
        }

        Box(Modifier.fillMaxSize().pointerInput(Unit) {
          awaitPointerEventScope {
            while (true) {
              val ev = awaitPointerEvent(PointerEventPass.Initial)
              val c = ev.changes.firstOrNull() ?: continue
              if (c.type != PointerType.Mouse) { hoverIdx = -1; continue }

              val layout = layoutNow
              when (ev.type) {
                PointerEventType.Scroll -> if (layout.display.contains(c.position)) {
                  scrollStack(-c.scrollDelta.y * stackLineHeight(layout, dispNow.depth))
                  c.consume()
                }

                PointerEventType.Exit -> hoverIdx = -1
                PointerEventType.Press -> {
                  tipBlocked = hoverIdx
                  tipShown = false
                  if (ev.buttons.isSecondaryPressed) {
                    ev.changes.forEach { it.consume() }
                    menuPos = c.position
                    menu = true
                  }
                }

                PointerEventType.Move, PointerEventType.Enter -> if (!c.pressed) {
                  hoverPos = c.position
                  val i = layout.buttons.indexOfFirst { it.rc.contains(c.position) }
                  if (i != hoverIdx) { hoverIdx = i; if (i != tipBlocked) tipBlocked = -1 }
                }
              }
            }
          }
        }) {
          Canvas(
              Modifier.fillMaxSize().pointerInput(Unit) {
                awaitPointerEventScope {
                  while (true) {
                    val ev = awaitPointerEvent()
                    val layout = layoutNow
                    for (c in ev.changes) {
                      val id = c.id.value
                      if (id == drag.pointerId) {
                        // Dragging the handle down adds stack lines (the keys get smaller)
                        c.consume()
                        if (!c.pressed) { drag.pointerId = -1; dragging = false; act.save(); continue }

                        val steps = ((c.position.y - drag.startY) / drag.linePx).roundToInt()

                        // (landscape: at least 3 lines, as on the desktop)
                        val depth = (drag.startDepth + steps).coerceIn(if (layout.wide) 3 else 1, MAX_STACK_DEPTH)
                        if (depth != Native.stackDepth()) {
                          Native.setStackDepth(depth)
                          act.haptic()
                          act.bump()
                        }

                        continue
                      }

                      if (id == undo.pointerId) {
                        c.consume()
                        if (!c.pressed) {
                          act.cancelLongPress()
                          if (!undo.redone && undo.onKey) Native.pressKey(undo.shortCmd)
                          Native.secondOffAfterClick()
                          Native.pressEnded()
                          undo.pointerId = -1
                          act.clearPressed()
                          act.bump()
                        } else {
                          undo.onKey = undo.key.contains(c.position)
                        }

                        continue
                      }

                      // (a right click was taken for the context menu: consumed)
                      if (c.pressed && !c.previousPressed && !c.isConsumed) {
                        val mouse = c.type == PointerType.Mouse
                        act.touchInput = !mouse
                        val idx = layout.buttons.indexOfFirst { it.rc.contains(c.position) }
                        if (idx < 0) {
                          if (layout.handleHit.contains(c.position) && drag.pointerId < 0) {
                            c.consume()
                            drag.pointerId = id
                            drag.startY = c.position.y
                            drag.startDepth = Native.stackDepth()
                            drag.linePx = max(1f, layout.unit * DISPLAY_LINE_ROWS * lineScale(theme))
                            dragging = true
                          }

                          continue
                        }

                        c.consume()

                        // A new finger on a key ends the earlier press
                        if (act.press.pointerId >= 0) endPress(act)
                        act.haptic()
                        val b = layout.buttons[idx]
                        if (b.cmd == Native.C_LOGO) { act.showHelp(); continue }

                        // (a mouse clicks the halves of a split key separately, like on the desktop)
                        val pair = when {
                          mouse -> null
                          b.cmd == Native.C_UNDO || b.cmd == Native.C_REDO -> Native.C_UNDO to Native.C_REDO
                          b.split >= 2 && (b.cmd == Native.C_SWAP || b.cmd == Native.C_LASTX) -> Native.C_SWAP to Native.C_LASTX
                          else -> null
                        }

                        if (pair != null && undo.pointerId < 0) {
                          undo.pointerId = id
                          undo.shortCmd = pair.first
                          undo.longCmd = pair.second
                          undo.redone = false
                          undo.onKey = true
                          undo.key = b.full
                          undo.undoIdx = layout.buttons.indexOfFirst { it.cmd == pair.first }
                          undo.redoIdx = layout.buttons.indexOfFirst { it.cmd == pair.second }
                          act.showPressed(undo.undoIdx)

                          // Redo repeats while held (until there is nothing left to redo)
                          fun longAction() {
                            if (undo.pointerId != id || !undo.onKey) return
                            if (undo.redone && (undo.longCmd != Native.C_REDO || !Native.canRedo())) return
                            Native.pressKey(undo.longCmd)
                            val first = !undo.redone
                            undo.redone = true
                            act.haptic()
                            act.showPressed(undo.redoIdx)
                            act.bump()
                            if (undo.longCmd == Native.C_REDO && Native.canRedo())
                              act.startLongPress(if (first) act.holdRepeatFirstMs else act.holdRepeatStepMs) { longAction() }
                          }

                          act.startLongPress { longAction() }
                          continue
                        }

                        // . (STO) / π (RCL): nothing yet; held or slid off, the keys around become registers
                        if ((b.cmd == Native.C_DOT || b.cmd == Native.C_PI) && b.enabled) {
                          act.press.pointerId = id
                          act.press.index = idx
                          act.press.cmd = b.cmd
                          act.press.onKey = true
                          act.press.pageBit = 0
                          act.press.slid = false
                          act.press.slideTarget = -1
                          act.press.memKey = if (b.cmd == Native.C_DOT) 1 else 2
                          act.press.memTarget = -1
                          act.showPressed(idx)
                          act.startLongPress {
                            if (act.press.pointerId == id && act.press.memKey != 0 && act.regMode == 0) {
                              act.regMode = act.press.memKey
                              act.haptic()
                            }
                          }
                          continue
                        }

                        act.press.pointerId = id
                        act.press.index = idx
                        act.press.cmd = b.cmd
                        act.press.onKey = true
                        act.press.pageBit = pageBitOf(b.cmd)
                        act.press.pagesBefore = Native.pageState()
                        act.press.slidPages = 0
                        act.press.slid = false
                        act.press.slideTarget = -1
                        act.showPressed(idx)
                        Native.pressKey(b.cmd)
                        if (b.cmd == Native.C_BACK) act.startRepeat(b.cmd)
                        act.bump()
                      } else if (id == act.press.pointerId && act.press.memKey != 0) {
                        c.consume()
                        if (!c.pressed) endMemPress(act, layout) else {
                          act.press.onKey = layout.buttons.getOrNull(act.press.index)?.rc?.contains(c.position) == true
                          if (!act.press.onKey && act.regMode == 0) {
                            act.cancelLongPress()
                            act.regMode = act.press.memKey
                            act.haptic()
                          }

                          if (act.regMode != 0) {
                            // The register under the finger (RCL: only one in use) is drawn pressed
                            val t = layout.buttons.indexOfFirst { it.rc.contains(c.position) }
                            val target = if (t >= 0 && registerUsable(layout.buttons[t].cmd, act.regMode, dispNow)) t else -1
                            if (target != act.press.memTarget) {
                              act.press.memTarget = target
                              if (target >= 0) { act.haptic(); act.showPressed(target) } else act.clearPressed()
                            }
                          }
                        }
                      } else if (id == act.press.pointerId) {
                        c.consume()
                        if (!c.pressed) {
                          if (act.press.slid) endSlide(act, layout) else {
                            Native.secondOffAfterClick()
                            endPress(act)
                          }
                        } else {
                          act.press.onKey = layout.buttons.getOrNull(act.press.index)?.rc?.contains(c.position) == true
                          if (act.press.pageBit != 0) {
                            // Sliding from 2nd / vec: the key under the finger is drawn pressed
                            val t = layout.buttons.indexOfFirst { it.rc.contains(c.position) }
                            val target = if (t >= 0 && t != act.press.index && layout.buttons[t].cmd != Native.C_LOGO) t else -1
                            if (target != act.press.slideTarget) {
                              act.press.slideTarget = target
                              if (target >= 0) {
                                act.press.slid = true
                                act.haptic()
                                act.showPressed(target)

                                // The other page key: its page opens now, to slide on to its keys
                                val bit = pageBitOf(layout.buttons[target].cmd)
                                if (bit != 0 && (act.press.slidPages and bit) == 0) {
                                  act.press.slidPages = act.press.slidPages or bit
                                  if ((Native.pageState() and bit) == 0) Native.doCommand(layout.buttons[target].cmd)
                                  act.bump()
                                }
                              } else if (act.press.onKey) {
                                act.showPressed(act.press.index)
                              } else {
                                act.clearPressed()
                              }
                            }
                          }
                        }
                      }
                    }
                  }
                }
              }
          ) {
            val all = {
              drawBackground(theme, layout, col)
              drawDisplay(measurer, theme, disp, layout, col, scrollPx)
              drawHandle(theme, layout, dragging, col)
              for ((i, b) in layout.buttons.withIndex()) {
                val pressed = i == act.pressedIdx || (act.flashCmd != 0 && b.cmd == act.flashCmd)
                val reg = if (act.regMode != 0) registerOf(b.cmd) else null
                if (reg != null) {
                  // STO / RCL held: the key as a register (digit colors; STO: one in use in the RAD color,
                  // RCL: one not in use disabled)
                  val used = registerUsed(reg, disp)
                  val rb = Btn(b.rc, b.full, reg, b.cmd, Native.S_NUM, false, false, act.regMode == 1 || used, b.split, upper = b.upper)
                  drawKey(measurer, theme, rb, pressed, disp.degrees, layout.unit, col,
                          fgOverride = if (act.regMode == 1 && used) ThemeData.RAD_TEXT else -1)
                } else {
                  val bandText = if (!b.enabled) "" else if (b.cmd == Native.C_DOT) "STO" else if (b.cmd == Native.C_PI) "RCL" else ""
                  drawKey(measurer, theme, b, pressed, disp.degrees, layout.unit, col, bandText = bandText)
                }
              }
            }

            if (layout.narrow) {
              // Black beside the column, also under the system bars
              val l = layout.contentLeft
              val r = layout.contentRight
              clipRect(l, -2000f, r, size.height + 2000f) { all() }
              drawRect(Color.Black, Offset(-2000f, -2000f), Size(l + 2000f, size.height + 4000f))
              drawRect(Color.Black, Offset(r, -2000f), Size(size.width - r + 2000f, size.height + 4000f))
            } else all()
          }

          // Long press on the display: the context menu (where it was pressed)
          val d = layout.display
          Box(
              Modifier
                  .offset { IntOffset(d.left.roundToInt(), d.top.roundToInt()) }
                  .size(with(density) { d.width.toDp() }, with(density) { d.height.toDp() })
                  .pointerInput(Unit) { detectTapGestures(
                    // A tap on a memory line pushes its value
                    onTap = { p ->
                      val i = memoryAt(layoutNow, dispNow, scrollPx, p.y + layoutNow.display.top)
                      if (i >= 0) { act.haptic(); Native.recallMemory(i); act.bump() }
                    },
                    onLongPress = { p ->
                      act.haptic()
                      menuPos = Offset(p.x + layoutNow.display.left, p.y + layoutNow.display.top)
                      menuMem = memoryAt(layoutNow, dispNow, scrollPx, menuPos.y)
                      menu = true
                    }) }
                  // A horizontal drag moves the entry cursor, like the arrow keys (one step per
                  // about a character; Left with nothing typed starts editing X)
                  // A vertical drag scrolls the stack smoothly (with a fling)
                  .scrollable(
                      orientation = Orientation.Vertical,
                      state = rememberScrollableState { delta -> scrollStack(delta) },
                  )
                  .pointerInput(Unit) {
                    var acc = 0f
                    detectHorizontalDragGestures(onDragStart = { acc = 0f }) { change, dx ->
                      change.consume()
                      val step = max(1f, layoutNow.unit * CURSOR_STEP_ROWS)
                      acc += dx
                      while (abs(acc) >= step) {
                        val right = acc > 0
                        acc -= if (right) step else -step
                        Native.keyDown(if (right) KEY_RIGHT else KEY_LEFT, false, false, false, 0, false)
                        act.haptic()
                      }

                      act.bump()
                    }
                  }
          ) {
            DropdownMenu(expanded = menu, onDismissRequest = { menu = false },
                         offset = with(density) { DpOffset((menuPos.x - d.left).toDp(), (menuPos.y - d.bottom).toDp()) }) {
              val n = disp.stackSize
              val close = { menu = false; act.bump() }
              val mem = disp.memory.getOrNull(menuMem)
              if (mem != null) {
                MenuItem("Recall ${mem.name}") { Native.recallMemory(menuMem); close() }
                MenuItem("Delete ${mem.name}") { Native.deleteMemory(menuMem); close() }
              }
              if (disp.memory.isNotEmpty()) {
                MenuItem("Clear memory") { Native.clearMemory(); close() }
                HorizontalDivider()
              }
              MenuItem("Copy stack", n >= 1) { Native.copyStack(); close() }
              MenuItem("Copy Z", n >= 3) { Native.copyLevel(2); close() }
              MenuItem("Copy Y", n >= 2) { Native.copyLevel(1); close() }
              MenuItem("Copy X", n >= 1) { Native.copyLevel(0); close() }
              MenuItem("Paste") { Native.paste(); close() }
              HorizontalDivider()
              MenuItem("Flip stack", n >= 2) { Native.flipStack(); close() }
              HorizontalDivider()
              MenuItem("Undo", Native.canUndo()) { Native.doCommand(Native.C_UNDO); close() }
              MenuItem("Redo", Native.canRedo()) { Native.doCommand(Native.C_REDO); close() }
              HorizontalDivider()
              MenuItem("Settings") { act.openSettings(); close() }
              MenuItem("Help") { act.showHelp(); close() }
            }
          }
        }

        // The tooltip: under the pointer, kept inside the window
        val tipText = if (tipShown && hoverIdx >= 0 && hoverIdx != tipBlocked)
          layoutNow.buttons.getOrNull(hoverIdx)?.let { Native.describe(it.cmd) } ?: "" else ""
        if (tipText.isNotEmpty()) {
          Box(Modifier.offset { IntOffset(hoverPos.x.roundToInt(), hoverPos.y.roundToInt()) }) {
            val gapPx = with(density) { 20.dp.roundToPx() }
            Popup(popupPositionProvider = object : PopupPositionProvider {
              override fun calculatePosition(anchorBounds: IntRect, windowSize: IntSize,
                                             layoutDirection: LayoutDirection, popupContentSize: IntSize): IntOffset {
                val x = anchorBounds.left.coerceAtMost(windowSize.width - popupContentSize.width).coerceAtLeast(0)
                var y = anchorBounds.top + gapPx
                if (y + popupContentSize.height > windowSize.height) y = anchorBounds.top - popupContentSize.height - gapPx / 4
                return IntOffset(x, y.coerceAtLeast(0))
              }
            }) {
              Surface(color = MaterialTheme.colorScheme.inverseSurface, shape = RoundedCornerShape(4.dp)) {
                Text(tipText, Modifier.widthIn(max = 320.dp).padding(horizontal = 8.dp, vertical = 4.dp),
                     color = MaterialTheme.colorScheme.inverseOnSurface, fontSize = 13.sp)
              }
            }
          }
        }
      }

      // A camera cutout at the side (landscape): its strip is black, whatever the theme
      val density = LocalDensity.current
      val dir = LocalLayoutDirection.current
      val cut = WindowInsets.displayCutout
      val safe = WindowInsets.safeDrawing
      if (cut.getLeft(density, dir) > 0)
        Box(Modifier.align(Alignment.CenterStart).fillMaxHeight()
            .width(with(density) { safe.getLeft(density, dir).toDp() }).background(Color.Black))
      if (cut.getRight(density, dir) > 0)
        Box(Modifier.align(Alignment.CenterEnd).fillMaxHeight()
            .width(with(density) { safe.getRight(density, dir).toDp() }).background(Color.Black))
    }

    if (act.helpOpen) {
      AlertDialog(
          onDismissRequest = { act.helpOpen = false },
          confirmButton = { TextButton(onClick = { act.helpOpen = false }) { Text("OK") } },
          title = { Text("cgCalc") },
          text = { Text(HELP_TEXT + "\n\n" + Native.byline()) },
      )
    }
  }
}

@Composable
private fun MenuItem(text: String, enabled: Boolean = true, onClick: () -> Unit) {
  DropdownMenuItem(text = { Text(text) }, enabled = enabled, onClick = onClick)
}

private const val HELP_TEXT =
    "RPN calculator for graphics programmers.\n\n" +
    "• Hold a function key: its arguments stay on the stack under the result.\n" +
    "• Hold C: also resets the modes (base, float mode, page).\n" +
    "• Long press the display: copy, paste, flip, undo.\n" +
    "• 2nd: the second functions; vec: the vector page.\n" +
    "• A hardware keyboard works as on the desktop version."

// 2nd = 1, vec = 2 (Native.pageState() bits)
private fun pageBitOf(cmd: Int) = when (cmd) { Native.C_SECOND -> 1; Native.C_VEC_PAGE -> 2; else -> 0 }

// The end of a slide from 2nd / vec: the key under the finger runs (none or a page key: nothing),
// then both page toggles go back to how they were before the press
private fun endSlide(act: MainActivity, layout: Layout) {
  val p = act.press
  val target = layout.buttons.getOrNull(p.slideTarget)
  if (target != null && target.enabled && pageBitOf(target.cmd) == 0) Native.pressKey(target.cmd)
  Native.secondOffAfterClick()
  for (bit in intArrayOf(1, 2))
    if ((Native.pageState() and bit) != (p.pagesBefore and bit))
      Native.doCommand(if (bit == 1) Native.C_SECOND else Native.C_VEC_PAGE)
  p.pageBit = 0
  p.slidPages = 0
  p.slid = false
  p.slideTarget = -1
  endPress(act)
}

// Memory registers on the keys around . (STO) and π (RCL)
private fun registerOf(cmd: Int): String? = when (cmd) {
  Native.C_DIGIT + 7 -> "α"; Native.C_DIGIT + 8 -> "β"; Native.C_DIGIT + 9 -> "γ"; Native.C_DIV -> "θ"
  Native.C_DIGIT + 4 -> "λ"; Native.C_DIGIT + 5 -> "μ"; Native.C_DIGIT + 6 -> "σ"; Native.C_MUL -> "Δ"
  Native.C_DIGIT + 1 -> "h"; Native.C_DIGIT + 2 -> "l"; Native.C_DIGIT + 3 -> "u"; Native.C_SUB -> "v"
  Native.C_DIGIT + 0 -> "i"; Native.C_ADD -> "j"
  else -> null
}

private fun registerUsed(name: String, d: DisplayState) = d.memory.any { it.name.equals(name, ignoreCase = true) }

// A register key the release can act on: any for STO, one in use for RCL
private fun registerUsable(cmd: Int, mode: Int, d: DisplayState): Boolean {
  val name = registerOf(cmd) ?: return false
  return mode == 1 || registerUsed(name, d)
}

// The release of . / π: on a register, STO / RCL it; a tap without the registers shown types the dot /
// pushes π; else nothing
private fun endMemPress(act: MainActivity, layout: Layout) {
  val p = act.press
  if (act.regMode != 0) {
    val name = layout.buttons.getOrNull(p.memTarget)?.let { registerOf(it.cmd) }
    if (name != null) {
      if (act.regMode == 1) Native.storeRegister(name) else Native.recallRegister(name)
      act.haptic()
    }
  } else if (p.onKey) {
    Native.pressKey(p.cmd)
    Native.secondOffAfterClick()
  }

  endPress(act)
}

// A press is over: repeat stopped, the key drawn up
private fun endPress(act: MainActivity) {
  act.stopRepeat()
  act.cancelLongPress()
  act.regMode = 0
  act.press.memKey = 0
  act.press.memTarget = -1
  Native.pressEnded()
  act.press.pointerId = -1
  act.press.index = -1
  act.clearPressed()
  act.bump()
}

// The accent line's widths (sides, bottom) and how far its bottom line is from the margin's outer edge
private fun accentSideW(unit: Float, dpPx: Float) = (unit * 0.025f).coerceIn(1f, 3f * dpPx)
private fun accentBottomW(unit: Float, dpPx: Float) = (unit * 0.055f).coerceIn(1.5f, 5.5f * dpPx)
private fun accentInsetY(unit: Float, m: Float, k: Float, dpPx: Float): Float {
  val wb = accentBottomW(unit, dpPx)
  return max(wb * 0.5f, k * max(wb, m * 0.4f) + (1 - k) * (m - wb * 0.5f))
}

// As DesktopView::DrawBackground (portrait): the top background around the display, a short
// gradient to the keypad background, and the accent line framing the keys on the left, bottom and
// right, fading out towards the top with effects
private fun DrawScope.drawBackground(t: ThemeData, l: Layout, col: (Int) -> Color) {
  val w = size.width
  val split = l.keyTop
  val topCol = col(ThemeData.TOP_BACKGROUND)
  val bgCol = col(ThemeData.BACKGROUND)
  val hh = min(l.unit * 0.03f, 4.dp.toPx()) * 0.5f

  // (reaches under the status bar and the side cutouts)
  if (l.wide) {
    // Landscape: the top background only around the display, in the left column (not under the
    // status bar or a side cutout), its top corners rounded
    val rr = l.unit * 0.12f * (min(1f, t.rounding / 100f))
    val area = Path().apply {
      addRoundRect(RoundRect(Rect(0f, 0f, l.colX, split), CornerRadius(rr), CornerRadius(rr),
                             CornerRadius.Zero, CornerRadius.Zero))
    }

    drawPath(area, topCol)
  } else {
    drawRect(topCol, Offset(-2000f, -2000f), Size(w + 4000f, split - hh + 2000f))
    drawRect(Brush.verticalGradient(listOf(topCol, bgCol), split - hh, split + hh), Offset(-2000f, split - hh), Size(w + 4000f, hh * 2))
  }

  if (t.c[ThemeData.ACCENT_LINE] == t.c[ThemeData.BACKGROUND] || l.buttons.isEmpty()) return
  val m = l.margin
  val mx = l.marginX
  val ws = accentSideW(l.unit, density)
  val wb = accentBottomW(l.unit, density)
  val k = min(1f, t.rounding / 100f)
  val insetX = max(ws * 0.5f, k * max(wb, mx * 0.4f) + (1 - k) * (mx - ws * 0.5f))
  val insetY = accentInsetY(l.unit, m, k, density)

  // (around the keypad, which may be narrower than the window)
  val x0 = l.keysLeft - mx + insetX
  val x1 = l.keysRight + mx - insetX

  // (the bottom line a bit lower, into the empty strip under the keypad; on the system's button bar
  // when there is one, with no gap between them)
  val y1 = if (l.bottomRows == 0f) size.height - wb * 0.5f
           else min(l.keysBottom + m - insetY + l.unit * l.bottomRows * 0.5f, size.height - wb * 0.5f - 1f)
  if (y1 <= split) return
  val r = min(l.unit * 0.06f * k, (x1 - x0) * 0.5f)
  val hs = ws * 0.5f
  val hb = wb * 0.5f
  val lc = col(ThemeData.ACCENT_LINE)
  val e = t.effects / 100f
  if (l.wide) {
    drawWideAccent(l, x0, x1, y1, insetY, r, hs, hb, lc, e)
    return
  }

  // The outer edge minus the inner edge; their top corners are above the split, clipped away
  val far = split - 4 * l.unit
  val path = Path().apply {
    fillType = PathFillType.EvenOdd
    addRoundRect(RoundRect(Rect(x0 - hs, far, x1 + hs, y1 + hb), CornerRadius(r + hs, r + hb)))
    addRoundRect(RoundRect(Rect(x0 + hs, far, x1 - hs, y1 - hb), CornerRadius(max(0f, r - hs), max(0f, r - hb))))
  }

  // Opaque in the lower half; above that fading out more and more towards the top
  val stops = ArrayList<Pair<Float, Color>>()
  stops.add(0f to lc.copy(alpha = 1f - 0.85f * e))
  for (i in 1 until 8) {
    val s = (i - 1) / 6f
    val fade = 1f - s
    stops.add(0.5f * s to lc.copy(alpha = 1f - 0.85f * e * fade * fade))
  }

  clipRect(-2000f, split, w + 2000f, size.height + 2000f) {
    drawPath(path, Brush.verticalGradient(*stops.toTypedArray(), startY = split, endY = y1 + hb))
  }
}

// The drag handle: a faint function-text line, or a soft dark one on a light background
// Landscape: the accent line frames both key blocks: the left one from below the display, the right
// one all round (the line between the columns is shared). It fades radially around the display's
// center, as on the desktop: faded next to the display, opaque about halfway out.
private fun DrawScope.drawWideAccent(l: Layout, x0: Float, x1: Float, y1: Float, insetY: Float, r: Float,
                                     hs: Float, hb: Float, lc: Color, e: Float) {
  val split = l.keyTop
  val xm = l.colX
  val yT = l.keysTop - l.margin + insetY
  fun frame(rc: Rect, top: Float): Path {
    val outer = Path().apply { addRoundRect(RoundRect(Rect(rc.left - hs, top - hs, rc.right + hs, rc.bottom + hb), CornerRadius(r + hs, r + hb))) }
    val inner = Path().apply { addRoundRect(RoundRect(Rect(rc.left + hs, top + hs, rc.right - hs, rc.bottom - hb), CornerRadius(max(0f, r - hs), max(0f, r - hb)))) }
    return Path.combine(PathOperation.Difference, outer, inner)
  }

  // Left: its top corners are above the split, cut away
  val left = Path.combine(PathOperation.Intersect, frame(Rect(x0, 0f, xm, y1), split - 4 * l.unit),
                          Path().apply { addRect(Rect(-2000f, split, xm + 2000f, size.height + 2000f)) })
  val path = Path.combine(PathOperation.Union, left, frame(Rect(xm, yT, x1, y1), yT))
  val c = l.display.center
  val rx = max(1f, x1 - c.x)
  val ry = max(1f, y1 - c.y)
  fun tAt(x: Float, y: Float) = hypot((x - c.x) / rx, (y - c.y) / ry)
  val t0 = min(0.95f, min(tAt(x0, split), tAt(xm, split)))
  val t1 = t0 + (1f - t0) * 0.6f
  val colors = IntArray(8)
  val pos = FloatArray(8)
  colors[0] = lc.copy(alpha = 1f - 0.85f * e).toArgb()
  for (i in 1 until 8) {
    val s = (i - 1) / 6f
    val fade = 1f - s
    pos[i] = t0 + (t1 - t0) * s
    colors[i] = lc.copy(alpha = 1f - 0.85f * e * fade * fade).toArgb()
  }

  // An elliptical gradient: a round one squeezed vertically
  val shader = android.graphics.RadialGradient(c.x, c.y, rx, colors, pos, android.graphics.Shader.TileMode.CLAMP)
  shader.setLocalMatrix(android.graphics.Matrix().apply { setScale(1f, ry / rx, c.x, c.y) })
  drawPath(path, ShaderBrush(shader))
}

// The drag handle above the display (drag to change the number of stack lines)
private fun DrawScope.drawHandle(t: ThemeData, l: Layout, lit: Boolean, col: (Int) -> Color) {
  val a = Color(t.c[ThemeData.TOP_BACKGROUND])
  val b = Color(t.c[ThemeData.BACKGROUND])
  val lum = (0.2126f * (a.red + b.red) + 0.7152f * (a.green + b.green) + 0.0722f * (a.blue + b.blue)) * 0.5f
  val c = if (lum > 0.6f) Color(0f, 0f, 0f, if (lit) 0.45f else 0.2f)
      else col(ThemeData.FN_TEXT).copy(alpha = if (lit) 0.7f else 0.3f)
  val r = l.handle
  drawRoundRect(c, r.topLeft, r.size, CornerRadius(r.height * 0.5f))
}

// Text measured at sizePx, shrunk to fit maxW
private fun measureFit(m: TextMeasurer, text: AnnotatedString, sizePx: Float, maxW: Float, color: Color, density: DrawScope,
                       bold: Boolean = false, italic: Boolean = false): TextLayoutResult {
  val style = TextStyle(fontSize = with(density) { sizePx.toSp() }, color = color,
                        fontWeight = if (bold) FontWeight.Bold else null, fontStyle = if (italic) FontStyle.Italic else null)
  val r = m.measure(text, style, softWrap = false, maxLines = 1)
  if (r.size.width <= maxW || r.size.width == 0) return r
  val s = sizePx * maxW / r.size.width
  return m.measure(text, style.copy(fontSize = with(density) { s.toSp() }), softWrap = false, maxLines = 1)
}

// Height of a stack line on the display (layout.display holds the status line and depth lines)
private fun stackLineHeight(l: Layout, depth: Int): Float {
  val u = l.unit
  val top = l.display.top + DISPLAY_STATUS_ROWS * u
  return if (depth > 0) (l.display.bottom - u * 0.22f * 0.4f - top) / depth else 0f
}

// Where the memory lines are (as DesktopView): with no empty rows between them and the stack, they
// shrink to leave a gap for the line between. Line i (oldest first) ends at y1(i), mlh tall.
private class MemGeom(d: DisplayState, top: Float, lh: Float, scroll: Float) {
  val freeRows = d.memFirst - d.stackRows
  val gapH = if (d.memoryOnly || freeRows > 0 || d.memory.isEmpty()) 0f else lh * 0.35f
  // (the gap is taken from the memory rows on the display; ones above it, scrolled to, keep the pitch)
  val mlh = lh - if (d.memory.isEmpty()) 0f else gapH / (d.depth - d.memFirst).coerceIn(1, d.memory.size)
  val k = mlh / lh
  val bottom = top + (d.depth - d.memFirst) * lh + scroll     // the memory's lower edge (without the gap)
  val count = d.memory.size
  fun y1(i: Int) = bottom - gapH - (count - 1 - i) * mlh
}

// The memory line (index into d.memory) at window y, or -1 (rows as drawDisplay puts them)
private fun memoryAt(l: Layout, d: DisplayState, scrollPx: Float, y: Float): Int {
  val n = d.depth
  if (d.memory.isEmpty() || n <= 0) return -1
  val lh = stackLineHeight(l, n)
  val top = l.display.top + DISPLAY_STATUS_ROWS * l.unit
  if (lh <= 0f || y < top || y >= l.display.bottom) return -1
  val g = MemGeom(d, top, lh, scrollPx.coerceIn(0f, max(0, d.rows - n) * lh))
  for (i in d.memory.indices) if (y >= g.y1(i) - g.mlh && y < g.y1(i)) return i
  return -1
}

// Status line, stack lines (scrolled by scrollPx), entry cursor
private fun DrawScope.drawDisplay(m: TextMeasurer, t: ThemeData, d: DisplayState, l: Layout, col: (Int) -> Color, scrollPx: Float) {
  val r = l.display
  val u = l.unit
  val rad = u * 0.16f * (min(1f, t.rounding / 100f))
  drawRoundRect(col(ThemeData.DISPLAY_BG), r.topLeft, r.size, CornerRadius(rad))
  val pad = u * 0.22f
  val x0 = r.left + pad
  val x1 = r.right - pad
  val warn = col(ThemeData.DISPLAY_WARNING)
  val label = col(ThemeData.DISPLAY_LABEL)
  val text = col(ThemeData.DISPLAY_TEXT)

  // Status line: modes left, message right (bold, as on the desktop)
  val sh = DISPLAY_STATUS_ROWS * u
  val ss = sh * 0.55f
  val modes = AnnotatedString.Builder(d.modes).apply {
    if (d.hlLen > 0) addStyle(SpanStyle(color = warn), d.hlStart, min(d.modes.length, d.hlStart + d.hlLen))
  }.toAnnotatedString()
  val ml = measureFit(m, modes, ss, (x1 - x0) * 0.6f, label, this, bold = true)
  val sy = r.top + u * 0.06f + (sh - ml.size.height) * 0.5f
  drawText(ml, topLeft = Offset(x0, sy), alpha = if (d.cueModes) CUE_ALPHA else 1f)
  val st = measureFit(m, AnnotatedString(d.status), ss, x1 - x0 - ml.size.width - ss * 1.2f, if (d.statusIsError) warn else label, this, bold = true)
  drawText(st, topLeft = Offset(x1 - st.size.width, sy), alpha = if (d.cueValues) CUE_ALPHA else 1f)

  // Stack lines, X at the bottom
  val n = d.depth
  if (n <= 0 || d.lines.isEmpty()) return
  val top = r.top + sh
  val lh = stackLineHeight(l, n)
  val scroll = scrollPx.coerceIn(0f, max(0, d.rows - n) * lh)
  val memFirst = d.memFirst
  val vs = lh * 0.8f * t.displayFontPct / 100f / (lineScale(t) * 1.12f)
  val alpha = if (d.cueValues) CUE_ALPHA else 1f

  // The cursor is in the accent color, unless that hardly shows on the display
  var cursorCol = col(ThemeData.ACCENT)
  val dispBg = col(ThemeData.DISPLAY_BG)
  val dr = cursorCol.red - dispBg.red
  val dg = cursorCol.green - dispBg.green
  val db = cursorCol.blue - dispBg.blue
  if (dr * dr + dg * dg + db * db < 0.04f) cursorCol = mix(dispBg, text, 0.5f)

  // Scrolled: the lines move down under the status line, clipped to the stack area
  // Stack labels: the name centered in a column as wide as the widest name, the colons after it
  // in a column (all shrunk together if they don't fit)
  fun labelName(s: String) = s.removeSuffix(":")
  var labelSize = min(lh * 0.5f, u * 0.4f)
  var names = d.lines.map { measureFit(m, AnnotatedString(labelName(it.label)), labelSize, Float.MAX_VALUE, label, this) }
  var colon = measureFit(m, AnnotatedString(":"), labelSize, Float.MAX_VALUE, label, this)
  var nameW = names.maxOfOrNull { it.size.width.toFloat() } ?: 0f
  if (nameW + colon.size.width > lh * 1.1f) {
    labelSize *= lh * 1.1f / (nameW + colon.size.width)
    names = d.lines.map { measureFit(m, AnnotatedString(labelName(it.label)), labelSize, Float.MAX_VALUE, label, this) }
    colon = measureFit(m, AnnotatedString(":"), labelSize, Float.MAX_VALUE, label, this)
    nameW = names.maxOfOrNull { it.size.width.toFloat() } ?: 0f
  }

  clipRect(r.left, if (scroll > 0f) top else r.top, r.right, r.bottom) {
  for ((level, line) in d.lines.withIndex()) {
    val y0 = top + (n - 1 - level) * lh + scroll
    if (y0 >= r.bottom || y0 + lh <= top) continue
    if (d.memoryOnly) break                                               // ('m' held: no stack lines)
    if (level >= memFirst && level < memFirst + d.memory.size) continue   // (a memory line there)
    val lab = names[level]
    drawText(lab, topLeft = Offset(x0 + (nameW - lab.size.width) * 0.5f, y0 + (lh - lab.size.height) * 0.5f))
    if (line.label.endsWith(":"))
      drawText(colon, topLeft = Offset(x0 + nameW, y0 + (lh - colon.size.height) * 0.5f))
    if (line.text.isEmpty() && !line.isEntry) continue
    val avail = x1 - (x0 + lh * 1.1f)
    val color = if (line.inexact) warn else text
    var shown = line.text
    var tl = m.measure(AnnotatedString(shown), TextStyle(fontSize = vs.toSp(), color = color), softWrap = false, maxLines = 1)
    if (tl.size.width > avail && line.shortText.isNotEmpty() && avail / tl.size.width < 0.6f) shown = line.shortText
    val cwGap = if (line.isEntry) max(1.5f, lh * 0.05f) * 3 else 0f
    tl = measureFit(m, AnnotatedString(shown), vs, avail - cwGap, color, this)
    val tx = x1 - tl.size.width - cwGap
    val ty = y0 + (lh - tl.size.height) * 0.5f
    drawText(tl, topLeft = Offset(tx, ty), alpha = alpha)
    if (line.isEntry) {
      // Cursor: a bar between characters, or right of the text at its end
      val cw = max(1.5f, lh * 0.05f)
      val pos = d.cursorPos.coerceIn(0, shown.length)
      val cx = if (shown.isEmpty() || pos >= shown.length) x1 - cw else tx + tl.getHorizontalPosition(pos, true) - cw * 0.5f
      drawRect(cursorCol.copy(alpha = alpha), Offset(cx, y0 + lh * 0.15f), Size(cw, lh * 0.75f))
    }
  }

  // Memory: "name: value" lines (the newest lowest) in the label color, a line between them and the stack
  if (d.memory.isNotEmpty()) clipRect(r.left, top, r.right, r.bottom) {   // (lines above the display: cut under the status line)
    val g = MemGeom(d, top, lh, scroll)
    val mvs = vs * g.k
    var memTextBottom = g.bottom - g.gapH
    for ((i, mem) in d.memory.withIndex()) {
      val y1 = g.y1(i)
      val y0 = y1 - g.mlh
      if (y0 >= r.bottom || y1 <= top) continue
      // The name as the stack labels: centered in their name column and the colon in its column when
      // it fits there, else starting where their letters do; centered in the row as they are
      val nn = measureFit(m, AnnotatedString(mem.name), labelSize * g.k, Float.MAX_VALUE, label, this)
      val nc = measureFit(m, AnnotatedString(":"), labelSize * g.k, Float.MAX_VALUE, label, this)
      val inColumn = nn.size.width <= nameW
      var nameEnd: Float
      if (inColumn) {
        drawText(nn, topLeft = Offset(x0 + (nameW - nn.size.width) * 0.5f, y0 + (g.mlh - nn.size.height) * 0.5f))
        drawText(nc, topLeft = Offset(x0 + nameW, y0 + (g.mlh - nc.size.height) * 0.5f))
        nameEnd = x0 + nameW + nc.size.width
      } else {
        val nx = x0 + max(0f, (nameW - measureFit(m, AnnotatedString("X"), labelSize, Float.MAX_VALUE, label, this).size.width) * 0.5f)
        val nl = measureFit(m, AnnotatedString(mem.name + ":"), labelSize * g.k, (x1 - x0) * 0.5f, label, this)
        drawText(nl, topLeft = Offset(nx, y0 + (g.mlh - nl.size.height) * 0.5f))
        nameEnd = nx + nl.size.width
      }

      // The value with as many digits as fit next to the name (from where the stack values start)
      val avail = x1 - max(nameEnd + 1f, x0 + lh * 1.1f) - lh * 0.1f
      var k = 0
      while (k + 1 < mem.texts.size &&
             m.measure(AnnotatedString(mem.texts[k]), TextStyle(fontSize = mvs.toSp()), softWrap = false, maxLines = 1).size.width > avail) k++
      val tl = measureFit(m, AnnotatedString(mem.texts.getOrElse(k) { "" }), mvs, avail, label, this)
      val ty = y0 + (g.mlh - tl.size.height) * 0.5f
      drawText(tl, topLeft = Offset(x1 - tl.size.width, ty), alpha = alpha)
      if (i == d.memory.size - 1) memTextBottom = ty + tl.firstBaseline     // (digits end at the baseline)
    }

    // The line in the middle of the space between the lowest memory value and the text in the stack
    // row under it (its value, or for an empty row its label), as wide as the stack lines, faint
    if (!d.memoryOnly) {
      val below = measureFit(m, AnnotatedString("0"), if (g.freeRows > 0) labelSize else vs, Float.MAX_VALUE, label, this)
      val belowTop = g.bottom + (lh - below.size.height) * 0.5f + below.firstBaseline -
                     (if (g.freeRows > 0) labelSize else vs) * 0.71f
      val lw = max(1f, round(u * 0.025f))
      val ly = round((memTextBottom + belowTop) * 0.5f)
      if (ly > top && ly < r.bottom)
        drawRect(label.copy(alpha = label.alpha * 0.15f), Offset(x0, ly - lw * 0.5f), Size(x1 - x0, lw))
    }
  }
  }
}

// One key: body (gradients and edge with effects), label, split halves (as DesktopView::DrawButton)
// fgOverride: a theme color index for the label (-1: the style's); bandText: small text in the middle
// of the digit accent band (STO / RCL)
private fun DrawScope.drawKey(m: TextMeasurer, t: ThemeData, b: Btn, pressedIn: Boolean, degrees: Boolean, unit: Float, col: (Int) -> Color,
                              fgOverride: Int = -1, bandText: String = "") {
  val bw = b.rc.width
  val bh = b.rc.height
  if (b.style == Native.S_LOGO) {
    // Sized by the digit row height, not by this row's (which "Upper button rows" changes), and
    // shrunk with the version number so both fit the key's width
    val fg = col(ThemeData.FN_TEXT)
    var s = min(unit * 0.3f, bh * 0.8f)
    val logo = AnnotatedString(b.label)
    val ver = AnnotatedString(VERSION)
    fun lay(size: Float) = Pair(
        measureFit(m, logo, size, Float.MAX_VALUE, fg, this, bold = true),
        measureFit(m, ver, size * 0.5f, Float.MAX_VALUE, fg.copy(alpha = 0.4f), this))
    var (tl, vl) = lay(s)
    val avail = bw * 0.96f
    val total = tl.size.width + s * 0.25f + vl.size.width + s * 0.15f   // (+ the slant)
    if (total > avail) { s *= avail / total; val p = lay(s); tl = p.first; vl = p.second }
    val x = b.rc.left + bw * 0.04f
    val ty = b.rc.top + (bh - tl.size.height) * 0.5f

    // Italic as a slant: the system font may have no italic of its own
    val baseY = ty + tl.firstBaseline
    withTransform({
      translate(0f, baseY)
      transform(Matrix().apply { values[Matrix.SkewX] = -0.2f })
      translate(0f, -baseY)
    }) {
      drawText(tl, topLeft = Offset(x, ty))
    }

    // Small, dimmer version number after the logo, on the same baseline
    drawText(vl, topLeft = Offset(x + tl.size.width + s * 0.25f, baseY - vl.firstBaseline))
    return
  }

  var bg = ThemeData.FN_BUTTON
  var fg = ThemeData.FN_TEXT
  when (b.style) {
    Native.S_NUM -> { bg = ThemeData.NUM_BUTTON; fg = ThemeData.NUM_TEXT }
    Native.S_OP -> { bg = ThemeData.OP_BUTTON; fg = ThemeData.OP_TEXT }
    Native.S_ACCENT -> { bg = ThemeData.ACCENT; fg = ThemeData.ACCENT_TEXT }
    Native.S_DANGER -> if (!t.plainDangerKeys) { bg = ThemeData.DANGER; fg = ThemeData.DANGER_TEXT }
  }

  // The stack keys (also LASTx / TAKEx as the lower half of the x⇄y key)
  if (b.style == Native.S_FN && (b.cmd == Native.C_SWAP || b.cmd == Native.C_ROLL_DOWN || b.cmd == Native.C_ROLL_UP ||
                                 (b.split == 3 && b.cmd == Native.C_LASTX))) { bg = ThemeData.STACK_BUTTON; fg = ThemeData.STACK_TEXT }
  if (b.shifted) { bg = ThemeData.SECOND_BUTTON; fg = ThemeData.SECOND_TEXT }
  if (b.active) { bg = ThemeData.TOGGLE; fg = ThemeData.TOGGLE_TEXT }
  if (b.cmd == Native.C_ANGLE && !degrees) fg = ThemeData.RAD_TEXT
  if (fgOverride >= 0) fg = fgOverride
  val pressed = pressedIn && b.enabled
  var c = col(bg)

  // Pressed: clearly toward the label color (lighter on dark keys, darker on light ones), more than
  // the desktop's hover, as there is no hover on touch
  if (pressed) c = mix(c, col(fg), 0.3f)

  // Digit keys: a band of the digit accent color along the bottom, under the effects
  val band = b.style == Native.S_NUM && t.c[ThemeData.DIGIT_ACCENT] != t.c[ThemeData.NUM_BUTTON]
  var bandCol = col(ThemeData.DIGIT_ACCENT)
  if (pressed) bandCol = mix(bandCol, col(fg), 0.3f)

  // The rows above the digit block: effects 40 % stronger (at most 100 %)
  val e = if (b.upper) min(1f, t.effects / 100f * 1.4f) else t.effects / 100f
  val rk = min(1f, t.rounding / 100f)
  var r = if (b.split >= 0) b.full else b.rc

  // (a key split into upper and lower halves: drawn by the whole key's height)
  val kh = if (b.split >= 2) b.full.height else bh
  val rad = min(r.width, kh) * keyRadiusK(t.rounding)
  val drop = max(1f, kh * 0.045f) * e
  if (pressed) r = r.translate(0f, drop * 0.6f)

  // STO / RCL in the band's color, the band leaving a gap for it
  val bandTl = if (bandText.isEmpty()) null else
    measureFit(m, AnnotatedString(bandText), kh * 0.12f * t.buttonFontPct / 100f, r.width * 0.5f,
               if (band) bandCol else col(fg).copy(alpha = 0.5f), this)
  val hole = if (bandTl == null) 0f else bandTl.size.width * 0.5f + kh * 0.04f

  val body = {
    if (e > 0 && !pressed)
      drawRoundRect(Color(0f, 0f, 0f, 0.5f * e), r.topLeft + Offset(0f, drop), r.size, CornerRadius(rad))
    if (band) {
      // The key flat, the band along its bottom between the rounded corners; the effects' shading goes over both
      drawRoundRect(c, r.topLeft, r.size, CornerRadius(rad))
      val inset = rad + kh * 0.06f
      val gap = max(1.5f, kh * 0.05f); val bandH = max(1f, kh * 0.035f)
      if (r.width > 2 * inset) {
        // (ends a gap above the bottom edge, fades out at both ends)
        val x0 = r.left + inset; val x1 = r.right - inset
        val f = min(0.15f, kh * 0.075f / (x1 - x0))
        val clear = bandCol.copy(alpha = bandCol.alpha * (1f - min(1f, t.effects / 50f)))   // (fades fully at effects 50 % and more)
        val bandBrush = Brush.horizontalGradient(0f to clear, f to bandCol, (1f - f) to bandCol, 1f to clear, startX = x0, endX = x1)
        val cx = r.left + r.width * 0.5f
        if (hole > 0f) {
          clipRect(x0, r.top, cx - hole, r.bottom) { drawRect(bandBrush, Offset(x0, r.bottom - gap - bandH), Size(x1 - x0, bandH)) }
          clipRect(cx + hole, r.top, x1, r.bottom) { drawRect(bandBrush, Offset(x0, r.bottom - gap - bandH), Size(x1 - x0, bandH)) }
        } else drawRect(bandBrush, Offset(x0, r.bottom - gap - bandH), Size(x1 - x0, bandH))
      }
    }

    if (e > 0) {
      if (band)
        drawRoundRect(Brush.verticalGradient(listOf(Color(1f, 1f, 1f, 0.25f * e), Color(0f, 0f, 0f, 0.22f * e)), r.top, r.bottom),
                      r.topLeft, r.size, CornerRadius(rad))
      else
        drawRoundRect(Brush.verticalGradient(listOf(mix(c, Color.White, 0.25f * e), mix(c, Color.Black, 0.22f * e)), r.top, r.bottom),
                      r.topLeft, r.size, CornerRadius(rad))
      // (the desktop draws 1 px lines on keys about 45 px tall: scaled to the key here)
      val lw = max(1f, kh / 45f)
      drawRoundRect(Color(0f, 0f, 0f, 0.55f * e), r.topLeft, r.size, CornerRadius(rad), style = Stroke(lw))
      val inset = 1.5f * lw
      drawRoundRect(Brush.verticalGradient(0f to Color(1f, 1f, 1f, 0.4f * e), 0.5f to Color(1f, 1f, 1f, 0f), startY = r.top, endY = r.bottom),
                    r.topLeft + Offset(inset, inset), Size(r.width - 2 * inset, r.height - 2 * inset),
                    CornerRadius(max(0f, rad - inset)), style = Stroke(lw))
    } else if (!band) {
      drawRoundRect(c, r.topLeft, r.size, CornerRadius(rad))
    }
  }

  if (b.split >= 2) {
    // Upper / lower half: each draws its part of the key, a line between them
    clipRect(b.rc.left - bw, if (b.split == 2) b.rc.top - kh else b.rc.top,
             b.rc.right + bw, if (b.split == 2) b.rc.bottom else b.rc.bottom + kh) { body() }
    if (b.split == 3) {
      val ly = b.rc.top
      val inset = bw * 0.12f
      val kc = col(bg)
      val lum = 0.2126f * kc.red + 0.7152f * kc.green + 0.0722f * kc.blue
      drawLine(if (lum < 0.12f) mix(kc, col(fg), 0.3f) else mix(kc, Color.Black, 0.4f),
               Offset(b.full.left + inset, ly), Offset(b.full.right - inset, ly), max(1f, kh * 0.02f))
    }

    r = b.rc
    if (pressed) r = r.translate(0f, drop * 0.6f)
  } else if (b.split >= 0) {
    clipRect(b.rc.left, b.rc.top - bh, b.rc.right, b.rc.bottom + bh) { body() }
    if (b.split == 1) {
      val lx = b.rc.left
      val inset = bh * 0.16f
      val kc = col(bg)
      val lum = 0.2126f * kc.red + 0.7152f * kc.green + 0.0722f * kc.blue
      drawLine(if (lum < 0.12f) mix(kc, col(fg), 0.15f) else mix(kc, Color.Black, 0.4f),
               Offset(lx, b.full.top + inset), Offset(lx, b.full.bottom - inset), max(1f, bh * 0.025f))
    }

    r = b.rc
    if (pressed) r = r.translate(0f, drop * 0.6f)
  } else body()

  // Label size as on the desktop
  var s = min(bh * 0.42f, bw * 0.36f)
  if (b.label.length == 1 && !b.label[0].isLetterOrDigit() && b.label[0] != '.') s = min(bh * 0.6f, bw * 0.55f)
  if (b.split in 0..1) s = min(bh * 0.55f, bw * 0.8f)
  if (b.split >= 2) s = min(bh * 0.62f, bw * 0.36f)
  if (b.split >= 0 && b.style == Native.S_NUM) s = min(bh * 0.42f, b.full.width * 0.36f)
  if (b.cmd == Native.C_ENTER) s = min(bh * 0.5f, bw * 0.28f)
  s *= t.buttonFontPct / 100f * (0.86f + 0.14f * rk)
  val pad = bw * (0.07f + 0.07f * (1 - rk))
  if (b.split >= 2 && b.otherLabel.isNotEmpty()) {
    // Both halves' labels the same size: the one that needs it smaller decides
    val ow = measureFit(m, AnnotatedString(b.otherLabel), s, Float.MAX_VALUE, col(fg), this).size.width
    if (ow > bw - 2 * pad) s *= (bw - 2 * pad) / ow
  }

  if (bandTl != null) {
    // (centered on the band's line, a gap above the bottom edge as the band)
    val gap = max(1.5f, kh * 0.05f); val bandH = max(1f, kh * 0.035f)
    val cy = r.bottom - gap - bandH * 0.5f
    drawText(bandTl, topLeft = Offset(r.left + (r.width - bandTl.size.width) * 0.5f, cy - bandTl.size.height * 0.5f))
  }

  val tl = measureFit(m, AnnotatedString(b.label), s, bw - 2 * pad, col(fg), this)
  drawText(tl, topLeft = Offset(r.left + (r.width - tl.size.width) * 0.5f, r.top + (r.height - tl.size.height) * 0.5f),
           alpha = if (b.enabled) 1f else 0.3f)
}
