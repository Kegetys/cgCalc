#include "SettingsWindow.h"
#include "../version.h"
#include <X11/Xutil.h>
#include <X11/Xatom.h>
#include <X11/keysym.h>
#include <cairo-xlib.h>
#include <pango/pangocairo.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <cwctype>

namespace
{
  const float kWidth = 1000, kHeight = 518;   // window size in 96 dpi pixels
  const float kSliderValueW = 46;             // a slider's value text, right of its track

  Color Mix(Color a, Color b, float t) { return Color(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t); }
  Color ToColor(Rgb c) { return Color(RgbR(c) / 255.f, RgbG(c) / 255.f, RgbB(c) / 255.f); }

  Rgb HsvToRgb(float h, float s, float v)
  {
    const float c = v * s, hp = std::fmod(h, 1.f) * 6, x = c * (1 - std::fabs(std::fmod(hp, 2.f) - 1));
    float r = 0, g = 0, b = 0;
    if (hp < 1) { r = c; g = x; }
    else if (hp < 2) { r = x; g = c; }
    else if (hp < 3) { g = c; b = x; }
    else if (hp < 4) { g = x; b = c; }
    else if (hp < 5) { r = x; b = c; }
    else { r = c; b = x; }
    const float m = v - c;
    return MakeRgb((int)std::lround((r + m) * 255), (int)std::lround((g + m) * 255), (int)std::lround((b + m) * 255));
  }

  void RgbToHsv(Rgb c, float& h, float& s, float& v)
  {
    const float r = RgbR(c) / 255.f, g = RgbG(c) / 255.f, b = RgbB(c) / 255.f;
    const float mx = std::max(r, std::max(g, b)), mn = std::min(r, std::min(g, b)), d = mx - mn;
    v = mx;
    s = mx > 0 ? d / mx : 0;
    if (d <= 0) return;    // grey: the hue stays as it was
    if (mx == r) h = std::fmod((g - b) / d + 6, 6.f) / 6;
    else if (mx == g) h = ((b - r) / d + 2) / 6;
    else h = ((r - g) / d + 4) / 6;
  }

  // Installed font families, sorted without case
  std::vector<std::wstring> FontFamilies()
  {
    std::vector<std::wstring> out;
    PangoFontFamily** fams = nullptr;
    int n = 0;
    pango_font_map_list_families(pango_cairo_font_map_get_default(), &fams, &n);
    for (int i = 0; i < n; i++) out.push_back(CairoPainter::Wide(pango_font_family_get_name(fams[i])));
    g_free(fams);
    std::sort(out.begin(), out.end(), [](const std::wstring& a, const std::wstring& b)
    {
      for (size_t i = 0; i < a.size() && i < b.size(); i++)
      {
        const wint_t ca = towlower((wint_t)a[i]), cb = towlower((wint_t)b[i]);
        if (ca != cb) return ca < cb;
      }
      return a.size() < b.size();
    });
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
  }

  // Theme colors in the order of the Windows dialog: backgrounds first, display warnings with the
  // other display colors
  const int kColorOrder[TC_Count] = {
    TC_Background, TC_TopBackground, TC_AccentLine, TC_FnButton, TC_FnText, TC_NumButton, TC_NumText,
    TC_OpButton, TC_OpText, TC_Accent, TC_AccentText, TC_Danger, TC_DangerText, TC_Toggle, TC_ToggleText,
    TC_DigitAccent, TC_StackButton, TC_StackText,
    TC_DisplayBg, TC_DisplayText, TC_DisplayLabel, TC_DisplayWarning, TC_RadText,
    TC_SecondButton, TC_SecondText };
}

TextFont SettingsWindow::Font(bool bold) const
{
  TextFont f;
  f.family = L"Segoe UI";
  f.size = S(13);
  f.bold = bold;
  return f;
}

// The controls, in the layout of the Windows dialog: display and behavior on the left, the theme
// with its colors and a color picker on the right
void SettingsWindow::Build()
{
  _ctls.clear();
  auto add = [this](Type t, float x, float y, float w, float h, int id, const std::wstring& text = L"", const wchar_t* tip = nullptr, int lo = 0, int hi = 0)
  {
    Ctl c{ t, x, y, w, h, id, text, tip, lo, hi };
    _ctls.push_back(c);
  };
  auto label = [&](float x, float y, float w, const wchar_t* text) { add(Label, x, y, w, 24, I_None, text); };

  // Display
  add(Group, 12, 10, 470, 272, I_None, L"Display");
  label(24, 32, 100, L"Display font:");
  add(Choice, 124, 32, 180, 24, I_DispFont, L"", L"Font of the stack display.");
  label(316, 32, 36, L"Size:");
  add(Slider, 350, 32, 126, 24, I_DispSize, L"", L"Size of the display text.", 50, 200);
  label(24, 62, 100, L"Button font:");
  add(Choice, 124, 62, 180, 24, I_BtnFont, L"", L"Font of the button labels.");
  label(316, 62, 36, L"Size:");
  add(Slider, 350, 62, 126, 24, I_BtnSize, L"", L"Size of the button labels.", 50, 200);
  label(24, 96, 100, L"Stack lines:");
  add(Spin, 124, 96, 90, 24, I_Depth, L"", L"Stack lines shown in the portrait layout.\nDragging the handle above the display changes this too.", 1, 16);
  label(252, 96, 120, L"Wide layout lines:");
  add(Spin, 380, 96, 90, 24, I_DepthWide, L"", L"Stack lines shown in the landscape layout (at least 3).\nDragging the handle above the display changes this too.", 3, 16);
  label(24, 126, 100, L"Significant digits:");
  add(Spin, 124, 126, 90, 24, I_Prec, L"", L"Significant digits shown for decimal numbers (3–17).\nOnly the display is rounded, not the values.", 3, 17);
  label(252, 126, 120, L"Vector digits:");
  add(Spin, 380, 126, 90, 24, I_VecPrec, L"", L"Significant digits for a vector whose line would get too small to read (3–17).\nUsed instead of the above only for such lines.", 3, 17);
  label(24, 158, 100, L"Upper rows:");
  add(Slider, 124, 158, 352, 24, I_RowScale, L"", L"Height of the function rows compared to the digit rows (100% = all equal).", 50, 100);
  label(24, 188, 100, L"Auto layout:");
  add(Check, 124, 188, 160, 24, I_LayLand, L"Landscape", L"Window clearly wider than tall: display and function rows on the left,\nenter and digits on the right.");
  add(Check, 300, 188, 170, 24, I_LayFull, L"Portrait full", L"Portrait layout with all keys.");
  add(Check, 124, 212, 160, 24, I_LayHalf, L"Portrait half", L"Portrait layout with the display and the rows under it,\nwhen the window is too short for all keys.");
  add(Check, 300, 212, 170, 24, I_LayDisp, L"Display only", L"Just the display, when the window is too short for the other layouts.\nDouble-clicking the handle above the display always gives this.");
  add(Check, 24, 246, 140, 24, I_ChangeCue, L"Change cue", L"Briefly fade display text that changed, so a change is easy to notice.");
  add(Check, 170, 246, 140, 24, I_Hover, L"Hover effects", L"Highlight the button and the drag handle under the mouse.");
  add(Check, 316, 246, 160, 24, I_Tooltips, L"Button tooltips", L"Show what a calculator key does when the mouse is over it.");

  // Behavior
  add(Group, 12, 294, 470, 140, I_None, L"Behavior");
  label(24, 316, 120, L"Hold key for 2nd:");
  add(Choice, 150, 316, 110, 24, I_ModKey, L"", L"Keyboard key that turns 2nd on while it is held.");
  label(276, 316, 110, L"Memory gap lines:");
  add(Spin, 390, 316, 80, 24, I_MemGap, L"", L"Empty stack lines always kept between the stack and the memory lines (0–99).\nAt most the empty lines on the display: a big number keeps the memory just above it, scroll up to see it.", 0, 99);
  add(Check, 24, 348, 140, 24, I_Sticky, L"2nd stays on", L"2nd stays on until it is clicked again.\nWhen off, it turns off after one function.");
  add(Check, 170, 348, 140, 24, I_BF16, L"Show bf16 button", L"Adds a bf16 (bfloat16) button to the float mode row.");
  add(Check, 316, 348, 160, 24, I_Topmost, L"Always on top", L"Keep the calculator above other windows.");
  add(Check, 24, 374, 140, 24, I_RollAll, L"Roll whole stack", L"↑ / ↓ roll the whole stack.\nWhen off, only the visible lines roll.");
  add(Check, 170, 374, 140, 24, I_InvertRoll, L"Invert rolling", L"↑ / ↓ (keys and keyboard) roll the other way,\nas if a cursor moved over the stack instead of the stack moving.");
  add(Check, 24, 400, 450, 24, I_RoundSteps, L"Round every step in float modes (GPU style)",
      L"In float modes, round every intermediate result of multi-step functions\n"
      L"(dot, cross, |v|, normalize, lerp, reflect…) to the format, like a GPU without FMA.\n"
      L"When off, they are computed in double and rounded once at the end.");

  add(Button, 12, 446, 96, 28, I_Defaults, L"Defaults", L"Reset all settings and the theme to defaults.");
  add(Button, 290, 446, 92, 28, I_Ok, L"OK");
  add(Button, 390, 446, 92, 28, I_Cancel, L"Cancel");
  add(Note, 12, 474, 470, 20, I_None, CGCALC_BYLINE_W);
  add(Link, 12, 494, 470, 20, I_WebLink, L"www.kegetys.fi/cgCalc", L"https://www.kegetys.fi/cgCalc");

  // Theme
  add(Group, 494, 10, 494, 482, I_None, L"Theme");
  label(506, 32, 60, L"Preset:");
  add(Choice, 566, 32, 200, 24, I_Preset, L"", L"Ready-made themes. \"System\" follows the desktop's light / dark mode and can't be edited.");
  add(Button, 776, 31, 110, 26, I_Random, L"Randomize", L"Make a new random theme.");
  label(506, 66, 60, L"Effects:");
  add(Slider, 566, 66, 170, 24, I_Effects, L"", L"Amount of gradient, bevel and shadow on the buttons.", 0, 100);
  label(750, 66, 70, L"Rounding:");
  add(Slider, 820, 66, 158, 24, I_Rounding, L"", L"How round the button corners are.\nAt 0 they are square and the gaps are thinner.", 0, 150);

  const int perCol = (TC_Count + 1) / 2;
  for (int pos = 0; pos < TC_Count; pos++)
  {
    const int i = kColorOrder[pos];
    const float x = 506 + (pos / perCol) * 240, y = 100 + (pos % perCol) * 22;
    label(x, y - 2, 160, kThemeColorNames[i]);
    add(Swatch, x + 164, y + 1, 60, 18, I_Swatch0 + i, L"", L"Click to edit this color below.\nDrag onto another color to copy this one there.");
  }

  add(Note, 506 + 240, 100 + (TC_Count - perCol) * 22 - 2, 224, 24, I_None, L"Drag to copy colors");
  add(SatVal, 506, 396, 240, 84, I_SatVal, L"", L"Saturation (left to right) and brightness (bottom to top) of the chosen color.");
  add(Hue, 756, 396, 26, 84, I_Hue, L"", L"Hue of the chosen color.");
}

int SettingsWindow::CtlAt(int x, int y) const
{
  for (size_t i = 0; i < _ctls.size(); i++)
  {
    const Ctl& c = _ctls[i];
    if (c.type == Group || c.type == Label || c.type == Note) continue;
    RectF r = R(c);
    if (c.type == Link)
    {
      // Only the text (centered) is the link
      const float tw = _painter.Width(c.text, Font()), cx = (r.left + r.right) / 2;
      r = RectF(cx - tw / 2, r.top, cx + tw / 2, r.bottom);
    }
    if (x >= r.left && x < r.right && y >= r.top && y < r.bottom) return (int)i;
  }

  return -1;
}

// The theme's controls are off for the System theme (it can't be edited)
bool SettingsWindow::Enabled(const Ctl& c) const
{
  if (c.id == I_Effects || c.id == I_Rounding || c.id == I_SatVal || c.id == I_Hue || c.id >= I_Swatch0) return !_s->windowsTheme;
  return true;
}

int SettingsWindow::Value(int id) const
{
  const Settings& s = *_s;
  switch (id)
  {
  case I_DispSize: return s.displayFontPct;
  case I_BtnSize: return s.buttonFontPct;
  case I_RowScale: return s.rowScale;
  case I_Depth: return s.stackDepth;
  case I_DepthWide: return s.stackDepthWide;
  case I_Prec: return s.precision;
  case I_VecPrec: return s.vecPrecision;
  case I_MemGap: return s.memoryGap;
  case I_Effects: return ActiveTheme(s).effects;
  case I_Rounding: return ActiveTheme(s).rounding;
  }

  return 0;
}

void SettingsWindow::SetValue(int id, int v)
{
  Settings& s = *_s;
  switch (id)
  {
  case I_DispSize: s.displayFontPct = v; break;
  case I_BtnSize: s.buttonFontPct = v; break;
  case I_RowScale: s.rowScale = v; break;
  case I_Depth: s.stackDepth = v; break;
  case I_DepthWide: s.stackDepthWide = v; break;
  case I_Prec: s.precision = v; break;
  case I_VecPrec: s.vecPrecision = v; break;
  case I_MemGap: s.memoryGap = v; break;
  case I_Effects: s.theme.effects = v; break;
  case I_Rounding: s.theme.rounding = v; break;
  }
}

bool SettingsWindow::Flag(int id) const
{
  const Settings& s = *_s;
  switch (id)
  {
  case I_LayLand: return s.layoutLandscape;
  case I_LayFull: return s.layoutFull;
  case I_LayHalf: return s.layoutHalf;
  case I_LayDisp: return s.layoutDisplay;
  case I_ChangeCue: return s.changeCue;
  case I_Hover: return s.hoverEffects;
  case I_Tooltips: return s.showTooltips;
  case I_Sticky: return s.stickySecond;
  case I_BF16: return s.showBF16;
  case I_Topmost: return s.topmost;
  case I_RollAll: return s.rollAll;
  case I_InvertRoll: return s.invertRoll;
  case I_RoundSteps: return s.roundSteps;
  }

  return false;
}

void SettingsWindow::SetFlag(int id, bool v)
{
  Settings& s = *_s;
  switch (id)
  {
  case I_LayLand: s.layoutLandscape = v; break;
  case I_LayFull: s.layoutFull = v; break;
  case I_LayHalf: s.layoutHalf = v; break;
  case I_LayDisp: s.layoutDisplay = v; break;
  case I_ChangeCue: s.changeCue = v; break;
  case I_Hover: s.hoverEffects = v; break;
  case I_Tooltips: s.showTooltips = v; break;
  case I_Sticky: s.stickySecond = v; break;
  case I_BF16: s.showBF16 = v; break;
  case I_Topmost: s.topmost = v; break;
  case I_RollAll: s.rollAll = v; break;
  case I_InvertRoll: s.invertRoll = v; break;
  case I_RoundSteps: s.roundSteps = v; break;
  }
}

// The preset the theme is: an unmodified preset shows its name
int SettingsWindow::PresetIndex() const
{
  const Settings& s = *_s;
  if (s.windowsTheme) return -1;
  int count;
  const ThemePreset* presets = GetThemePresets(&count);
  for (int i = 0; i < count; i++)
  {
    const Theme& t = presets[i].theme;
    if (t.effects == s.theme.effects && t.rounding == s.theme.rounding && t.accentDisplay == s.theme.accentDisplay &&
        t.titleBarColor == s.theme.titleBarColor &&
        !memcmp(t.c, s.theme.c, sizeof(s.theme.c))) return i;
  }

  return -2;
}

std::wstring SettingsWindow::ChoiceText(int id) const
{
  const Settings& s = *_s;
  switch (id)
  {
  case I_DispFont: return s.displayFont;
  case I_BtnFont: return s.buttonFont;
  case I_ModKey: return s.modKey >= 0 && s.modKey < MK_Count ? kModKeyNames[s.modKey] : L"";
  case I_Preset:
  {
    const int p = PresetIndex();
    int count;
    const ThemePreset* presets = GetThemePresets(&count);
    return p == -1 ? L"System" : p >= 0 ? presets[p].name : L"Custom";
  }
  }

  return L"";
}

// A choice's list as a menu under it
void SettingsWindow::OpenChoice(const Ctl& c)
{
  Settings& s = *_s;
  std::vector<X11Popup::Item> items;
  const std::wstring cur = ChoiceText(c.id);
  auto item = [&](const std::wstring& text, int id) { X11Popup::Item it; it.text = text; it.id = id; it.checked = text == cur; items.push_back(it); };

  int count = 0;
  const ThemePreset* presets = GetThemePresets(&count);
  if (c.id == I_DispFont || c.id == I_BtnFont)
  {
    if (_fonts.empty()) _fonts = FontFamilies();
    for (size_t i = 0; i < _fonts.size(); i++) item(_fonts[i], (int)i + 1);
    if (std::find(_fonts.begin(), _fonts.end(), cur) == _fonts.end()) item(cur, (int)_fonts.size() + 1);   // not installed
  }
  else if (c.id == I_ModKey)
    for (int i = 0; i < MK_Count; i++) item(kModKeyNames[i], i + 1);
  else if (c.id == I_Preset)
  {
    item(L"System", 1);
    for (int i = 0; i < count; i++) item(presets[i].name, i + 2);
    item(L"Custom", count + 2);
  }

  const RectF r = R(c);
  int rx = 0, ry = 0;
  Window child;
  XTranslateCoordinates(_dpy, _win, DefaultRootWindow(_dpy), (int)r.left, (int)r.bottom, &rx, &ry, &child);
  _tip.Hide();
  const int sel = _host.menu(items, rx, ry);
  if (sel <= 0 || !_win) return;

  if (c.id == I_DispFont || c.id == I_BtnFont)
  {
    if (sel > (int)_fonts.size()) return;
    (c.id == I_DispFont ? s.displayFont : s.buttonFont) = _fonts[(size_t)sel - 1];
  }
  else if (c.id == I_ModKey) s.modKey = sel - 1;
  else if (sel == 1)
  {
    // System theme; the own theme stays in s.theme for switching back
    RefreshWindowsTheme();
    s.windowsTheme = true;
  }
  else if (sel - 2 < count)
  {
    s.windowsTheme = false;
    s.theme = presets[sel - 2].theme;
  }
  else s.windowsTheme = false;    // "Custom": back to the own theme as it was

  Changed();
}

void SettingsWindow::Changed()
{
  _host.changed();
  Draw();
}

void SettingsWindow::SliderTo(const Ctl& c, int x)
{
  const RectF r = R(c);
  const float l = r.left + S(8), w = r.right - S(kSliderValueW) - S(8) - l;
  const float t = std::max(0.f, std::min(1.f, (x - l) / std::max(1.f, w)));
  const int v = c.lo + (int)std::lround(t * (c.hi - c.lo));
  if (v == Value(c.id)) return;
  SetValue(c.id, v);
  Changed();
}

// The picker dragged: the chosen color from its hue, saturation and brightness
void SettingsWindow::PickerTo(const Ctl& c, int x, int y)
{
  const RectF r = R(c);
  const float tx = std::max(0.f, std::min(1.f, (x - r.left) / (r.right - r.left)));
  const float ty = std::max(0.f, std::min(1.f, (y - r.top) / (r.bottom - r.top)));
  if (c.id == I_Hue) _hueSel = std::min(ty, 0.9999f);
  else { _satSel = tx; _valSel = 1 - ty; }

  _s->theme.c[_sel] = HsvToRgb(_hueSel, _satSel, _valSel);
  if (IsAccentDisplayColor(_sel)) _s->theme.accentDisplay = false;   // an own display color
  Changed();
}

void SettingsWindow::SelectColor(int i)
{
  _sel = i;
  RgbToHsv(ActiveTheme(*_s).c[i], _hueSel, _satSel, _valSel);
  Draw();
}

void SettingsWindow::Show(Settings& s, Window owner, float scale, const X11Popup::Colors& colors, const Host& host)
{
  if (_win) { XRaiseWindow(_dpy, _win); XSetInputFocus(_dpy, _win, RevertToParent, CurrentTime); return; }

  _s = &s;
  _backup = s;
  _owner = owner;
  _scale = scale;
  _colors = colors;
  _host = host;
  _hot = _pressed = _tipCtl = -1;
  _dragging = false;
  Build();
  SelectColor(TC_Accent);
  _w = (int)std::ceil(S(kWidth));
  _h = (int)std::ceil(S(kHeight));

  // Beside the calculator so the changes can be seen: right of it, else left, else over it
  const int screen = DefaultScreen(_dpy);
  const int sw = DisplayWidth(_dpy, screen), sh = DisplayHeight(_dpy, screen);
  int x = (sw - _w) / 2, y = (sh - _h) / 2;
  XWindowAttributes wa;
  int ox, oy;
  Window child;
  if (owner && XGetWindowAttributes(_dpy, owner, &wa) && XTranslateCoordinates(_dpy, owner, wa.root, 0, 0, &ox, &oy, &child))
  {
    x = ox + wa.width + 16;
    if (x + _w > sw) x = ox - _w - 16;
    if (x < 0) x = std::max(0, std::min(ox + 20, sw - _w));
    y = std::max(0, std::min(oy, sh - _h));
  }

  XSetWindowAttributes a = {};
  a.background_pixmap = None;
  a.event_mask = ExposureMask | ButtonPressMask | ButtonReleaseMask | PointerMotionMask | KeyPressMask | LeaveWindowMask |
                 StructureNotifyMask;
  _win = XCreateWindow(_dpy, RootWindow(_dpy, screen), x, y, (unsigned)_w, (unsigned)_h, 0, CopyFromParent, InputOutput,
                       CopyFromParent, CWBackPixmap | CWEventMask, &a);

  const std::string title = "cgCalc " CGCALC_VERSION " Settings";
  XStoreName(_dpy, _win, title.c_str());
  const Atom utf8 = XInternAtom(_dpy, "UTF8_STRING", False);
  XChangeProperty(_dpy, _win, XInternAtom(_dpy, "_NET_WM_NAME", False), utf8, 8, PropModeReplace,
                  (const unsigned char*)title.c_str(), (int)title.size());
  XClassHint ch = { (char*)"cgCalc", (char*)"cgCalc" };
  XSetClassHint(_dpy, _win, &ch);
  if (owner) XSetTransientForHint(_dpy, _win, owner);
  const Atom type = XInternAtom(_dpy, "_NET_WM_WINDOW_TYPE_DIALOG", False);
  XChangeProperty(_dpy, _win, XInternAtom(_dpy, "_NET_WM_WINDOW_TYPE", False), XA_ATOM, 32, PropModeReplace, (const unsigned char*)&type, 1);

  // Fixed size, at the place chosen above
  XSizeHints* hints = XAllocSizeHints();
  hints->flags = PPosition | USPosition | PMinSize | PMaxSize;
  hints->x = x;
  hints->y = y;
  hints->min_width = hints->max_width = _w;
  hints->min_height = hints->max_height = _h;
  XSetWMNormalHints(_dpy, _win, hints);
  XFree(hints);

  // Light / dark title bar like the colors
  const bool dark = _colors.bg.r + _colors.bg.g + _colors.bg.b < 1.5f;
  const char* v = dark ? "dark" : "light";
  XChangeProperty(_dpy, _win, XInternAtom(_dpy, "_GTK_THEME_VARIANT", False), utf8, 8, PropModeReplace, (const unsigned char*)v, (int)strlen(v));

  _wmDelete = XInternAtom(_dpy, "WM_DELETE_WINDOW", False);
  XSetWMProtocols(_dpy, _win, &_wmDelete, 1);
  XMapRaised(_dpy, _win);
}

void SettingsWindow::Destroy()
{
  _tip.Hide();
  if (_win && _dpy) XDestroyWindow(_dpy, _win);
  _win = 0;
}

// OK keeps the settings, Cancel brings back the ones the window started with (not the window's place)
void SettingsWindow::Close(bool ok)
{
  if (!ok)
  {
    Settings& s = *_s;
    Settings b = _backup;
    b.window = s.window;
    b.displayOnly = s.displayOnly;
    b.fullWindow = s.fullWindow;
    b.vecPage = s.vecPage;
    s = b;
  }

  Destroy();
  if (!ok) _host.changed();
  _host.closed(ok);
}

void SettingsWindow::OnTipTimer()
{
  if (!_win || _tipCtl < 0 || _tipCtl != _hot || _pressed >= 0) return;
  const Ctl& c = _ctls[(size_t)_tipCtl];
  if (!c.tip) return;
  int rx = 0, ry = 0;
  Window child;
  XTranslateCoordinates(_dpy, _win, DefaultRootWindow(_dpy), _lastX, _lastY, &rx, &ry, &child);
  _tip.SetStyle(_scale, _colors);
  _tip.ShowTip(c.tip, rx, ry);
}

bool SettingsWindow::HandleEvent(const XEvent& ev)
{
  if (!_win) return false;
  if (_tip.Shown() && ev.xany.window == _tip.Win()) { _tip.HandleEvent(ev); return true; }
  if (ev.xany.window != _win) return false;

  switch (ev.type)
  {
  case Expose:
    if (ev.xexpose.count == 0) Draw();
    break;

  case ClientMessage:
    if ((Atom)ev.xclient.data.l[0] == _wmDelete) Close(false);
    break;

  case KeyPress:
  {
    XKeyEvent k = ev.xkey;
    const KeySym sym = XLookupKeysym(&k, 0);
    if (sym == XK_Escape) Close(false);
    else if (sym == XK_Return || sym == XK_KP_Enter) Close(true);
    break;
  }

  case LeaveNotify:
    if (_pressed < 0 && _hot >= 0) { _hot = -1; _tip.Hide(); Draw(); }
    break;

  case MotionNotify:
  {
    _lastX = ev.xmotion.x;
    _lastY = ev.xmotion.y;
    if (_pressed >= 0)
    {
      const Ctl& c = _ctls[(size_t)_pressed];
      if (c.type == Slider) SliderTo(c, _lastX);
      else if (c.type == SatVal || c.type == Hue) PickerTo(c, _lastX, _lastY);
      else if (c.type == Swatch && !_dragging && (std::abs(_lastX - _pressX) > S(4) || std::abs(_lastY - _pressY) > S(4))) { _dragging = true; Draw(); }
      else if (_dragging || c.type == Button || c.type == Spin) Draw();
      return true;
    }

    const int hot = CtlAt(_lastX, _lastY);
    if (hot != _hot)
    {
      _hot = hot;
      _tip.Hide();
      _tipCtl = hot;
      if (hot >= 0 && _ctls[(size_t)hot].tip) _host.startTipTimer(700);
      Draw();
    }
    break;
  }

  case ButtonPress:
  {
    _tip.Hide();
    _tipCtl = -1;
    const int x = ev.xbutton.x, y = ev.xbutton.y;
    const int i = CtlAt(x, y);
    if (i < 0) break;
    const Ctl& c = _ctls[(size_t)i];
    if (!Enabled(c)) break;

    // The wheel steps a slider or a number
    if (ev.xbutton.button == Button4 || ev.xbutton.button == Button5)
    {
      if (c.type == Slider || c.type == Spin)
      {
        const int v = std::max(c.lo, std::min(c.hi, Value(c.id) + (ev.xbutton.button == Button4 ? 1 : -1)));
        if (v != Value(c.id)) { SetValue(c.id, v); Changed(); }
      }
      break;
    }

    if (ev.xbutton.button != Button1) break;
    _pressed = i;
    _pressX = _lastX = x;
    _pressY = _lastY = y;
    _dragging = false;
    if (c.type == Slider) SliderTo(c, x);
    else if (c.type == SatVal || c.type == Hue) PickerTo(c, x, y);
    else if (c.type == Spin)
    {
      const RectF r = R(c);
      _spinDir = x < (r.left + r.right) / 2 ? -1 : 1;
      const int v = std::max(c.lo, std::min(c.hi, Value(c.id) + _spinDir));
      if (v != Value(c.id)) { SetValue(c.id, v); Changed(); }
      else Draw();
    }
    else if (c.type == Choice)
    {
      _pressed = -1;
      OpenChoice(c);
    }
    else Draw();
    break;
  }

  case ButtonRelease:
  {
    if (ev.xbutton.button != Button1 || _pressed < 0) break;
    const Ctl c = _ctls[(size_t)_pressed];
    const bool dragged = _dragging;
    _pressed = -1;
    _dragging = false;
    const int over = CtlAt(ev.xbutton.x, ev.xbutton.y);
    const bool inside = over >= 0 && _ctls[(size_t)over].id == c.id;

    if (c.type == Swatch)
    {
      const int from = c.id - I_Swatch0;
      if (!dragged) SelectColor(from);
      else if (over >= 0 && _ctls[(size_t)over].type == Swatch && _ctls[(size_t)over].id != c.id)
      {
        // Dropped onto another color: copied there
        const int to = _ctls[(size_t)over].id - I_Swatch0;
        _s->theme.c[to] = _s->theme.c[from];
        if (IsAccentDisplayColor(to)) _s->theme.accentDisplay = false;
        if (to == _sel) RgbToHsv(_s->theme.c[to], _hueSel, _satSel, _valSel);
        Changed();
      }
      else Draw();
      break;
    }

    if (!inside) { Draw(); break; }

    if (c.type == Link)
    {
      // The default browser; the shell returns at once (xdg-open runs in the background)
      if (std::system("xdg-open 'https://www.kegetys.fi/cgCalc' >/dev/null 2>&1 &") != 0) XBell(_dpy, 0);
      Draw();
      break;
    }

    if (c.type == Check)
    {
      SetFlag(c.id, !Flag(c.id));
      // At least one layout with keys stays on, or the settings couldn't be reached
      if (!_s->layoutLandscape && !_s->layoutFull && !_s->layoutHalf) { SetFlag(c.id, true); XBell(_dpy, 0); Draw(); break; }
      Changed();
    }
    else if (c.type == Button)
    {
      switch (c.id)
      {
      case I_Ok: Close(true); return true;
      case I_Cancel: Close(false); return true;
      case I_Random:
        _s->windowsTheme = false;
        _s->theme = RandomTheme();
        Changed();
        break;
      case I_Defaults:
      {
        Settings def;
        def.window = _s->window;
        def.vecPage = _s->vecPage;
        *_s = def;
        Changed();
        break;
      }
      }
    }
    else Draw();
    break;
  }
  }

  return true;
}

void SettingsWindow::DrawCtl(const Ctl& c, int index)
{
  Painter& p = _painter;
  const RectF r = R(c);
  const bool on = Enabled(c), hot = index == _hot && on, pressed = index == _pressed;
  const Color fg = on ? _colors.fg : _colors.dim;
  const Color face = Mix(_colors.bg, _colors.fg, hot ? 0.14f : 0.07f);
  const float rad = S(4);

  switch (c.type)
  {
  case Group:
  {
    const float ty = r.top + S(1);
    p.StrokeRoundedRect(RectF(r.left + 0.5f, ty + S(8) + 0.5f, r.right - 0.5f, r.bottom - 0.5f), rad, rad, Mix(_colors.bg, _colors.border, 0.7f), 1);
    const float tw = p.Width(c.text, Font(true));
    p.FillRect(RectF(r.left + S(8), ty, r.left + S(16) + tw, ty + S(16)), _colors.bg);
    p.DrawString(c.text, RectF(r.left + S(12), ty, r.left + S(20) + tw, ty + S(16)), Font(true), _colors.fg, TextAlign::Leading);
    break;
  }

  case Label:
    p.DrawString(c.text, r, Font(), _colors.fg, TextAlign::Leading);
    break;

  case Note:
    // The byline (left, centered) and the drag hint (bold)
    p.DrawString(c.text, r, Font(c.x >= 400), _colors.fg, c.x < 400 ? TextAlign::Center : TextAlign::Leading);
    break;

  case Link:
  {
    const Color col = hot ? _colors.fg : _colors.hlBg;
    p.DrawString(c.text, r, Font(), col, TextAlign::Center);
    const float tw = p.Width(c.text, Font()), cx = (r.left + r.right) / 2, uy = std::floor((r.top + r.bottom) / 2 + S(8));
    p.FillRect(RectF(cx - tw / 2, uy, cx + tw / 2, uy + std::max(1.0f, std::floor(S(1)))), col);
    break;
  }

  case Check:
  {
    const bool checked = Flag(c.id);
    const float bs = S(16), by = std::floor((r.top + r.bottom - bs) / 2);
    const RectF box(r.left + S(1), by, r.left + S(1) + bs, by + bs);
    if (checked) p.FillRoundedRect(box, S(3), S(3), _colors.hlBg);
    else
    {
      p.FillRoundedRect(box, S(3), S(3), face);
      p.StrokeRoundedRect(RectF(box.left + 0.5f, box.top + 0.5f, box.right - 0.5f, box.bottom - 0.5f), S(3), S(3), _colors.border, 1);
    }

    if (checked)
    {
      Path tick;
      const float x0 = box.left, y0 = box.top, s = bs / 16;
      tick.MoveTo(PointF(x0 + 3.5f * s, y0 + 8.5f * s));
      tick.LineTo(PointF(x0 + 6.5f * s, y0 + 11.5f * s));
      tick.LineTo(PointF(x0 + 12.5f * s, y0 + 5 * s));
      tick.LineTo(PointF(x0 + 11 * s, y0 + 3.6f * s));
      tick.LineTo(PointF(x0 + 6.5f * s, y0 + 8.6f * s));
      tick.LineTo(PointF(x0 + 4.9f * s, y0 + 7.1f * s));
      p.FillPath(tick, _colors.hlFg);
    }

    p.DrawString(c.text, RectF(box.right + S(8), r.top, r.right, r.bottom), Font(), hot ? Mix(fg, _colors.hlBg, 0.35f) : fg, TextAlign::Leading);
    break;
  }

  case Slider:
  {
    const float l = r.left + S(8), rr = r.right - S(kSliderValueW) - S(8), cy = std::floor((r.top + r.bottom) / 2) + 0.5f;
    const int v = Value(c.id);
    const float t = (float)(v - c.lo) / std::max(1, c.hi - c.lo), kx = l + t * (rr - l);
    p.FillRoundedRect(RectF(l, cy - S(2), rr, cy + S(2)), S(2), S(2), Mix(_colors.bg, _colors.fg, 0.2f));
    p.FillRoundedRect(RectF(l, cy - S(2), kx, cy + S(2)), S(2), S(2), on ? _colors.hlBg : _colors.dim);
    const float kr = S(hot || pressed ? 8 : 7);
    p.FillRoundedRect(RectF(kx - kr, cy - kr, kx + kr, cy + kr), kr, kr, on ? _colors.hlBg : _colors.dim);
    p.FillRoundedRect(RectF(kx - kr + S(3), cy - kr + S(3), kx + kr - S(3), cy + kr - S(3)), kr - S(3), kr - S(3), _colors.bg);
    p.DrawString(std::to_wstring(v) + L"%", RectF(r.right - S(kSliderValueW), r.top, r.right, r.bottom), Font(), fg, TextAlign::Trailing);
    break;
  }

  case Spin:
  {
    p.FillRoundedRect(r, rad, rad, Mix(_colors.bg, _colors.fg, 0.07f));
    p.StrokeRoundedRect(RectF(r.left + 0.5f, r.top + 0.5f, r.right - 0.5f, r.bottom - 0.5f), rad, rad, _colors.border, 1);
    const float bw = r.bottom - r.top;
    const int v = Value(c.id);
    for (int side = -1; side <= 1; side += 2)
    {
      const RectF b = side < 0 ? RectF(r.left, r.top, r.left + bw, r.bottom) : RectF(r.right - bw, r.top, r.right, r.bottom);
      const bool hotSide = hot && (side < 0 ? _lastX < (r.left + r.right) / 2 : _lastX >= (r.left + r.right) / 2);
      const bool can = side < 0 ? v > c.lo : v < c.hi;
      if (pressed && _spinDir == side) p.FillRoundedRect(RectF(b.left + 1, b.top + 1, b.right - 1, b.bottom - 1), rad, rad, _colors.hlBg);
      else if (hotSide && can) p.FillRoundedRect(RectF(b.left + 1, b.top + 1, b.right - 1, b.bottom - 1), rad, rad, Mix(_colors.bg, _colors.fg, 0.16f));
      p.DrawString(side < 0 ? L"−" : L"+", b, Font(true), pressed && _spinDir == side ? _colors.hlFg : can ? _colors.fg : _colors.dim, TextAlign::Center);
    }

    p.DrawString(std::to_wstring(v), RectF(r.left + bw, r.top, r.right - bw, r.bottom), Font(), _colors.fg, TextAlign::Center);
    break;
  }

  case Choice:
  {
    p.FillRoundedRect(r, rad, rad, face);
    p.StrokeRoundedRect(RectF(r.left + 0.5f, r.top + 0.5f, r.right - 0.5f, r.bottom - 0.5f), rad, rad, _colors.border, 1);
    p.DrawString(ChoiceText(c.id), RectF(r.left + S(8), r.top, r.right - S(24), r.bottom), Font(), fg, TextAlign::Leading);
    p.DrawString(L"▾", RectF(r.right - S(22), r.top, r.right - S(6), r.bottom), Font(), _colors.dim, TextAlign::Center);
    break;
  }

  case Button:
  {
    const bool isDefault = c.id == I_Ok;
    const bool down = pressed && CtlAt(_lastX, _lastY) == index;
    Color bg = isDefault ? _colors.hlBg : face;
    if (down) bg = isDefault ? Mix(_colors.hlBg, Color(0, 0, 0), 0.2f) : Mix(_colors.bg, _colors.fg, 0.22f);
    else if (hot && isDefault) bg = Mix(_colors.hlBg, Color(1, 1, 1), 0.12f);
    p.FillRoundedRect(r, rad, rad, bg);
    if (!isDefault) p.StrokeRoundedRect(RectF(r.left + 0.5f, r.top + 0.5f, r.right - 0.5f, r.bottom - 0.5f), rad, rad, _colors.border, 1);
    p.DrawString(c.text, r, Font(), isDefault ? _colors.hlFg : fg, TextAlign::Center);
    break;
  }

  case Swatch:
  {
    const int i = c.id - I_Swatch0;
    const bool sel = i == _sel && on;
    const bool target = _dragging && hot && _pressed >= 0 && index != _pressed;
    if (sel || target) p.FillRoundedRect(RectF(r.left - S(3), r.top - S(3), r.right + S(3), r.bottom + S(3)), S(4), S(4), target ? _colors.hlBg : _colors.fg);
    p.FillRect(r, _colors.border);
    p.FillRect(RectF(r.left + 1, r.top + 1, r.right - 1, r.bottom - 1), ToColor(ActiveTheme(*_s).c[i]));
    if (!on) p.FillRect(r, Color(_colors.bg.r, _colors.bg.g, _colors.bg.b, 0.45f));
    break;
  }

  case SatVal:
  {
    p.FillRect(r, Paint::LinearGradient(PointF(r.left, 0), PointF(r.right, 0), Color(1, 1, 1), ToColor(HsvToRgb(_hueSel, 1, 1))));
    p.FillRect(r, Paint::VerticalGradient(r.top, r.bottom, Color(0, 0, 0, 0), Color(0, 0, 0)));
    if (!on) { p.FillRect(r, Color(_colors.bg.r, _colors.bg.g, _colors.bg.b, 0.7f)); break; }
    const float mx = r.left + _satSel * (r.right - r.left), my = r.top + (1 - _valSel) * (r.bottom - r.top), m = S(6);
    p.StrokeRoundedRect(RectF(mx - m, my - m, mx + m, my + m), m, m, Color(0, 0, 0, 0.6f), S(3));
    p.StrokeRoundedRect(RectF(mx - m, my - m, mx + m, my + m), m, m, Color(1, 1, 1), S(1.5f));

    // The chosen color: its name, a sample and its values, right of the hue bar
    const Rgb col = ActiveTheme(*_s).c[_sel];
    const float x = S(796), w = S(978) - x;
    p.DrawString(kThemeColorNames[_sel], RectF(x, r.top - S(2), x + w, r.top + S(20)), Font(true), _colors.fg, TextAlign::Leading);
    p.FillRect(RectF(x, r.top + S(24), x + S(60), r.top + S(52)), _colors.border);
    p.FillRect(RectF(x + 1, r.top + S(24) + 1, x + S(60) - 1, r.top + S(52) - 1), ToColor(col));
    wchar_t hex[16];
    swprintf(hex, 16, L"#%02X%02X%02X", RgbR(col), RgbG(col), RgbB(col));
    p.DrawString(hex, RectF(x + S(68), r.top + S(24), x + w, r.top + S(52)), Font(), _colors.fg, TextAlign::Leading);
    wchar_t rgb[48];
    swprintf(rgb, 48, L"R %d  G %d  B %d", RgbR(col), RgbG(col), RgbB(col));
    p.DrawString(rgb, RectF(x, r.top + S(58), x + w, r.top + S(82)), Font(), _colors.dim, TextAlign::Leading);
    break;
  }

  case Hue:
  {
    const int steps = std::max(1, (int)(r.bottom - r.top));
    for (int k = 0; k < steps; k++)
    {
      const float y0 = r.top + (r.bottom - r.top) * k / steps, y1 = r.top + (r.bottom - r.top) * (k + 1) / steps;
      p.FillRect(RectF(r.left, y0, r.right, y1 + 0.5f), ToColor(HsvToRgb((float)k / steps, 1, 1)));
    }

    if (!on) { p.FillRect(r, Color(_colors.bg.r, _colors.bg.g, _colors.bg.b, 0.7f)); break; }
    const float y = r.top + _hueSel * (r.bottom - r.top);
    p.StrokeRoundedRect(RectF(r.left - S(2), y - S(3), r.right + S(2), y + S(3)), S(2), S(2), Color(0, 0, 0, 0.6f), S(3));
    p.StrokeRoundedRect(RectF(r.left - S(2), y - S(3), r.right + S(2), y + S(3)), S(2), S(2), Color(1, 1, 1), S(1.5f));
    break;
  }
  }
}

void SettingsWindow::Draw()
{
  if (!_win || !_s) return;

  // A color changed elsewhere (a preset, the System theme): the picker follows it
  const Rgb cur = ActiveTheme(*_s).c[_sel];
  if (HsvToRgb(_hueSel, _satSel, _valSel) != cur) RgbToHsv(cur, _hueSel, _satSel, _valSel);

  const int screen = DefaultScreen(_dpy);
  cairo_surface_t* surf = cairo_xlib_surface_create(_dpy, _win, DefaultVisual(_dpy, screen), _w, _h);
  cairo_t* cr = cairo_create(surf);
  cairo_push_group(cr);    // drawn whole first: no flicker
  _painter.SetContext(cr);
  _painter.Clear(_colors.bg);
  for (size_t i = 0; i < _ctls.size(); i++) DrawCtl(_ctls[i], (int)i);
  _painter.SetContext(nullptr);
  cairo_pop_group_to_source(cr);
  cairo_paint(cr);
  cairo_destroy(cr);
  cairo_surface_destroy(surf);
  XFlush(_dpy);
}
