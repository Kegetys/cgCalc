// cgCalc - settings and theme editor dialog
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <dwmapi.h>
#include <set>
#include <string>
#include <algorithm>
#include "SettingsDlg.h"
#include "resource.h"
#include "../version.h"

namespace
{
  const int kFirstPreset = 1;    // preset list: "Windows", then the presets
  struct DlgCtx
  {
    Settings* s;
    Settings backup;
    std::function<void()> onChange;
    bool updating;
  };

  COLORREF g_customColors[16];

  // Dragging a color swatch onto another copies its color there (a click still opens the picker)
  const UINT WM_APP_COPYCOLOR = WM_APP + 1;   // wParam: from, lParam: to (ThemeColor)
  struct SwatchDrag { int from = -1; POINT start = {}; bool dragging = false; };
  SwatchDrag g_swatchDrag;

  // The enabled swatch under a screen point, -1 = none
  int SwatchAt(HWND dlg, POINT pt)
  {
    for (int i = 0; i < TC_Count; i++)
    {
      HWND b = GetDlgItem(dlg, IDC_COLOR0 + i);
      RECT r;
      if (b && IsWindowEnabled(b) && GetWindowRect(b, &r) && PtInRect(&r, pt)) return i;
    }

    return -1;
  }

  // Color swatch subclass: drag one onto another to copy its color
  LRESULT CALLBACK SwatchProc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR)
  {
    SwatchDrag& d = g_swatchDrag;
    switch (msg)
    {
    case WM_LBUTTONDOWN:
      d = SwatchDrag();
      d.from = GetDlgCtrlID(h) - IDC_COLOR0;
      GetCursorPos(&d.start);
      break;

    case WM_MOUSEMOVE:
      if (d.from >= 0 && (wp & MK_LBUTTON))
      {
        POINT p;
        GetCursorPos(&p);
        if (!d.dragging && (std::abs(p.x - d.start.x) > GetSystemMetrics(SM_CXDRAG) ||
                            std::abs(p.y - d.start.y) > GetSystemMetrics(SM_CYDRAG)))
        {
          d.dragging = true;
          SendMessageW(h, BM_SETSTATE, FALSE, 0);
        }

        if (d.dragging)
        {
          const int t = SwatchAt(GetParent(h), p);
          SetCursor(LoadCursorW(nullptr, t >= 0 && t != d.from ? IDC_HAND : IDC_NO));
          return 0;
        }
      }
      break;

    case WM_LBUTTONUP:
      if (d.dragging)
      {
        // Not passed on: no click (no color picker)
        const int from = d.from;
        d = SwatchDrag();
        ReleaseCapture();
        POINT p;
        GetCursorPos(&p);
        HWND dlg = GetParent(h);
        const int t = SwatchAt(dlg, p);
        if (t >= 0 && t != from) SendMessageW(dlg, WM_APP_COPYCOLOR, (WPARAM)from, (LPARAM)t);
        return 0;
      }

      d = SwatchDrag();
      break;

    case WM_NCDESTROY:
      RemoveWindowSubclass(h, SwatchProc, 1);
      break;
    }

    return DefSubclassProc(h, msg, wp, lp);
  }

  // Collects installed font names (not the vertical '@' variants)
  int CALLBACK FontEnumProc(const LOGFONTW* lf, const TEXTMETRICW*, DWORD, LPARAM lp)
  {
    if (lf->lfFaceName[0] != L'@') ((std::set<std::wstring>*)lp)->insert(lf->lfFaceName);
    return 1;
  }

  // Font combo box helpers
  void FillFontCombo(HWND dlg, int id, const std::set<std::wstring>& fonts)
  {
    HWND cb = GetDlgItem(dlg, id);
    SendMessageW(cb, WM_SETREDRAW, FALSE, 0);
    for (const auto& f : fonts) SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)f.c_str());
    SendMessageW(cb, WM_SETREDRAW, TRUE, 0);
  }

  void SelectFont(HWND dlg, int id, const std::wstring& face)
  {
    HWND cb = GetDlgItem(dlg, id);
    LRESULT i = SendMessageW(cb, CB_FINDSTRINGEXACT, (WPARAM)-1, (LPARAM)face.c_str());
    if (i == CB_ERR) i = SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)face.c_str());
    SendMessageW(cb, CB_SETCURSEL, i, 0);
  }

  std::wstring GetComboText(HWND dlg, int id)
  {
    HWND cb = GetDlgItem(dlg, id);
    LRESULT i = SendMessageW(cb, CB_GETCURSEL, 0, 0);
    if (i == CB_ERR) return L"";

    LRESULT len = SendMessageW(cb, CB_GETLBTEXTLEN, i, 0);
    std::wstring s((size_t)len + 1, L'\0');
    SendMessageW(cb, CB_GETLBTEXT, i, (LPARAM)&s[0]);
    s.resize((size_t)len);
    return s;
  }

  void SetPercentLabel(HWND dlg, int id, int v)
  {
    SetDlgItemTextW(dlg, id, (std::to_wstring(v) + L"%").c_str());
  }

  // A slider with ticks every tenth of its range
  void SetupTrackbar(HWND dlg, int id, int lo, int hi, int pos)
  {
    HWND tb = GetDlgItem(dlg, id);
    SendMessageW(tb, TBM_SETRANGE, FALSE, MAKELPARAM(lo, hi));
    SendMessageW(tb, TBM_SETPAGESIZE, 0, 10);
    SendMessageW(tb, TBM_SETTICFREQ, (hi - lo) / 10, 0);
    SendMessageW(tb, TBM_SETPOS, TRUE, pos);
  }

  // Windows 11 and later: a window's title bar color can be set (Windows 10 refuses DWMWA_CAPTION_COLOR)
  bool CaptionColorSupported(HWND wnd)
  {
    static int supported = -1;
    if (supported < 0)
    {
      const COLORREF def = 0xFFFFFFFF;    // DWMWA_COLOR_DEFAULT: nothing changes
      supported = SUCCEEDED(DwmSetWindowAttribute(wnd, 35, &def, sizeof(def)));   // 35 = DWMWA_CAPTION_COLOR
    }
    return supported != 0;
  }

  // Copy all settings values into the controls
  void Refresh(HWND dlg, DlgCtx* ctx)
  {
    const Settings& s = *ctx->s;
    ctx->updating = true;
    SelectFont(dlg, IDC_DISPFONT, s.displayFont);
    SelectFont(dlg, IDC_BTNFONT, s.buttonFont);
    SendDlgItemMessageW(dlg, IDC_DISPSIZE, TBM_SETPOS, TRUE, s.displayFontPct);
    SendDlgItemMessageW(dlg, IDC_BTNSIZE, TBM_SETPOS, TRUE, s.buttonFontPct);
    SendDlgItemMessageW(dlg, IDC_EFFECTS, TBM_SETPOS, TRUE, ActiveTheme(s).effects);
    SetPercentLabel(dlg, IDC_DISPSIZE_VAL, s.displayFontPct);
    SetPercentLabel(dlg, IDC_BTNSIZE_VAL, s.buttonFontPct);
    SetPercentLabel(dlg, IDC_EFFECTS_VAL, ActiveTheme(s).effects);
    SendDlgItemMessageW(dlg, IDC_ROUNDING, TBM_SETPOS, TRUE, ActiveTheme(s).rounding);
    SetPercentLabel(dlg, IDC_ROUNDING_VAL, ActiveTheme(s).rounding);
    SetDlgItemInt(dlg, IDC_DEPTH, s.stackDepth, FALSE);
    SetDlgItemInt(dlg, IDC_DEPTHWIDE, s.stackDepthWide, FALSE);
    SetDlgItemInt(dlg, IDC_PREC, s.precision, FALSE);
    SetDlgItemInt(dlg, IDC_VECPREC, s.vecPrecision, FALSE);
    SetDlgItemInt(dlg, IDC_MEMGAP, s.memoryGap, FALSE);
    CheckDlgButton(dlg, IDC_TOPMOST, s.topmost ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(dlg, IDC_TOOLTIPS, s.showTooltips ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(dlg, IDC_SHOWBF16, s.showBF16 ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(dlg, IDC_STICKY2ND, s.stickySecond ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(dlg, IDC_ROLLALL, s.rollAll ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(dlg, IDC_INVERTROLL, s.invertRoll ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(dlg, IDC_HOVER, s.hoverEffects ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(dlg, IDC_CHANGECUE, s.changeCue ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(dlg, IDC_ROUNDSTEPS, s.roundSteps ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(dlg, IDC_LAYOUT_LAND, s.layoutLandscape ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(dlg, IDC_LAYOUT_FULL, s.layoutFull ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(dlg, IDC_LAYOUT_HALF, s.layoutHalf ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(dlg, IDC_LAYOUT_DISP, s.layoutDisplay ? BST_CHECKED : BST_UNCHECKED);
    SendDlgItemMessageW(dlg, IDC_ROWSCALE, TBM_SETPOS, TRUE, s.rowScale);
    SetPercentLabel(dlg, IDC_ROWSCALE_VAL, s.rowScale);
    SendDlgItemMessageW(dlg, IDC_MODKEY, CB_SETCURSEL, s.modKey, 0);

    // Preset list: "Windows", the presets, "Custom". Show the matching preset name if the
    // theme is unmodified.
    int count;
    const ThemePreset* presets = GetThemePresets(&count);
    int sel = count + kFirstPreset; // "Custom"
    if (s.windowsTheme) sel = 0;
    else
      for (int i = 0; i < count; i++)
        if (presets[i].theme.effects == s.theme.effects && presets[i].theme.rounding == s.theme.rounding && presets[i].theme.accentDisplay == s.theme.accentDisplay && presets[i].theme.titleBarColor == s.theme.titleBarColor && !memcmp(presets[i].theme.c, s.theme.c, sizeof(s.theme.c))) { sel = i + kFirstPreset; break; }
    SendDlgItemMessageW(dlg, IDC_PRESET, CB_SETCURSEL, sel, 0);

    // The Windows theme can't be edited: grey out the effects and color controls
    const BOOL editable = !s.windowsTheme;
    EnableWindow(GetDlgItem(dlg, IDC_EFFECTS), editable);
    EnableWindow(GetDlgItem(dlg, IDC_EFFECTS_VAL), editable);
    EnableWindow(GetDlgItem(dlg, IDC_ROUNDING), editable);
    EnableWindow(GetDlgItem(dlg, IDC_ROUNDING_VAL), editable);
    CheckDlgButton(dlg, IDC_TITLEBAR, ActiveTheme(s).titleBarColor ? BST_CHECKED : BST_UNCHECKED);
    EnableWindow(GetDlgItem(dlg, IDC_TITLEBAR), editable && CaptionColorSupported(dlg));
    for (int i = 0; i < TC_Count; i++)
    {
      EnableWindow(GetDlgItem(dlg, IDC_COLOR0 + i), editable);
      EnableWindow(GetDlgItem(dlg, IDC_COLORLBL0 + i), editable);
      InvalidateRect(GetDlgItem(dlg, IDC_COLOR0 + i), nullptr, FALSE);
    }

    ctx->updating = false;
  }

  // A control changed: settings applied live (the main window redraws)
  void Changed(HWND dlg, DlgCtx* ctx, bool themeChanged)
  {
    if (ctx->updating) return;

    if (themeChanged)
    {
      // Theme edited by hand: show "Custom" unless it matches a preset again
      Refresh(dlg, ctx);
    }

    ctx->onChange();
  }

  HFONT g_boldFont = nullptr;

  // Create the color swatch rows (label + owner-drawn button) in two columns
  void CreateSwatches(HWND dlg)
  {
    HFONT font = (HFONT)SendMessageW(dlg, WM_GETFONT, 0, 0);
    HINSTANCE inst = (HINSTANCE)GetWindowLongPtrW(dlg, GWLP_HINSTANCE);

    // Listed in this order: backgrounds first, display warnings with the other display colors
    static const int order[TC_Count] = {
      TC_Background, TC_TopBackground, TC_AccentLine, TC_FnButton, TC_FnText, TC_NumButton, TC_NumText,
      TC_OpButton, TC_OpText, TC_Accent, TC_AccentText, TC_Danger, TC_DangerText, TC_Toggle, TC_ToggleText,
      TC_DigitAccent, TC_StackButton, TC_StackText,
      TC_DisplayBg, TC_DisplayText, TC_DisplayLabel, TC_DisplayWarning, TC_RadText,
      TC_SecondButton, TC_SecondText };
    const int perCol = (TC_Count + 1) / 2;
    for (int pos = 0; pos < TC_Count; pos++)
    {
      const int i = order[pos];
      int col = pos / perCol, row = pos % perCol;
      RECT lr = { 14 + col * 141, 299 + row * 14, 14 + col * 141 + 88, 299 + row * 14 + 9 };
      RECT br = { 104 + col * 141, 297 + row * 14, 104 + col * 141 + 38, 297 + row * 14 + 12 };
      MapDialogRect(dlg, &lr);
      MapDialogRect(dlg, &br);
      HWND l = CreateWindowExW(0, L"STATIC", kThemeColorNames[i], WS_CHILD | WS_VISIBLE | SS_LEFT,
                               lr.left, lr.top, lr.right - lr.left, lr.bottom - lr.top, dlg,
                               (HMENU)(INT_PTR)(IDC_COLORLBL0 + i), inst, nullptr);
      HWND b = CreateWindowExW(0, L"BUTTON", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                               br.left, br.top, br.right - br.left, br.bottom - br.top, dlg,
                               (HMENU)(INT_PTR)(IDC_COLOR0 + i), inst, nullptr);
      SendMessageW(l, WM_SETFONT, (WPARAM)font, FALSE);
      SendMessageW(b, WM_SETFONT, (WPARAM)font, FALSE);
      SetWindowSubclass(b, SwatchProc, 1, 0);
    }

    // A hint in the free row under the second column, in bold (the font is deleted with the dialog)
    RECT hr = { 14 + 141, 299 + (TC_Count - perCol) * 14, 14 + 141 + 128, 299 + (TC_Count - perCol) * 14 + 9 };
    MapDialogRect(dlg, &hr);
    HWND h = CreateWindowExW(0, L"STATIC", L"Drag to copy colors", WS_CHILD | WS_VISIBLE | SS_LEFT,
                             hr.left, hr.top, hr.right - hr.left, hr.bottom - hr.top, dlg, nullptr, inst, nullptr);
    LOGFONTW lf = {};
    GetObjectW(font, sizeof(lf), &lf);
    lf.lfWeight = FW_BOLD;
    g_boldFont = CreateFontIndirectW(&lf);
    SendMessageW(h, WM_SETFONT, (WPARAM)(g_boldFont ? g_boldFont : font), FALSE);
  }

  // Hover help for the settings controls (always on; "Show button tooltips" is for the calculator keys)
  void AddTooltips(HWND dlg)
  {
    static const struct { int id; const wchar_t* text; } tips[] =
    {
      { IDC_DISPFONT, L"Font of the stack display." },
      { IDC_DISPSIZE, L"Size of the display text." },
      { IDC_BTNFONT, L"Font of the button labels." },
      { IDC_BTNSIZE, L"Size of the button labels." },
      { IDC_DEPTH, L"Stack lines shown in the portrait layout.\nDragging the handle above the display changes this too." },
      { IDC_DEPTHWIDE, L"Stack lines shown in the landscape layout (at least 3).\nDragging the handle above the display changes this too." },
      { IDC_PREC, L"Significant digits shown for decimal numbers (3–17).\nOnly the display is rounded, not the values." },
      { IDC_VECPREC, L"Significant digits for a vector whose line would get too small to read (3–17).\nUsed instead of the above only for such lines." },
      { IDC_MEMGAP, L"Empty stack lines always kept between the stack and the memory lines (0–99).\nAt most the empty lines on the display: a big number keeps the memory just above it, scroll up to see it." },
      { IDC_MODKEY, L"Keyboard key that turns 2nd on while it is held." },
      { IDC_SHOWBF16, L"Adds a bf16 (bfloat16) button to the float mode row." },
      { IDC_ROLLALL, L"↑ / ↓ roll the whole stack.\nWhen off, only the visible lines roll." },
      { IDC_INVERTROLL, L"↑ / ↓ (keys and keyboard) roll the other way,\nas if a cursor moved over the stack instead of the stack moving." },
      { IDC_TOPMOST, L"Keep the calculator above other windows." },
      { IDC_TOOLTIPS, L"Show what a calculator key does when the mouse is over it." },
      { IDC_STICKY2ND, L"2nd stays on until it is clicked again.\nWhen off, it turns off after one function." },
      { IDC_ROWSCALE, L"Height of the function rows compared to the digit rows (100% = all equal)." },
      { IDC_HOVER, L"Highlight the button and the drag handle under the mouse." },
      { IDC_CHANGECUE, L"Briefly fade display text that changed, so a change is easy to notice." },
      { IDC_ROUNDSTEPS, L"In float modes, round every intermediate result of multi-step functions\n"
                        L"(dot, cross, |v|, normalize, lerp, reflect…) to the format, like a GPU without FMA.\n"
                        L"When off, they are computed in double and rounded once at the end." },
      { IDC_LAYOUT_LAND, L"Window clearly wider than tall: display and function rows on the left,\nenter and digits on the right." },
      { IDC_LAYOUT_FULL, L"Portrait layout with all keys." },
      { IDC_LAYOUT_HALF, L"Portrait layout with the display and the rows under it,\nwhen the window is too short for all keys." },
      { IDC_LAYOUT_DISP, L"Just the display, when the window is too short for the other layouts.\nDouble-clicking the title bar always gives this." },
      { IDC_PRESET, L"Ready-made themes. \"Windows\" follows the Windows light / dark mode and can't be edited." },
      { IDC_EFFECTS, L"Amount of gradient, bevel and shadow on the buttons." },
      { IDC_ROUNDING, L"How round the button corners are.\nAt 0 they are square and the gaps are thinner." },
      { IDC_RANDOMTHEME, L"Make a new random theme." },
      { IDC_TITLEBAR, L"Color the window's title bar with the theme's top background (Windows 11 and later)." },
      { IDC_RESET, L"Reset all settings and the theme to defaults." },
    };

    HWND tt = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX,
                              CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, dlg, nullptr,
                              (HINSTANCE)GetWindowLongPtrW(dlg, GWLP_HINSTANCE), nullptr);
    if (!tt) return;

    SendMessageW(tt, TTM_SETMAXTIPWIDTH, 0, 500);
    SendMessageW(tt, TTM_SETDELAYTIME, TTDT_AUTOPOP, 20000);
    for (const auto& t : tips)
    {
      HWND c = GetDlgItem(dlg, t.id);
      if (!c) continue;

      TOOLINFOW ti = { sizeof(ti) };
      ti.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
      ti.hwnd = dlg;
      ti.uId = (UINT_PTR)c;
      ti.lpszText = (LPWSTR)t.text;
      SendMessageW(tt, TTM_ADDTOOLW, 0, (LPARAM)&ti);

      // The spin buttons next to the edit fields get the same text
      HWND spin = t.id == IDC_DEPTH ? GetDlgItem(dlg, IDC_DEPTH_SPIN) : t.id == IDC_DEPTHWIDE ? GetDlgItem(dlg, IDC_DEPTHWIDE_SPIN)
                : t.id == IDC_PREC ? GetDlgItem(dlg, IDC_PREC_SPIN) : t.id == IDC_VECPREC ? GetDlgItem(dlg, IDC_VECPREC_SPIN)
                : t.id == IDC_MEMGAP ? GetDlgItem(dlg, IDC_MEMGAP_SPIN) : nullptr;
      if (spin) { ti.uId = (UINT_PTR)spin; SendMessageW(tt, TTM_ADDTOOLW, 0, (LPARAM)&ti); }
    }

    for (int i = 0; i < TC_Count; i++)
    {
      TOOLINFOW ti = { sizeof(ti) };
      ti.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
      ti.hwnd = dlg;
      ti.uId = (UINT_PTR)GetDlgItem(dlg, IDC_COLOR0 + i);
      ti.lpszText = (LPWSTR)L"Click to pick a color.\nDrag onto another color to copy this one there.";
      SendMessageW(tt, TTM_ADDTOOLW, 0, (LPARAM)&ti);
    }
  }

  // Put the dialog beside the calculator so changes can be previewed
  void PlaceBesideOwner(HWND dlg)
  {
    HWND owner = GetWindow(dlg, GW_OWNER);
    if (!owner) return;

    RECT o, d;
    GetWindowRect(owner, &o);
    GetWindowRect(dlg, &d);
    int w = d.right - d.left, h = d.bottom - d.top;
    MONITORINFO mi = { sizeof(mi) };
    GetMonitorInfoW(MonitorFromWindow(owner, MONITOR_DEFAULTTONEAREST), &mi);
    RECT wa = mi.rcWork;
    int x = o.right + 8;
    if (x + w > wa.right) x = o.left - w - 8;
    if (x < wa.left) x = std::max((LONG)wa.left, std::min(o.left + 20, wa.right - w));
    int y = std::max(wa.top, std::min(o.top, wa.bottom - h));
    SetWindowPos(dlg, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
  }

  // The settings dialog: every change applies at once; Cancel restores the settings it started with
  INT_PTR CALLBACK DlgProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp)
  {
    DlgCtx* ctx = (DlgCtx*)GetWindowLongPtrW(dlg, DWLP_USER);
    switch (msg)
    {
    case WM_INITDIALOG:
    {
      ctx = (DlgCtx*)lp;
      SetWindowLongPtrW(dlg, DWLP_USER, (LONG_PTR)ctx);
      SetWindowTextW(dlg, L"cgCalc " CGCALC_VERSION_W L" Settings");
      SetDlgItemTextW(dlg, IDC_ABOUT, CGCALC_BYLINE_W);
      {
        // The web link centered under the byline
        HWND link = GetDlgItem(dlg, IDC_WEBLINK);
        RECT r;
        GetWindowRect(link, &r);
        MapWindowPoints(nullptr, dlg, (POINT*)&r, 2);
        SIZE ideal = {};
        SendMessageW(link, LM_GETIDEALSIZE, r.right - r.left, (LPARAM)&ideal);
        if (ideal.cx > 0 && ideal.cx < r.right - r.left)
          SetWindowPos(link, nullptr, r.left + (r.right - r.left - ideal.cx) / 2, r.top, ideal.cx, r.bottom - r.top,
                       SWP_NOZORDER | SWP_NOACTIVATE);
      }
      ctx->updating = true;

      std::set<std::wstring> fonts;
      HDC dc = GetDC(nullptr);
      LOGFONTW lf = {};
      lf.lfCharSet = DEFAULT_CHARSET;
      EnumFontFamiliesExW(dc, &lf, FontEnumProc, (LPARAM)&fonts, 0);
      ReleaseDC(nullptr, dc);
      FillFontCombo(dlg, IDC_DISPFONT, fonts);
      FillFontCombo(dlg, IDC_BTNFONT, fonts);

      SetupTrackbar(dlg, IDC_DISPSIZE, 50, 200, ctx->s->displayFontPct);
      SetupTrackbar(dlg, IDC_BTNSIZE, 50, 200, ctx->s->buttonFontPct);
      SetupTrackbar(dlg, IDC_EFFECTS, 0, 100, ActiveTheme(*ctx->s).effects);
      SetupTrackbar(dlg, IDC_ROUNDING, 0, 150, ActiveTheme(*ctx->s).rounding);
      SetupTrackbar(dlg, IDC_ROWSCALE, 50, 100, ctx->s->rowScale);
      SendDlgItemMessageW(dlg, IDC_DEPTH_SPIN, UDM_SETRANGE32, 1, 16);
      SendDlgItemMessageW(dlg, IDC_DEPTHWIDE_SPIN, UDM_SETRANGE32, 3, 16);
      SendDlgItemMessageW(dlg, IDC_PREC_SPIN, UDM_SETRANGE32, 3, 17);
      SendDlgItemMessageW(dlg, IDC_VECPREC_SPIN, UDM_SETRANGE32, 3, 17);
      SendDlgItemMessageW(dlg, IDC_MEMGAP_SPIN, UDM_SETRANGE32, 0, 99);

      int count;
      const ThemePreset* presets = GetThemePresets(&count);
      SendDlgItemMessageW(dlg, IDC_PRESET, CB_ADDSTRING, 0, (LPARAM)L"Windows");
      for (int i = 0; i < count; i++) SendDlgItemMessageW(dlg, IDC_PRESET, CB_ADDSTRING, 0, (LPARAM)presets[i].name);
      SendDlgItemMessageW(dlg, IDC_PRESET, CB_ADDSTRING, 0, (LPARAM)L"Custom");
      for (int i = 0; i < MK_Count; i++) SendDlgItemMessageW(dlg, IDC_MODKEY, CB_ADDSTRING, 0, (LPARAM)kModKeyNames[i]);

      CreateSwatches(dlg);
      AddTooltips(dlg);
      Refresh(dlg, ctx);
      PlaceBesideOwner(dlg);
      return TRUE;
    }

    case WM_HSCROLL:
    {
      if (!ctx) break;

      int id = GetDlgCtrlID((HWND)lp);
      int pos = (int)SendMessageW((HWND)lp, TBM_GETPOS, 0, 0);
      Settings& s = *ctx->s;
      if (id == IDC_DISPSIZE) { s.displayFontPct = pos; SetPercentLabel(dlg, IDC_DISPSIZE_VAL, pos); Changed(dlg, ctx, false); }
      else if (id == IDC_BTNSIZE) { s.buttonFontPct = pos; SetPercentLabel(dlg, IDC_BTNSIZE_VAL, pos); Changed(dlg, ctx, false); }
      else if (id == IDC_ROWSCALE) { s.rowScale = pos; SetPercentLabel(dlg, IDC_ROWSCALE_VAL, pos); Changed(dlg, ctx, false); }
      else if (id == IDC_EFFECTS)
      {
        if (s.theme.effects != pos) { s.theme.effects = pos; SetPercentLabel(dlg, IDC_EFFECTS_VAL, pos); Changed(dlg, ctx, true); }
      }
      else if (id == IDC_ROUNDING)
      {
        if (s.theme.rounding != pos) { s.theme.rounding = pos; SetPercentLabel(dlg, IDC_ROUNDING_VAL, pos); Changed(dlg, ctx, true); }
      }

      return TRUE;
    }

    case WM_APP_COPYCOLOR:
    {
      const int from = (int)wp, to = (int)lp;
      if (!ctx || ctx->s->windowsTheme || from < 0 || from >= TC_Count || to < 0 || to >= TC_Count) break;

      ctx->s->theme.c[to] = ctx->s->theme.c[from];
      if (IsAccentDisplayColor(to)) ctx->s->theme.accentDisplay = false;  // an own display color
      Changed(dlg, ctx, true);
      return TRUE;
    }

    case WM_DRAWITEM:
    {
      const DRAWITEMSTRUCT* di = (const DRAWITEMSTRUCT*)lp;
      int i = (int)di->CtlID - IDC_COLOR0;
      if (!ctx || i < 0 || i >= TC_Count) break;

      RECT r = di->rcItem;
      FillRect(di->hDC, &r, GetSysColorBrush(COLOR_BTNSHADOW));
      InflateRect(&r, -1, -1);
      HBRUSH br = CreateSolidBrush(ActiveTheme(*ctx->s).c[i]);
      FillRect(di->hDC, &r, br);
      DeleteObject(br);
      if (di->itemState & ODS_FOCUS)
      {
        InflateRect(&r, -2, -2);
        DrawFocusRect(di->hDC, &r);
      }

      return TRUE;
    }

    case WM_NOTIFY:
    {
      const NMHDR* nm = (const NMHDR*)lp;
      if (nm->idFrom == IDC_WEBLINK && (nm->code == NM_CLICK || nm->code == NM_RETURN))
      {
        ShellExecuteW(dlg, L"open", ((const NMLINK*)lp)->item.szUrl, nullptr, nullptr, SW_SHOWNORMAL);
        return TRUE;
      }
      break;
    }

    case WM_DESTROY:
      if (g_boldFont) { DeleteObject(g_boldFont); g_boldFont = nullptr; }
      break;

    case WM_COMMAND:
    {
      if (!ctx) break;

      int id = LOWORD(wp), code = HIWORD(wp);
      Settings& s = *ctx->s;

      if (id >= IDC_COLOR0 && id < IDC_COLOR0 + TC_Count && code == BN_CLICKED)
      {
        CHOOSECOLORW cc = { sizeof(cc) };
        cc.hwndOwner = dlg;
        cc.rgbResult = s.theme.c[id - IDC_COLOR0];
        cc.lpCustColors = g_customColors;
        cc.Flags = CC_RGBINIT | CC_FULLOPEN;
        if (ChooseColorW(&cc))
        {
          s.theme.c[id - IDC_COLOR0] = cc.rgbResult;
          if (IsAccentDisplayColor(id - IDC_COLOR0)) s.theme.accentDisplay = false;  // an own display color
          Changed(dlg, ctx, true);
        }

        return TRUE;
      }

      switch (id)
      {
      case IDC_DISPFONT:
      case IDC_BTNFONT:
        if (code == CBN_SELCHANGE)
        {
          std::wstring f = GetComboText(dlg, id);
          if (!f.empty()) (id == IDC_DISPFONT ? s.displayFont : s.buttonFont) = f;
          Changed(dlg, ctx, false);
        }

        return TRUE;

      case IDC_DEPTH:
      case IDC_DEPTHWIDE:
      case IDC_PREC:
      case IDC_VECPREC:
      case IDC_MEMGAP:
        if (code == EN_CHANGE && !ctx->updating)
        {
          BOOL ok;
          int v = (int)GetDlgItemInt(dlg, id, &ok, FALSE);
          if (ok)
          {
            if (id == IDC_DEPTH) s.stackDepth = std::max(1, std::min(16, v));
            else if (id == IDC_DEPTHWIDE) s.stackDepthWide = std::max(3, std::min(16, v));
            else if (id == IDC_PREC) s.precision = std::max(3, std::min(17, v));
            else if (id == IDC_MEMGAP) s.memoryGap = std::max(0, std::min(99, v));
            else s.vecPrecision = std::max(3, std::min(17, v));
            Changed(dlg, ctx, false);
          }
        }

        return TRUE;

      case IDC_TITLEBAR:
        s.theme.titleBarColor = IsDlgButtonChecked(dlg, IDC_TITLEBAR) == BST_CHECKED;
        Changed(dlg, ctx, true);
        return TRUE;

      case IDC_TOPMOST:
        s.topmost = IsDlgButtonChecked(dlg, IDC_TOPMOST) == BST_CHECKED;
        Changed(dlg, ctx, false);
        return TRUE;

      case IDC_TOOLTIPS:
        s.showTooltips = IsDlgButtonChecked(dlg, IDC_TOOLTIPS) == BST_CHECKED;
        Changed(dlg, ctx, false);
        return TRUE;

      case IDC_SHOWBF16:
        s.showBF16 = IsDlgButtonChecked(dlg, IDC_SHOWBF16) == BST_CHECKED;
        Changed(dlg, ctx, false);
        return TRUE;

      case IDC_STICKY2ND:
        s.stickySecond = IsDlgButtonChecked(dlg, IDC_STICKY2ND) == BST_CHECKED;
        Changed(dlg, ctx, false);
        return TRUE;

      case IDC_HOVER:
        s.hoverEffects = IsDlgButtonChecked(dlg, IDC_HOVER) == BST_CHECKED;
        Changed(dlg, ctx, false);
        return TRUE;

      case IDC_LAYOUT_LAND:
      case IDC_LAYOUT_FULL:
      case IDC_LAYOUT_HALF:
      case IDC_LAYOUT_DISP:
      {
        const bool on = IsDlgButtonChecked(dlg, id) == BST_CHECKED;
        bool& flag = id == IDC_LAYOUT_LAND ? s.layoutLandscape : id == IDC_LAYOUT_FULL ? s.layoutFull :
                     id == IDC_LAYOUT_HALF ? s.layoutHalf : s.layoutDisplay;
        flag = on;

        // At least one layout with keys must stay on, or Settings couldn't be reached
        if (!s.layoutLandscape && !s.layoutFull && !s.layoutHalf)
        {
          flag = true;
          CheckDlgButton(dlg, id, BST_CHECKED);
          MessageBeep(MB_OK);
          return TRUE;
        }

        Changed(dlg, ctx, false);
        return TRUE;
      }

      case IDC_CHANGECUE:
        s.changeCue = IsDlgButtonChecked(dlg, IDC_CHANGECUE) == BST_CHECKED;
        Changed(dlg, ctx, false);
        return TRUE;

      case IDC_ROUNDSTEPS:
        s.roundSteps = IsDlgButtonChecked(dlg, IDC_ROUNDSTEPS) == BST_CHECKED;
        Changed(dlg, ctx, false);
        return TRUE;

      case IDC_INVERTROLL:
        s.invertRoll = IsDlgButtonChecked(dlg, IDC_INVERTROLL) == BST_CHECKED;
        Changed(dlg, ctx, false);
        return TRUE;

      case IDC_ROLLALL:
        s.rollAll = IsDlgButtonChecked(dlg, IDC_ROLLALL) == BST_CHECKED;
        Changed(dlg, ctx, false);
        return TRUE;

      case IDC_MODKEY:
        if (code == CBN_SELCHANGE && !ctx->updating)
        {
          int sel = (int)SendDlgItemMessageW(dlg, IDC_MODKEY, CB_GETCURSEL, 0, 0);
          if (sel >= 0 && sel < MK_Count) s.modKey = sel;
          Changed(dlg, ctx, false);
        }

        return TRUE;

      case IDC_PRESET:
        if (code == CBN_SELCHANGE && !ctx->updating)
        {
          int count;
          const ThemePreset* presets = GetThemePresets(&count);
          int sel = (int)SendDlgItemMessageW(dlg, IDC_PRESET, CB_GETCURSEL, 0, 0);
          if (sel == 0)
          {
            // Windows theme; the own theme stays in s.theme for switching back
            RefreshWindowsTheme();
            s.windowsTheme = true;
            Changed(dlg, ctx, true);
          }
          else if (sel >= kFirstPreset && sel < kFirstPreset + count)
          {
            s.windowsTheme = false;
            s.theme = presets[sel - kFirstPreset].theme;
            Changed(dlg, ctx, true);
          }
          else if (s.windowsTheme)
          {
            // "Custom": back to the own theme as it was
            s.windowsTheme = false;
            Changed(dlg, ctx, true);
          }
        }

        return TRUE;

      case IDC_RANDOMTHEME:
        s.windowsTheme = false;
        s.theme = RandomTheme();
        Changed(dlg, ctx, true);
        return TRUE;

      case IDC_RESET:
      {
        Settings def;
        def.window = s.window;
        def.vecPage = s.vecPage;
        s = def;
        Refresh(dlg, ctx);
        ctx->onChange();
        return TRUE;
      }

      case IDOK:
        EndDialog(dlg, IDOK);
        return TRUE;

      case IDCANCEL:
        *ctx->s = ctx->backup;
        ctx->onChange();
        EndDialog(dlg, IDCANCEL);
        return TRUE;
      }
      break;
    }
    }

    return FALSE;
  }
}

// (see SettingsDlg.h)
bool ShowSettingsDialog(HWND owner, Settings& s, std::function<void()> onChange)
{
  DlgCtx ctx;
  ctx.s = &s;
  ctx.backup = s;
  ctx.onChange = std::move(onChange);
  ctx.updating = false;
  return DialogBoxParamW((HINSTANCE)GetWindowLongPtrW(owner, GWLP_HINSTANCE), MAKEINTRESOURCEW(IDD_SETTINGS),
                         owner, DlgProc, (LPARAM)&ctx) == IDOK;
}
