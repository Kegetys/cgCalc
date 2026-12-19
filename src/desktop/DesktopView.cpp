#include "DesktopView.h"
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cwctype>
#include "../version.h"

using DisplayLine = UiModel::DisplayLine;
using DisplayState = UiModel::DisplayState;
using Button = DesktopView::Button;

// ---------------------------------------------------------------------------
// Layout proportions
// ---------------------------------------------------------------------------

static const float kMinVectorScale = 0.6f;  // below this text scale a vector line uses "Vector digits"
static const float kWideAspect = 1.5f;  // width / height at which the layout goes wide
static const float kDisplayWiden = 0.6f;   // share of the side margin the display reaches into
static const float kDisplayRaise = 0.25f;  // share of the top margin the display reaches into

// Layout proportions, in units of a digit row height
// Upper rows (function rows, enter row) are shorter than digit rows by the Settings ratio;
// the two topmost rows (2nd/vec/... and dec/hex/...) shrink more steeply.
float DesktopView::UpperRowHeight() const { return set().rowScale / 100.f; }

// (with a floor so the 2nd and dec/hex keys stay usable at low "Upper button rows" values;
// the floor is what 65 % gives)
float DesktopView::TopRowHeight() const { return (std::max)(0.42f, UpperRowHeight() * UpperRowHeight()); }
static const float kDisplayStatusRows = 0.45f;
static const float kDisplayLineRows = 0.6f;
static const int kDefaultDisplayFontPct = 148;

// The stack lines get taller or shorter with the display font size, but less steeply than the
// font, so a smaller font leaves more room around the text (1 at the default size)
// (above the default the lines grow with the font itself, so a big font doesn't get cramped)
float DesktopView::DisplayLineScale() const
{
  const float f = set().displayFontPct / (float)kDefaultDisplayFontPct;
  return f >= 1.f ? f : 1.f - 0.6f * (1.f - f);
}

// Extra room between the stack lines: they are this much taller than the text needs
static const float kDisplayLineSpacing = 1.12f;
float DesktopView::DisplayLineRows() const { return kDisplayLineRows * kDisplayLineSpacing * DisplayLineScale(); }

// "Change cue" (UiModel::GetDisplay): the text that changed is drawn this much opaque for a moment
static const float kCueAlpha = 0.85f;

// Window height that shows just the display (the keys hidden)
float DesktopView::DisplayOnlyHeight() const
{
  const float m = _layout.dispRect.left;
  const float dispRows = kDisplayStatusRows + set().stackDepth * DisplayLineRows();
  return _layout.unit * dispRows + 2 * m;
}

// Theme "button rounding" 0..1: scales corner radii, and the gaps between buttons (over 100 %: as at 100 %)
float DesktopView::RoundingK() const { return (std::min)(1.f, ActiveTheme(set()).rounding / 100.f); }

// A key's corner radius per its smaller side. Rounding over 100 % rounds only the keys more: at
// 150 % they are pills.
float DesktopView::KeyRadiusK() const
{
  const int r = ActiveTheme(set()).rounding;
  return r <= 100 ? 0.16f * r / 100.f : 0.16f + (0.5f - 0.16f) * (std::min)(1.f, (r - 100) / 50.f);
}

// Theme "effects" 0..1 for the buttons and the display
float DesktopView::EffectsK() const { return ActiveTheme(set()).effects / 100.f; }

// ---------------------------------------------------------------------------
// Colors and text
// ---------------------------------------------------------------------------

// Theme colors are 0x00BBGGRR
static Color Col(uint32_t c, float a = 1.f)
{
  return Color((c & 0xFF) / 255.f, ((c >> 8) & 0xFF) / 255.f, ((c >> 16) & 0xFF) / 255.f, a);
}

Color DesktopView::ThemeColor(int i, float a) const { return Col((uint32_t)ActiveTheme(set()).c[i], a); }

// a blended towards b by t
static Color Mix(Color a, Color b, float t)
{
  return Color(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t);
}

static const Color kWhite = { 1, 1, 1, 1 };
static const Color kBlack = { 0, 0, 0, 1 };

static TextFont TF(const std::wstring& family, float size, bool bold = false, bool italic = false)
{
  TextFont f;
  f.family = family;
  f.size = size;
  f.bold = bold;
  f.italic = italic;
  return f;
}

// ---------------------------------------------------------------------------
// Layout
// ---------------------------------------------------------------------------

// Places the display and every key for a W×H window (all the layouts: normal, wide, portrait, half, display-only)
void DesktopView::BuildLayout(float W, float H)
{
  std::vector<std::vector<KeyDef>> rows;
  _model.BuildRows(rows);

  // Rows above the digit block are shorter so the digits get more room
  const int firstDigitRow = (int)rows.size() - 4;
  auto rowHeight = [&](size_t i) { return i <= 1 ? TopRowHeight() : (int)i < firstDigitRow ? UpperRowHeight() : 1.f; };

  // Lower rounding also tightens the gaps and the window margins (at 0 the keys meet the accent line)
  const float gapR = 0.03f + 0.11f * RoundingK(), marginR = 0.24f * (0.35f + 0.65f * RoundingK());
  const float dispRows = kDisplayStatusRows + _model.set.stackDepth * DisplayLineRows();

  // Layouts, picked by the window size among those enabled in Settings ("Auto layout"):
  // landscape (wide windows), portrait full, portrait half (display and the rows under it) and
  // display only. When the window gets too short for one, the next smaller one is used.
  // The keyboard keeps working for everything.
  // The limit is in physical pixels, not scaled by DPI: the layouts change at the same window
  // size whatever the scaling (a scaled limit made them give way too early at 125 % and up)
  const float minUnit = 30.f;
  const size_t fullRows = rows.size();

  // Shrunk to the display by a title bar double-click: stays so until the height changes
  bool displayOnly = false;
  if (_model.set.displayOnly)
  {
    const int h = (int)std::lround(H);
    if (_displayOnlyH < 0) _displayOnlyH = h;
    if (h == _displayOnlyH) displayOnly = true;
    else { _model.set.displayOnly = false; _displayOnlyH = -1; }
  }

  // One key (a single button or both halves of a split key) per KeyDef, spread over x0..x1
  _layout.buttons.clear();
  bool placeUpper = false;    // the row being placed is above the digit block
  auto placeRow = [&](const std::vector<KeyDef>& row, float x0, float x1, float y, float rh, float gap)
  {
    // Logo row: the logo takes the place of the dec key below it, and the other keys line up
    // with hex..bin, inset by a small margin
    size_t first = 0;
    if (!row.empty() && row[0].style == S_Logo)
    {
      const float quarter = (x1 - x0 - gap * 3) * 0.25f;
      Button b = {};
      b.full = b.rc = RectF(x0, y, x0 + quarter, y + rh);
      b.style = S_Logo;
      b.label = row[0].label;
      b.cmd = row[0].cmd;
      b.enabled = true;
      _layout.buttons.push_back(b);
      const float inset = gap * 0.75f;
      x0 += quarter + gap + inset;
      x1 -= inset;
      first = 1;
    }

    // Keys are measured in columns: a key of weight 2 spans two columns and the gap between
    // them, so it lines up with two weight-1 keys of the rows above (enter vs. the function rows)
    float total = 0;
    for (size_t i = first; i < row.size(); i++) total += row[i].weight;
    const float col = (x1 - x0 - gap * (total - 1)) / total;
    float x = x0;
    for (size_t i = first; i < row.size(); i++)
    {
      const KeyDef& k = row[i];
      const float w = col * k.weight + gap * (k.weight - 1);
      if (k.style == S_Gap) { x += w + gap; continue; }

      Button b;
      b.full = RectF(x, y, x + w, y + rh);
      b.style = k.style;
      b.upper = placeUpper;
      if (k.cmd2)
      {
        // One key with two halves: each half is its own button for clicks and tooltips
        const float mid = x + w * 0.5f;
        for (int part = 0; part < 2; part++)
        {
          b.rc = part ? RectF(mid, y, x + w, y + rh) : RectF(x, y, mid, y + rh);
          b.split = part;
          b.label = part ? k.label2 : k.label;
          b.cmd = part ? k.cmd2 : k.cmd;
          b.active = false;
          b.shifted = false;
          b.enabled = _model.CmdEnabled(b.cmd);
          _layout.buttons.push_back(b);
        }
      }
      else
      {
        b.rc = b.full;
        b.label = k.label;
        b.cmd = k.cmd;
        b.active = k.active;
        b.shifted = k.shifted;
        b.enabled = _model.CmdEnabled(k.cmd);
        _layout.buttons.push_back(b);
      }

      x += w + gap;
    }
  };

  // Wide window: the upper rows (above the enter row) stay under the display on the left, the
  // enter and digit rows make a column of their own on the right. Both columns fill the height:
  // the display or the right column's rows stretch to match the taller one.
  const size_t leftCount = (size_t)firstDigitRow - 1;
  _layout.wide = false;
  const bool portraitOn = _model.set.layoutFull || _model.set.layoutHalf;

  // Landscape for wide windows, or for any window when it's the only layout with keys
  if (!displayOnly && _model.set.layoutLandscape && leftCount > 0 && (W > H * kWideAspect || !portraitOn))
  {
    // The display's share is sized for 4 stack lines whatever the line count, so adding lines
    // (drag handle) doesn't change the keys: the display just fits more, smaller lines
    float leftSum = kDisplayStatusRows + 4 * DisplayLineRows(), rightSum = 0;
    for (size_t i = 0; i < leftCount; i++) leftSum += rowHeight(i);

    // The right column's rows (enter + digits) are all equally tall: "Upper button rows" only
    // applies to the left column here
    const size_t rightCount = fullRows - leftCount;
    rightSum = (float)rightCount;
    const float u = (std::min)(H / (leftSum + leftCount * gapR + 2 * marginR),
                             H / (rightSum + (rightCount - 1) * gapR + 2 * marginR));
    // Too short: a smaller layout if there is one, else landscape anyway
    if (u >= minUnit || (!portraitOn && !_model.set.layoutDisplay))
    {
      _layout.wide = true;
      _layout.collapsed = false;
      _layout.unit = u;
      const float gap = u * gapR, m = u * marginR;

      // Columns split so that a function key and a digit key are about equally wide
      // (6 keys on the left, 4 × 1.2 + 1 on the right), with a margin-wide gap between them
      const float colGap = m;
      const float lx0 = m, lx1 = m + (W - 2 * m - colGap) * 0.5f, rx0 = lx1 + colGap, rx1 = W - m;
      _layout.colX = (lx1 + rx0) * 0.5f;

      // Left: upper rows at the bottom, the display takes the rest
      float rowsH = gap * (leftCount - 1);
      for (size_t i = 0; i < leftCount; i++) rowsH += u * rowHeight(i);
      const float dispTrim = u * 0.045f;
      float y = H - m - rowsH;
      const float dispOut = m * kDisplayWiden;

      // (on the right the same margin to the top background's edge as on the left)
      _layout.dispRect = RectF(lx0 - dispOut, m * (1 - kDisplayRaise), _layout.colX - (lx0 - dispOut), y - gap - dispTrim);
      const float hw = (std::max)(u * 1.2f, (lx1 - lx0) * 0.18f), hc = (lx0 + lx1) * 0.5f;
      _layout.handleRect = RectF(hc - hw, 0, hc + hw, _layout.dispRect.top + u * 0.06f);
      placeUpper = true;
      for (size_t i = 0; i < leftCount; i++)
      {
        const float rh = u * rowHeight(i);
        placeRow(rows[i], lx0, lx1, y, rh, gap);
        y += rh + gap;
      }

      // Right: equal rows filling the height. The enter row: backspace, EE and ± over the first
      // three digit columns, enter wide from the 9 column to the edge. LASTx moves onto the
      // x⇄y key, as its lower half.
      const float rh = (H - 2 * m - gap * (rightCount - 1)) / rightCount;
      const std::vector<KeyDef>& er = rows[leftCount];
      const KeyDef *lastX = nullptr, *back = nullptr, *enter = nullptr;
      std::vector<const KeyDef*> others;
      for (const KeyDef& k : er)
      {
        if (k.cmd == OPC(LastX)) lastX = &k;
        else if (k.cmd == C_Back) back = &k;
        else if (k.cmd == C_Enter) enter = &k;
        else others.push_back(&k);
      }

      const bool custom = lastX && back && enter && others.size() == 2;
      std::wstring swapLabel;
      y = m;
      for (size_t i = leftCount; i < fullRows; i++)
      {
        placeUpper = (int)i < firstDigitRow;
        const float h = rh;
        if (custom && i == leftCount)
        {
          // The digit block's columns (from its second row: no split keys there)
          const size_t s0 = _layout.buttons.size();
          placeRow(rows[(size_t)firstDigitRow + 1], rx0, rx1, y, h, gap);
          std::vector<RectF> cols;
          for (size_t j = s0; j < _layout.buttons.size(); j++)
            if (cols.empty() || cols.back().left != _layout.buttons[j].full.left) cols.push_back(_layout.buttons[j].full);

          _layout.buttons.resize(s0);
          if (cols.size() >= 4)
          {
            placeRow({ *back }, cols[0].left, cols[0].right, y, h, gap);
            placeRow({ *others[0] }, cols[1].left, cols[1].right, y, h, gap);
            placeRow({ *others[1] }, cols[2].left, cols[2].right, y, h, gap);
            placeRow({ *enter }, cols[3].left, rx1, y, h, gap);
            y += h + gap;
            continue;
          }
        }

        if (custom && i > leftCount)
        {
          std::vector<KeyDef> row = rows[i];
          for (KeyDef& k : row)
            if (k.cmd == OPC(Swap) && !k.cmd2) { k.cmd2 = lastX->cmd; k.label2 = lastX->label.c_str(); swapLabel = k.label; }
          placeRow(row, rx0, rx1, y, h, gap);
        }
        else placeRow(rows[i], rx0, rx1, y, h, gap);
        y += h + gap;
      }

      // x⇄y over LASTx: the halves one above the other
      if (custom)
        for (Button& b : _layout.buttons)
        {
          if (b.split != 0 && b.split != 1) continue;
          if (!(b.split == 0 ? b.cmd == OPC(Swap) : b.cmd == OPC(LastX))) continue;

          const float mid = (b.full.top + b.full.bottom) * 0.5f;
          b.rc = b.split == 0 ? RectF(b.full.left, b.full.top, b.full.right, mid)
                              : RectF(b.full.left, mid, b.full.right, b.full.bottom);
          b.otherLabel = b.split == 0 ? lastX->label : swapLabel;
          b.split += 2;
        }
      return;
    }
  }

  // Portrait: the enabled layouts from the largest down; the first that fits, else the smallest.
  // Portrait half has the rows above the digits, enter row included.
  const size_t halfRows = leftCount + 1;
  std::vector<size_t> stages;
  if (displayOnly) stages.push_back(0);
  else
  {
    if (_model.set.layoutFull) stages.push_back(fullRows);
    if (_model.set.layoutHalf) stages.push_back(halfRows);
    if (_model.set.layoutDisplay || stages.empty()) stages.push_back(0);
  }

  float u = 0;
  for (size_t count : stages)
  {
    float rowSum = 0;
    size_t counted = 0;
    for (size_t i = 0; i < count; i++) { rowSum += rowHeight(i); counted++; }
    u = H / (rowSum + dispRows + counted * gapR + 2 * marginR);
    rows.resize(count);

    // Full gives way to half early: small digit keys aren't worth it (the keyboard has them)
    if (u >= (count == fullRows ? minUnit * 1.6f : minUnit)) break;
  }

  if (rows.size() == halfRows)
  {
    // Without the digit block, enter (the keyboard has it) becomes undo / redo, and
    // backspace becomes x⇄y, which lived in the digit block
    for (KeyDef& k : rows[leftCount])
    {
      if (k.cmd == C_Enter)
      {
        k.label = L"↶"; k.cmd = C_Undo;
        k.label2 = L"↷"; k.cmd2 = C_Redo;
      }
      else if (k.cmd == C_Back)
      {
        k.label = L"x⇄y"; k.cmd = OPC(Swap); k.style = S_Fn;
      }
    }
  }

  // "Collapsed" = smaller than the largest enabled portrait layout (Maximize brings that back)
  const size_t largest = _model.set.layoutFull ? fullRows : _model.set.layoutHalf ? halfRows : (_model.set.layoutLandscape ? fullRows : 0);
  _layout.collapsed = rows.size() < largest;
  float gap = u * gapR, m = u * marginR;
  _layout.unit = u;

  // The display gives up a sliver of height so the gap below it is a bit wider than between buttons
  const float dispTrim = rows.empty() ? 0.f : u * 0.045f;

  // The display reaches a little into the side and top margins, wider than the key rows
  const float dispOut = m * kDisplayWiden;
  _layout.dispRect = RectF(m - dispOut, m * (1 - kDisplayRaise), W - m + dispOut, m + u * dispRows - dispTrim);
  float hw = (std::max)(u * 1.2f, W * 0.18f);
  _layout.handleRect = RectF(W * 0.5f - hw, 0, W * 0.5f + hw, _layout.dispRect.top + u * 0.06f);
  float y = _layout.dispRect.bottom + dispTrim + gap;
  for (size_t ri = 0; ri < rows.size(); ri++)
  {
    const float rh = u * rowHeight(ri);
    placeUpper = (int)ri < firstDigitRow;
    placeRow(rows[ri], m, W - m, y, rh, gap);
    y += rh + gap;
  }
}

// ---------------------------------------------------------------------------
// Drawing
// ---------------------------------------------------------------------------

// One key: body (gradients, edge, shadow when effects are on), label, split halves
void DesktopView::DrawButton(Painter& p, const Button& b, int idx)
{
  const float bw = b.rc.right - b.rc.left, bh = b.rc.bottom - b.rc.top;
  if (b.style == S_Logo)
  {
    const float size = bh * 0.5f * 1.15f;    // fixed: not affected by the button font size setting

    // (nor by the button font: the logo is always in logoFont)
    const RectF lr = RectF(b.rc.left + bw * 0.04f, b.rc.top, b.rc.right, b.rc.bottom);
    p.DrawString(b.label, lr, TF(_logoFont, size, true, true), ThemeColor(TC_FnText), TextAlign::Leading);

    // Small, dimmer version number right after the logo, on the same baseline, if it fits
    const float vs = size * 0.5f;
    const TextMetrics logo = p.Measure(b.label, TF(_logoFont, size, true, true));
    const TextMetrics ver = p.Measure(CGCALC_VERSION_NUM_W, TF(_logoFont, vs, false));
    const float vx = lr.left + logo.width + size * 0.25f;

    // Both are centered vertically in the key; move the version so the baselines match
    const float dy = ((bh - logo.height) * 0.5f + logo.baseline) - ((bh - ver.height) * 0.5f + ver.baseline);
    if (logo.width > 0 && vx + vs * 1.6f < lr.right)
      p.DrawString(CGCALC_VERSION_NUM_W, RectF(vx, lr.top + dy, lr.right, lr.bottom + dy),
                   TF(_logoFont, vs), ThemeColor(TC_FnText, 0.4f), TextAlign::Leading);
    return;
  }

  int bgIdx = TC_FnButton, fgIdx = TC_FnText;
  switch (b.style)
  {
  case S_Num:    bgIdx = TC_NumButton; fgIdx = TC_NumText; break;
  case S_Op:     bgIdx = TC_OpButton;  fgIdx = TC_OpText; break;
  case S_Accent: bgIdx = TC_Accent;    fgIdx = TC_AccentText; break;
  case S_Danger: if (!ActiveTheme(set()).plainDangerKeys) { bgIdx = TC_Danger; fgIdx = TC_DangerText; } break;
  }

  // The stack keys (also LASTx / TAKEx as the lower half of the x⇄y key)
  if (b.style == S_Fn && (b.cmd == OPC(Swap) || b.cmd == OPC(RollDown) || b.cmd == OPC(RollUp) || (b.split == 3 && b.cmd == OPC(LastX))))
  { bgIdx = TC_StackButton; fgIdx = TC_StackText; }
  if (b.shifted) { bgIdx = TC_SecondButton; fgIdx = TC_SecondText; }
  if (b.active) { bgIdx = TC_Toggle; fgIdx = TC_ToggleText; }
  if (KeyRadLook(b)) fgIdx = TC_RadText;

  const bool isPressed = KeyPressedLook(b, idx);
  const bool isHover = KeyHoverLook(b, idx);
  Color c = ThemeColor(bgIdx);

  // Digit keys: a band of the digit accent color along the bottom, under the effects
  const bool band = b.style == S_Num && ActiveTheme(set()).c[TC_DigitAccent] != ActiveTheme(set()).c[TC_NumButton];
  Color bandCol = ThemeColor(TC_DigitAccent);
  if (isPressed) { c = Mix(c, kBlack, 0.2f); bandCol = Mix(bandCol, kBlack, 0.2f); }
  else if (isHover) { c = Mix(c, kWhite, 0.1f); bandCol = Mix(bandCol, kWhite, 0.1f); }

  // The rows above the digit block: effects 40 % stronger (at most 100 %)
  const float e = b.upper ? (std::min)(1.f, EffectsK() * 1.4f) : EffectsK();

  // A split key is drawn as one button, clipped to this half. (Upper / lower halves: sized by the
  // whole key's height.)
  const bool split = b.split >= 0, vsplit = b.split >= 2;
  const float kh = vsplit ? b.full.bottom - b.full.top : bh;
  RectF r = split ? b.full : b.rc;
  const float rad = (std::min)(r.right - r.left, kh) * KeyRadiusK();
  const float drop = (std::max)(1.f, kh * 0.045f) * e;
  if (isPressed) { r.top += drop * 0.6f; r.bottom += drop * 0.6f; }
  if (vsplit) p.PushClip(RectF(b.rc.left - bw, b.split == 2 ? b.rc.top - kh : b.rc.top,
                               b.rc.right + bw, b.split == 2 ? b.rc.bottom : b.rc.bottom + kh));
  else if (split) p.PushClip(RectF(b.rc.left, b.rc.top - bh, b.rc.right, b.rc.bottom + bh));

  if (e > 0 && !isPressed)
  {
    const RectF s = RectF(r.left, r.top + drop, r.right, r.bottom + drop);
    p.FillRoundedRect(s, rad, rad, Color(0, 0, 0, 0.5f * e));
  }

  if (band)
  {
    // The key flat, the band along its bottom between the rounded corners; the effects' shading goes over both
    p.FillRoundedRect(r, rad, rad, c);
    const float in = rad + kh * 0.06f;
    const float gap = (std::max)(1.5f, kh * 0.05f), bandH = (std::max)(1.f, kh * 0.035f);   // (the band ends a gap above the bottom edge)
    if (r.right - r.left > 2 * in)
    {
      // Fades out at both ends
      const float x0 = r.left + in, x1 = r.right - in;
      const float f = (std::min)(0.15f, kh * 0.075f / (x1 - x0));
      Color clear = bandCol; clear.a *= 1.f - (std::min)(1.f, EffectsK() * 2.f);   // (fades fully at effects 50 % and more)
      Paint bandPaint = Paint::LinearGradient(PointF(x0, 0), PointF(x1, 0), clear, clear);
      bandPaint.stops = { { 0.f, clear }, { f, bandCol }, { 1.f - f, bandCol }, { 1.f, clear } };
      p.FillRect(RectF(x0, r.bottom - gap - bandH, x1, r.bottom - gap), bandPaint);
    }
  }

  if (e > 0)
  {
    if (band) p.FillRoundedRect(r, rad, rad, Paint::VerticalGradient(r.top, r.bottom, Color(1, 1, 1, 0.25f * e), Color(0, 0, 0, 0.22f * e)));
    else p.FillRoundedRect(r, rad, rad, Paint::VerticalGradient(r.top, r.bottom, Mix(c, kWhite, 0.25f * e), Mix(c, kBlack, 0.22f * e)));
    p.StrokeRoundedRect(r, rad, rad, Color(0, 0, 0, 0.55f * e), 1.f);

    // Soft highlight along the top edge
    const float in = 1.5f;
    p.StrokeRoundedRect(RectF(r.left + in, r.top + in, r.right - in, r.bottom - in), (std::max)(0.f, rad - in), (std::max)(0.f, rad - in),
                        Paint::VerticalGradient(r.top, r.bottom, Color(1, 1, 1, 0.4f * e), Color(1, 1, 1, 0), 0.5f), 1.f);
  }
  else if (!band)
  {
    p.FillRoundedRect(r, rad, rad, c);
  }

  if (split)
  {
    p.PopClip();
    if (b.split == 1)
    {
      // Darker divider line in the middle of the key
      const float lx = std::floor(b.rc.left) + 0.5f, inset = bh * 0.16f;

      // (on a very dark key darker doesn't show: then a line toward the text color)
      const Color kc = ThemeColor(bgIdx);
      const float lum = 0.2126f * kc.r + 0.7152f * kc.g + 0.0722f * kc.b;
      p.DrawLine(PointF(lx, b.full.top + inset), PointF(lx, b.full.bottom - inset),
                 lum < 0.12f ? Mix(kc, ThemeColor(fgIdx), 0.15f) : Mix(kc, kBlack, 0.4f), (std::max)(1.f, bh * 0.025f));
    }
    else if (b.split == 3)
    {
      // Upper / lower halves: a line across the middle
      const float ly = std::floor(b.rc.top) + 0.5f, inset = bw * 0.12f;
      const Color kc = ThemeColor(bgIdx);
      const float lum = 0.2126f * kc.r + 0.7152f * kc.g + 0.0722f * kc.b;
      p.DrawLine(PointF(b.full.left + inset, ly), PointF(b.full.right - inset, ly),
                 lum < 0.12f ? Mix(kc, ThemeColor(fgIdx), 0.3f) : Mix(kc, kBlack, 0.4f), (std::max)(1.f, kh * 0.02f));
    }

    r = b.rc;
    if (isPressed) { r.top += drop * 0.6f; r.bottom += drop * 0.6f; }
  }

  float size = (std::min)(bh * 0.42f, bw * 0.36f);

  // Single symbol labels (operators, arrows) read better a bit larger
  if (b.label.size() == 1 && !iswalnum(b.label[0]) && b.label[0] != L'.') size = (std::min)(bh * 0.6f, bw * 0.55f);
  if (b.split == 0 || b.split == 1) size = (std::min)(bh * 0.55f, bw * 0.8f);  // half-width keys
  if (vsplit) size = (std::min)(bh * 0.62f, bw * 0.36f);

  // (hex digit pairs: the same size as the digit keys, measured on the whole key)
  if ((b.split == 0 || b.split == 1) && b.style == S_Num) size = (std::min)(bh * 0.42f, (b.full.right - b.full.left) * 0.36f);
  if (b.cmd == C_Enter) size = (std::min)(bh * 0.5f, bw * 0.28f);

  // Low rounding makes the keys bigger (thinner gaps); keep the labels about the same size and
  // leave more room around them
  const float k = RoundingK();
  size *= set().buttonFontPct / 100.f * (0.86f + 0.14f * k);
  const float pad = bw * (0.07f + 0.07f * (1 - k));
  if (vsplit && !b.otherLabel.empty())
  {
    // Both halves' labels the same size: the one that needs it smaller decides
    const float w1 = p.Width(b.label, TF(set().buttonFont, size)), w2 = p.Width(b.otherLabel, TF(set().buttonFont, size));
    const float avail = bw - 2 * pad, wmax = (std::max)(w1, w2);
    if (wmax > avail && wmax > 0) size *= avail / wmax;
  }

  const RectF tr = RectF(r.left + pad, r.top, r.right - pad, r.bottom);
  p.DrawString(b.label, tr, TF(set().buttonFont, size), ThemeColor(fgIdx, b.enabled ? 1.f : 0.3f), TextAlign::Center);
}

// Scroll of the stack lines (pixels, 0 = X at the bottom)
void DesktopView::SetStackScroll(float px, bool animate)
{
  _stackScrollTarget = std::clamp(px, 0.f, _maxStackScroll);
  if (!animate) _stackScroll = _stackScrollTarget;
}

// The display: status line, stack lines, entry cursor, scroll bar
void DesktopView::DrawDisplay(Painter& p, unsigned long long nowMs)
{
  const RectF d = _layout.dispRect;
  const float u = _layout.unit;
  const float e = EffectsK();
  const float rad = u * 0.14f * RoundingK();
  const std::wstring& font = set().displayFont;

  // Drag handle in the margin above the display
  {
    float cx = (_layout.handleRect.left + _layout.handleRect.right) * 0.5f, hw = u * 0.5f;
    float cy = d.top * 0.5f, th = (std::max)(2.f, u * 0.05f);

    // Normally a faint function-text line; on a very light top background a soft dark one instead
    const bool lit = (set().hoverEffects && _input.handleHover) || _input.dragging;
    const Color top = ThemeColor(TC_TopBackground);
    const Color hc = 0.2126f * top.r + 0.7152f * top.g + 0.0722f * top.b > 0.6f ? Color(0, 0, 0, lit ? 0.45f : 0.18f)
                                                                                  : ThemeColor(TC_FnText, lit ? 0.7f : 0.25f);
    p.FillRoundedRect(RectF(cx - hw, cy - th * 0.5f, cx + hw, cy + th * 0.5f), th * 0.5f, th * 0.5f, hc);
  }

  p.FillRoundedRect(d, rad, rad, ThemeColor(TC_DisplayBg));

  // (no edge when the display has the top background's color: it blends in)
  const Theme& th = ActiveTheme(set());
  if (e > 0 && th.c[TC_DisplayBg] != th.c[TC_TopBackground]) p.StrokeRoundedRect(d, rad, rad, Color(0, 0, 0, 0.5f * e), 1.f);

  const Color labelCol = ThemeColor(TC_DisplayLabel);
  const Color textCol = ThemeColor(TC_DisplayText);
  const float pad = u * 0.2f;
  const float statusH = u * 0.45f;

  // Stack scroll: the line height is known before the lines, so the lines past the depth that
  // the scroll shows can be asked for
  const int depth = (std::max)(1, _model.set.ActiveDepth());
  const float bottom = d.bottom - pad * 0.4f;
  const float lh = (bottom - (d.top + statusH)) / depth;
  _stackLineH = lh;
  bool animating = false;
  if (_stackScroll != _stackScrollTarget)
  {
    // Eases toward the target (a frame's step from the time since the last one)
    const float dt = _scrollAnimating ? (float)(std::min)(nowMs - _lastScrollMs, 50ull) : 16.f;
    _stackScroll += (_stackScrollTarget - _stackScroll) * (1.f - std::exp(-dt / 60.f));
    if (std::fabs(_stackScrollTarget - _stackScroll) < 0.5f) _stackScroll = _stackScrollTarget;
    else animating = true;
  }

  _scrollAnimating = animating;
  _lastScrollMs = nowMs;
  const float scrollMax = (std::max)(_stackScroll, _stackScrollTarget);
  const int extra = scrollMax > 0 && lh > 0 ? (int)std::ceil(scrollMax / lh) + 1 : 0;

  // What to show comes from the model; this draws it
  const DisplayState ds = _model.GetDisplay(nowMs, extra);
  _redrawAfterMs = ds.redrawAfterMs;

  const int levels = ds.memoryOnly ? 0 : (int)_model.calc.GetState().stack.size() + (_model.calc.HasEntry() ? 1 : 0);

  // Memory lines above the stack: at the top, or (when they don't fit there) right above the stack
  const int memCount = (int)ds.memory.size();
  const int memFirst = UiModel::MemoryFirstRow(memCount, ds.stackRows, depth, ds.memoryGap);
  const int rows = memCount ? (std::max)(levels, memFirst + memCount) : levels;
  _maxStackScroll = (std::max)(0, rows - depth) * lh;
  std::wstring sig = std::to_wstring(levels) + L'/' + std::to_wstring(memCount) + (ds.memoryOnly ? L"m" : L"");
  for (int i = 0; i < depth && i < (int)ds.lines.size(); i++) { sig += L'|'; sig += ds.lines[(size_t)i].text; }
  if (sig != _shownSig) { _shownSig = sig; _stackScrollTarget = 0; }     // a change: back to X
  _stackScrollTarget = std::clamp(_stackScrollTarget, 0.f, _maxStackScroll);
  _stackScroll = (std::max)(0.f, _stackScroll);
  if (_stackScroll != _stackScrollTarget)
  {
    _scrollAnimating = true;
    _redrawAfterMs = _redrawAfterMs < 0 ? 15 : (std::min)(_redrawAfterMs, 15ll);
  }

  const float scroll = _stackScroll;

  // Status line: modes on the left, message or stack size on the right
  const std::wstring& left = ds.modes;
  TextSpan floatSpan = { (uint32_t)ds.modesHlStart, (uint32_t)ds.modesHlLen, ThemeColor(TC_DisplayWarning) };   // float mode, or integer mode
  const std::wstring& right = ds.status;
  const Color rightCol = ds.statusIsError ? ThemeColor(TC_DisplayWarning) : labelCol;
  const bool cueValues = ds.cueValues, cueModes = ds.cueModes;

  // During the cue the text is drawn faded, not hidden
  auto cueCol = [](Color c, bool on) { if (on) c.a *= kCueAlpha; return c; };
  floatSpan.color = cueCol(floatSpan.color, cueModes);
  const Color valueCol = cueCol(textCol, cueValues), warnCol = cueCol(ThemeColor(TC_DisplayWarning), cueValues);

  const float sw = d.right - d.left - 2 * pad;
  const float sy0 = d.top + u * 0.06f, sy1 = d.top + statusH;
  const float fs = statusH * 0.55f;

  // The message gets the room the modes don't use (messages can be longer than "stack size: n")
  const float gap = fs * 1.2f;
  const float leftW = (std::min)(sw * 0.6f, p.Width(left, TF(font, fs, true)) + 1.f);
  const float split = (std::max)(d.left + pad + leftW + gap, d.right - pad - (std::max)(p.Width(right, TF(font, fs, true)) + 1.f, sw * 0.4f));
  p.DrawString(left, RectF(d.left + pad, sy0, (std::min)(split, d.left + pad + sw * 0.6f), sy1), TF(font, fs, true),
               cueCol(labelCol, cueModes), TextAlign::Leading, nullptr, &floatSpan);
  p.DrawString(right, RectF(split, sy0, d.right - pad, sy1), TF(font, fs, true), cueCol(rightCol, cueValues), TextAlign::Trailing);

  // Stack lines, X at the bottom. Scrolled: moved down, clipped to the stack area under the status line.
  _entryChars.clear();
  _valueTips.clear();
  if (scroll > 0) p.PushClip(RectF(d.left, sy1, d.right, d.bottom));

  // Stack labels: the name centered in a column as wide as the widest name, the colons after it
  // in a column (all shrunk together if they don't fit)
  auto labelName = [](const std::wstring& s) { return !s.empty() && s.back() == L':' ? s.substr(0, s.size() - 1) : s; };
  float labelSize = (std::min)(lh * 0.5f, u * 0.4f);
  float nameW = 0;
  for (const DisplayLine& line : ds.lines) nameW = (std::max)(nameW, p.Width(labelName(line.label), TF(font, labelSize)));
  const float colonW = p.Width(L":", TF(font, labelSize));
  if (nameW + colonW > lh * 1.1f) { const float k = lh * 1.1f / (nameW + colonW); labelSize *= k; nameW *= k; }
  const TextFont labelFont = TF(font, labelSize);

  for (int level = 0; level < (int)ds.lines.size(); level++)
  {
    const DisplayLine& line = ds.lines[(size_t)level];
    float y1 = bottom - level * lh + scroll, y0 = y1 - lh;
    if (y0 >= d.bottom || y1 <= sy1) continue;
    if (ds.memoryOnly) break;                                         // ('m' held: no stack lines)
    if (level >= memFirst && level < memFirst + memCount) continue;   // (a memory line there)

    const RectF lr = RectF(d.left + pad, y0, d.left + pad + lh * 1.1f, y1);
    const std::wstring name = labelName(line.label);
    p.DrawString(name, RectF(d.left + pad, y0, d.left + pad + nameW, y1), labelFont, labelCol, TextAlign::Center);
    if (name.size() < line.label.size())
      p.DrawString(L":", RectF(d.left + pad + nameW, y0, d.left + pad + lh * 1.1f, y1), labelFont, labelCol, TextAlign::Leading);

    std::wstring text = line.text;
    const bool isEntry = line.isEntry;
    RectF vr = RectF(lr.right, y0, d.right - pad, y1);

    // (the line height already follows the font size partly: the rest goes to the font)
    float size = lh * 0.8f * set().displayFontPct / 100.f / (DisplayLineScale() * kDisplayLineSpacing);

    // A vector too long to be readable (shrunk below kMinVectorScale) gets fewer digits instead
    if (!line.shortText.empty() && p.Width(text, TF(font, size)) * kMinVectorScale > vr.right - vr.left)
      text = line.shortText;

    // Float bits in binary: a long vector gets one component per line, small enough for all
    // of them to fit in this stack line
    bool wrapped = false;
    if (line.bitsVectorN && p.Width(text, TF(font, size)) * kMinVectorScale > vr.right - vr.left)
    {
      // (a vec4 as two lines of two)
      const int n = line.bitsVectorN;
      const int perLine = n == 4 ? 2 : 1;
      int sep = 0;
      for (size_t pos = 0; (pos = text.find(L",  ", pos)) != std::wstring::npos; pos += 2)
        if (++sep % perLine == 0) text.replace(pos, 3, L",\n");

      const int lines = (n + perLine - 1) / perLine;
      size = (std::min)(size, lh / (lines * 1.3f));     // about the font's line spacing
      wrapped = true;
    }

    if (!isEntry && line.inexact)
      _valueTips.push_back({ RectF(lr.left, (std::max)(y0, sy1), vr.right, (std::min)(y1, d.bottom)), line.exact });

    if (isEntry)
    {
      float cw = (std::max)(1.5f, lh * 0.05f);

      // The cursor is in the accent color, unless that hardly shows on the display (Windows
      // theme: the accent is a gray key color): then a gray between the display's text and background
      Color cursor = ThemeColor(TC_Accent);
      const Color dispBg = ThemeColor(TC_DisplayBg);
      const float dr = cursor.r - dispBg.r, dg = cursor.g - dispBg.g, db = cursor.b - dispBg.b;
      if (dr * dr + dg * dg + db * db < 0.2f * 0.2f) cursor = Mix(dispBg, ThemeColor(TC_DisplayText), 0.5f);
      const Color cursorCol = cueCol(cursor, cueValues);
      const float cursorRight = vr.right;
      vr.right -= cw * 3;
      _entryY0 = y0;
      _entryY1 = y1;
      const size_t cpos = ds.cursorPos;

      // Too long to stay readable (a vec4 being edited, say): it shrinks only down to kMinVectorScale
      // and scrolls so that the cursor stays in view, with ‹ / › where text is hidden
      const float avail = vr.right - vr.left;
      if (avail > 0 && p.Width(text, TF(font, size)) * kMinVectorScale > avail)
      {
        const float ts = size * kMinVectorScale;
        const float tw = p.Width(text, TF(font, ts));
        const float arrowW = p.Width(L"‹", TF(font, ts)) * 1.5f;
        const float viewL = vr.left + arrowW, viewR = vr.right - arrowW, viewW = viewR - viewL;
        const float cx = cpos == 0 ? 0.f : p.Width(text.substr(0, cpos), TF(font, ts));
        const float margin = (std::min)(viewW * 0.2f, ts);
        if (cx < _entryScroll + margin) _entryScroll = cx - margin;
        if (cx > _entryScroll + viewW - margin) _entryScroll = cx - viewW + margin;
        _entryScroll = std::clamp(_entryScroll, 0.f, (std::max)(0.f, tw - viewW));
        const float x0 = viewL - _entryScroll;
        p.PushClip(RectF(viewL, y0, viewR, y1));
        p.DrawString(text, RectF(x0, y0, x0 + tw + ts, y1), TF(font, ts), valueCol, TextAlign::Leading, &_entryChars);
        p.PopClip();

        // Hidden characters can't be clicked
        for (auto& r : _entryChars)
          if (r.second <= viewL || r.first >= viewR) r = { -1e6f, -1e6f };

        if (_entryScroll > 0.5f)
          p.DrawString(L"‹", RectF(vr.left, y0, viewL, y1), TF(font, ts), labelCol, TextAlign::Leading);

        if (_entryScroll < tw - viewW - 0.5f)
          p.DrawString(L"›", RectF(viewR, y0, vr.right, y1), TF(font, ts), labelCol, TextAlign::Trailing);

        const float bx = std::clamp(x0 + cx, viewL, viewR);
        p.FillRect(RectF(bx - cw * 0.5f, y0 + lh * 0.15f, bx + cw * 0.5f, y1 - lh * 0.1f), cursorCol);
        continue;
      }

      _entryScroll = 0;
      p.DrawString(text, vr, TF(font, size), valueCol, TextAlign::Trailing, &_entryChars);

      // At the end of the entry the cursor is a bar right of the text; inside it, the same bar between characters
      if (cpos >= text.size() || _entryChars.size() != text.size())
        p.FillRect(RectF(cursorRight - cw, y0 + lh * 0.15f, cursorRight, y1 - lh * 0.1f), cursorCol);
      else
      {
        const float cx = cpos == 0 ? _entryChars[0].first
                                   : (_entryChars[cpos - 1].second + _entryChars[cpos].first) * 0.5f;
        const float w = cw;    // as wide as the bar at the end
        p.FillRect(RectF(cx - w * 0.5f, y0 + lh * 0.15f, cx + w * 0.5f, y1 - lh * 0.1f), cursorCol);
      }

      continue;
    }

    // Unit vector: its ¹ drawn smaller than the font's own superscript, top-aligned with it
    if (!text.empty() && text.back() == L'¹')
    {
      text.pop_back();
      const float ms = size * 0.6f;
      const float mw = p.Width(L"¹", TF(font, ms));
      const float up = (size - ms) * 0.1f;
      p.DrawString(L"¹", RectF(vr.right - mw, y0 - up, vr.right, y1 - up), TF(font, ms), valueCol, TextAlign::Trailing);
      vr.right -= mw;
    }

    if (level == 0 && !text.empty() && !wrapped)
    {
      // Remember X's character positions: clicking a digit starts editing X
      _entryY0 = y0;
      _entryY1 = y1;
      _model.SetShownX(text);
      p.DrawString(text, vr, TF(font, size), line.inexact ? warnCol : valueCol, TextAlign::Trailing, &_entryChars);
      continue;
    }

    p.DrawString(text, vr, TF(font, size), line.inexact ? warnCol : valueCol, TextAlign::Trailing);
  }

  // Memory: "name: value" lines (the newest lowest), a line between them and the stack
  _memRects.clear();
  if (memCount)
  {
    // (clipped under the status line also when not scrolled: lines above the display are cut there)
    if (scroll <= 0) p.PushClip(RectF(d.left, sy1, d.right, d.bottom));
    // A line between the stack and the memory. With no empty rows between them, the memory rows
    // shrink (their text with them) to make a gap
    const int freeRows = memFirst - ds.stackRows;
    const float gapH = ds.memoryOnly || freeRows > 0 ? 0.f : lh * 0.35f;
    // (the gap is taken from the memory rows on the display; ones above it, scrolled to, keep the pitch)
    const int memShown = std::clamp(depth - memFirst, 1, memCount);
    const float mlh = lh - gapH / memShown, k = mlh / lh;
    const float memBottom = bottom - memFirst * lh + scroll;
    const float lineW = (std::max)(1.f, std::round(u * 0.025f));
    const float inset = pad;     // (as wide as the stack lines)

    const float size = k * lh * 0.8f * set().displayFontPct / 100.f / (DisplayLineScale() * kDisplayLineSpacing);
    const TextFont memLabelFont = TF(font, labelSize * k);

    // In the middle of the visible space: from the bottom of the lowest memory value's digits to the
    // top of the text in the stack row under it (its value, or for an empty row its label). Text
    // centered in a row: digits from about 0.29 font sizes above the center to 0.41 below it.
    const float memTextBottom = memBottom - gapH - mlh * 0.5f + size * 0.41f;
    const float stackTextTop = memBottom + lh * 0.5f - (freeRows > 0 ? labelSize : size / k) * 0.29f;
    const float ly = std::round((memTextBottom + stackTextTop) * 0.5f);
    if (!ds.memoryOnly && ly > sy1 && ly < d.bottom) p.FillRect(RectF(d.left + inset, ly - lineW * 0.5f, d.right - inset, ly + lineW * 0.5f), Color(labelCol.r, labelCol.g, labelCol.b, labelCol.a * 0.15f));

    for (int i = 0; i < memCount; i++)
    {
      const UiModel::MemoryLine& m = ds.memory[(size_t)i];
      const float y1 = memBottom - gapH - (memCount - 1 - i) * mlh, y0 = y1 - mlh;
      if (y0 >= d.bottom || y1 <= sy1 + 0.5f) continue;   // (+0.5: rounding at the edge)

      // The name as the stack labels: centered in their name column and the colon in its column when
      // it fits there, else starting where their letters do; centered in the row as they are
      const float nW = p.Width(m.name, memLabelFont), cW = p.Width(L":", memLabelFont);
      const bool inColumn = nW <= nameW;
      const float nameX = inColumn ? d.left + pad + (nameW - nW) * 0.5f
                                   : d.left + pad + (std::max)(0.f, (nameW - p.Width(L"X", labelFont)) * 0.5f);
      const float nameEnd = inColumn ? d.left + pad + nameW + cW : nameX + nW + cW;

      // The value with as many digits as fit next to the name
      const RectF vr((std::max)(nameEnd + 1.f, d.left + pad + lh * 1.1f) + lh * 0.1f, y0, d.right - pad, y1);
      size_t t = 0;
      while (t + 1 < m.texts.size() && p.Width(m.texts[t], TF(font, size)) > vr.right - vr.left) t++;

      if (inColumn)
      {
        p.DrawString(m.name, RectF(nameX, y0, nameX + nW + 1.f, y1), memLabelFont, labelCol, TextAlign::Leading);
        p.DrawString(L":", RectF(d.left + pad + nameW, y0, nameEnd + 1.f, y1), memLabelFont, labelCol, TextAlign::Leading);
      }
      else p.DrawString(m.name + L":", RectF(nameX, y0, (std::min)(nameEnd + 1.f, d.left + (d.right - d.left) * 0.5f), y1), memLabelFont, labelCol, TextAlign::Leading);
      p.DrawString(m.texts[t], vr, TF(font, size), cueCol(labelCol, cueValues), TextAlign::Trailing);   // (label color: apart from the stack)

      const RectF hit(d.left, (std::max)(y0, sy1), d.right, (std::min)(y1, d.bottom));
      if (t > 0) _valueTips.push_back({ hit, m.texts[0] });
      _memRects.push_back({ hit, i });
    }

    if (scroll <= 0) p.PopClip();
  }

  if (scroll > 0)
  {
    p.PopClip();
    _entryChars.clear();     // (no digit clicks while scrolled)
  }
}

// Top background around the display, the normal background from the first button row down, with
// a short gradient between them; and the accent line framing the button area
void DesktopView::DrawBackground(Painter& p, float W, float H)
{
  const Theme& theme = ActiveTheme(set());
  const float split = _layout.buttons.empty() ? 0.f : (_layout.dispRect.bottom + _layout.buttons.front().rc.top) * 0.5f;
  const Color topCol = ThemeColor(TC_TopBackground), bgCol = ThemeColor(TC_Background);
  const bool twoTone = theme.c[TC_TopBackground] != theme.c[TC_Background] && !_layout.buttons.empty();
  const float h = std::clamp(_layout.unit * 0.03f, 1.f, 4.f) * 0.5f;    // half the gradient height
  if (_layout.wide)
  {
    // Wide layout: the top background only around the display, in the left column
    p.Clear(bgCol);
    if (twoTone)
    {
      p.FillRect(RectF(0, 0, _layout.colX - h, split - h), topCol);
      p.FillRect(RectF(0, split - h, _layout.colX - h, split + h), Paint::VerticalGradient(split - h, split + h, topCol, bgCol));
      p.FillRect(RectF(_layout.colX - h, 0, _layout.colX + h, split - h), Paint::LinearGradient(PointF(_layout.colX - h, 0), PointF(_layout.colX + h, 0), topCol, bgCol));
    }
  }
  else
  {
    p.Clear(topCol);

    // The gradient keeps its end color past the end: fills everything below the split
    if (twoTone) p.FillRect(RectF(0, split - h, W, H), Paint::VerticalGradient(split - h, split + h, topCol, bgCol));
  }

  // Accent line framing the button area on the left, bottom and right. With effects it fades out
  // towards the top.
  if (_layout.buttons.empty() || theme.c[TC_AccentLine] == theme.c[TC_Background]) return;

  const float m = _layout.buttons.front().rc.left;
  const float ws = std::clamp(_layout.unit * 0.025f, 1.f, 3.f);    // sides
  const float wb = std::clamp(_layout.unit * 0.055f, 1.5f, 5.5f);  // bottom, thicker

  // Center lines of the sides and the bottom: in the margin, moving onto the keys' edges as
  // the rounding goes to 0
  const float k = RoundingK(), inset = (std::max)(wb, m * 0.4f);
  const float insetX = (std::max)(ws * 0.5f, k * inset + (1 - k) * (m - ws * 0.5f));
  const float insetY = (std::max)(wb * 0.5f, k * inset + (1 - k) * (m - wb * 0.5f));
  const float x0 = insetX, x1 = W - insetX, y1 = H - insetY;
  const float r = (std::min)(_layout.unit * 0.06f * RoundingK(), (x1 - x0) * 0.5f);
  const float e = theme.effects / 100.f;
  if (y1 <= split) return;

  // One filled shape: down the outer edge, then back up the inner edge. The corners are
  // elliptical so the width changes smoothly from the sides to the bottom.
  Path path;
  const float hs = ws * 0.5f, hb = wb * 0.5f;
  const float row = r + hs, roh = r + hb;                                 // outer corner radii
  const float riw = (std::max)(0.f, r - hs), rih = (std::max)(0.f, r - hb);   // inner corner radii
  auto corner = [&](PointF to, float rx, float ry, bool clockwise) {
    if (rx > 0.01f && ry > 0.01f) path.ArcTo(to, rx, ry, clockwise);
    else path.LineTo(to);
  };

  path.MoveTo(PointF(x0 - hs, split));
  path.LineTo(PointF(x0 - hs, y1 + hb - roh));
  corner(PointF(x0 - hs + row, y1 + hb), row, roh, false);
  path.LineTo(PointF(x1 + hs - row, y1 + hb));
  corner(PointF(x1 + hs, y1 + hb - roh), row, roh, false);
  if (_layout.wide)
  {
    // Wide layout: up the right side to the top, left over the right column, then down
    // between the columns to the bottom line, so both key blocks are framed. Next to the
    // display it fades like the left side's end (line as thick as the sides).
    const float yT = insetX, xm = _layout.colX;
    const float to = r + hs, ti = (std::max)(0.f, r - hs);
    path.LineTo(PointF(x1 + hs, yT - hs + to));
    corner(PointF(x1 + hs - to, yT - hs), to, to, false);
    path.LineTo(PointF(xm - hs + to, yT - hs));
    corner(PointF(xm - hs, yT - hs + to), to, to, false);
    path.LineTo(PointF(xm - hs, y1 - hb));
    path.LineTo(PointF(xm + hs, y1 - hb));
    path.LineTo(PointF(xm + hs, yT + hs + ti));
    corner(PointF(xm + hs + ti, yT + hs), ti, ti, true);
    path.LineTo(PointF(x1 - hs - ti, yT + hs));
    corner(PointF(x1 - hs, yT + hs + ti), ti, ti, true);
  }
  else
  {
    path.LineTo(PointF(x1 + hs, split));
    path.LineTo(PointF(x1 - hs, split));
  }

  path.LineTo(PointF(x1 - hs, y1 - hb - rih));
  corner(PointF(x1 - hs - riw, y1 - hb), riw, rih, true);
  path.LineTo(PointF(x0 + hs + riw, y1 - hb));
  corner(PointF(x0 + hs, y1 - hb - rih), riw, rih, true);
  path.LineTo(PointF(x0 + hs, split));

  const Color lc = ThemeColor(TC_AccentLine);

  // Fully opaque in the lower half; above that it fades out more and more towards the top
  // (quadratic, so the fade starts gently).
  // Wide layout: the line passes the display on two sides, so the fade is radial around the
  // display's center: faded next to the display, opaque about halfway out.
  const int kStops = 8;
  float t0 = 0.f, t1 = 0.5f;      // fade range in gradient coordinates
  Paint paint(lc);
  if (_layout.wide)
  {
    const PointF c = PointF((_layout.dispRect.left + _layout.dispRect.right) * 0.5f, (_layout.dispRect.top + _layout.dispRect.bottom) * 0.5f);
    const float rx = (std::max)(1.f, x1 - c.x);
    const float ry = (std::max)(1.f, y1 - c.y);
    auto tAt = [&](float x, float y) { return std::hypot((x - c.x) / rx, (y - c.y) / ry); };
    t0 = (std::min)(0.95f, (std::min)(tAt(x0, split), tAt(_layout.colX, split)));
    t1 = t0 + (1.f - t0) * 0.6f;
    paint.kind = Paint::Radial;
    paint.p0 = c;
    paint.rx = rx;
    paint.ry = ry;
  }
  else
  {
    paint.kind = Paint::Linear;
    paint.p0 = PointF(0, split);
    paint.p1 = PointF(0, y1 + hb);
  }

  paint.stops.push_back({ 0.f, Color(lc.r, lc.g, lc.b, 1.f - 0.85f * e) });
  for (int i = 1; i < kStops; i++)
  {
    const float s = (i - 1) / (float)(kStops - 2), fade = 1.f - s;
    paint.stops.push_back({ t0 + (t1 - t0) * s, Color(lc.r, lc.g, lc.b, 1.f - 0.85f * e * fade * fade) });
  }

  p.FillPath(path, paint);
}

// Drawn as pressed / hovered (also remembered, to see which keys need a redraw)
bool DesktopView::KeyPressedLook(const Button& b, int idx) const
{
  return b.enabled && (idx == _input.pressed || (_input.flashCmd && b.cmd == _input.flashCmd));
}

bool DesktopView::KeyHoverLook(const Button& b, int idx) const
{
  return set().hoverEffects && b.enabled && idx == _input.hover;
}

bool DesktopView::KeyRadLook(const Button& b) const { return b.cmd == C_Angle && !_model.calc.Degrees(); }

static bool SameRect(const RectF& a, const RectF& b)
{
  return a.left == b.left && a.top == b.top && a.right == b.right && a.bottom == b.bottom;
}

static bool Intersects(const RectF& a, const RectF& b)
{
  return a.left < b.right && b.left < a.right && a.top < b.bottom && b.top < a.bottom;
}

// Everything a key's drawing depends on besides the key itself: the theme and the key settings
std::wstring DesktopView::StyleSig() const
{
  const Theme& t = ActiveTheme(set());
  std::wstring s;
  for (int i = 0; i < TC_Count; i++) s += (wchar_t)(t.c[i] & 0xFFFF), s += (wchar_t)(t.c[i] >> 16);
  s += (wchar_t)t.effects; s += (wchar_t)t.rounding; s += (wchar_t)t.plainDangerKeys;
  s += (wchar_t)set().hoverEffects; s += (wchar_t)set().buttonFontPct; s += (wchar_t)FastDraw();
  s += set().buttonFont; s += L'|'; s += set().displayFont; s += L'|'; s += _logoFont;
  return s;
}

// A key's area with room for its edge, its shadow and a pressed key moved down. A split key: the
// whole key (its halves are drawn over each other's edges).
RectF DesktopView::KeyArea(const Button& b) const
{
  RectF r = b.split >= 0 ? b.full : b.rc;
  const float pad = 2.f + (r.bottom - r.top) * 0.05f;
  return RectF(r.left - pad, r.top - pad, r.right + pad, r.bottom + pad);
}

RectF DesktopView::DisplayArea() const
{
  const float pad = 2.f;
  return RectF((std::min)(_layout.dispRect.left, _layout.handleRect.left) - pad, (std::min)(_layout.dispRect.top, _layout.handleRect.top) - pad,
               (std::max)(_layout.dispRect.right, _layout.handleRect.right) + pad, (std::max)(_layout.dispRect.bottom, _layout.handleRect.bottom) + pad);
}

// Something besides the keys' own state changed: the whole window is drawn again
bool DesktopView::NeedsFullDraw(float W, float H) const
{
  if (W != _drawnW || H != _drawnH || _layout.wide != _drawnWide || _layout.colX != _drawnColX || _drawnKeys.size() != _layout.buttons.size()) return true;
  if (!SameRect(_layout.dispRect, _drawnDisp) || !SameRect(_layout.handleRect, _drawnHandle) || StyleSig() != _drawnStyle) return true;

  for (size_t i = 0; i < _layout.buttons.size(); i++)
  {
    const Button& a = _layout.buttons[i];
    const Button& b = _drawnKeys[i].b;
    if (!SameRect(a.rc, b.rc) || !SameRect(a.full, b.full) || a.split != b.split) return true;
  }

  return false;
}

// Areas of the keys that look different from the last frame
void DesktopView::ChangedKeyAreas(std::vector<RectF>& out) const
{
  for (size_t i = 0; i < _layout.buttons.size() && i < _drawnKeys.size(); i++)
  {
    const Button& a = _layout.buttons[i];
    const DrawnKey& d = _drawnKeys[i];
    const Button& b = d.b;
    if (a.label != b.label || a.otherLabel != b.otherLabel || a.cmd != b.cmd || a.style != b.style || a.active != b.active ||
        a.enabled != b.enabled || a.shifted != b.shifted || a.upper != b.upper ||
        KeyPressedLook(a, (int)i) != d.pressed || KeyHoverLook(a, (int)i) != d.hover || KeyRadLook(a) != d.rad)
      out.push_back(KeyArea(a));
  }
}

// The whole window, or only the given areas (null: all)
void DesktopView::Draw(Painter& p, float W, float H, unsigned long long nowMs, const std::vector<RectF>* areas)
{
  if (!areas)
  {
    DrawBackground(p, W, H);
    DrawDisplay(p, nowMs);
    for (size_t i = 0; i < _layout.buttons.size(); i++) DrawButton(p, _layout.buttons[i], (int)i);
  }
  else
  {
    // Each area on its own: the background, then whatever reaches into it
    const RectF disp = DisplayArea();
    bool dispDrawn = false;
    for (const RectF& a : *areas)
    {
      p.PushClip(a);
      DrawBackground(p, W, H);
      if (Intersects(a, disp)) { DrawDisplay(p, nowMs); dispDrawn = true; }
      for (size_t i = 0; i < _layout.buttons.size(); i++)
        if (Intersects(a, KeyArea(_layout.buttons[i]))) DrawButton(p, _layout.buttons[i], (int)i);

      p.PopClip();
    }

    if (!dispDrawn) _redrawAfterMs = -1;     // (the display's own timer is still running)
  }

  _drawnKeys.resize(_layout.buttons.size());
  for (size_t i = 0; i < _layout.buttons.size(); i++)
    _drawnKeys[i] = { _layout.buttons[i], KeyPressedLook(_layout.buttons[i], (int)i), KeyHoverLook(_layout.buttons[i], (int)i), KeyRadLook(_layout.buttons[i]) };

  _drawnStyle = StyleSig();
  _drawnDisp = _layout.dispRect; _drawnHandle = _layout.handleRect;
  _drawnW = W; _drawnH = H; _drawnColX = _layout.colX; _drawnWide = _layout.wide;
}

// ---------------------------------------------------------------------------
// Hit testing
// ---------------------------------------------------------------------------

// The cgCalc logo: clicking it opens the help
bool DesktopView::LogoAt(int x, int y) const
{
  for (const Button& b : _layout.buttons)
    if (b.style == S_Logo && b.rc.Contains((float)x, (float)y)) return true;
  return false;
}

// Index of the key at x, y (-1: none)
int DesktopView::HitTest(int x, int y) const
{
  for (size_t i = 0; i < _layout.buttons.size(); i++)
    if (_layout.buttons[i].rc.Contains((float)x, (float)y) && _layout.buttons[i].style != S_Logo) return (int)i;
  return -1;
}

static bool IsDigitChar(wchar_t c, int radix)
{
  int d = (c >= L'0' && c <= L'9') ? c - L'0' : (c >= L'A' && c <= L'F') ? c - L'A' + 10 : -1;
  return d >= 0 && d < radix;
}

// Index of the clickable digit of the X line at x, y (-1: none)
int DesktopView::MemoryAt(int x, int y) const
{
  for (const auto& r : _memRects)
    if (r.first.Contains((float)x, (float)y)) return r.second;
  return -1;
}

int DesktopView::EntryDigitAt(int x, int y) const
{
  if (_entryChars.empty() || y < _entryY0 || y >= _entryY1) return -1;

  for (size_t i = 0; i < _entryChars.size(); i++)
  {
    // Widen each digit's box a little so small binary digits are easy to hit
    float l = _entryChars[i].first, r = _entryChars[i].second;
    float pad = (std::max)(0.f, (_layout.unit * 0.25f - (r - l)) * 0.5f);
    if (x < l - pad || x >= r + pad) continue;

    const Calculator& calc = _model.calc;
    bool ok = calc.HasEntry() ? calc.CanRollEntryDigit(i) : (i < _model.ShownX().size() && IsDigitChar(_model.ShownX()[i], calc.Radix()));
    if (ok) return (int)i;
  }

  return -1;
}
