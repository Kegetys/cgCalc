// cgCalc - settings, theme and persistence
#pragma once
#include <cstdint>
#include <string>

// A color as 0x00BBGGRR (the same bits as a Windows COLORREF)
typedef uint32_t Rgb;
constexpr Rgb MakeRgb(int r, int g, int b) { return (Rgb)(r & 255) | ((Rgb)(g & 255) << 8) | ((Rgb)(b & 255) << 16); }
constexpr int RgbR(Rgb c) { return (int)(c & 255); }
constexpr int RgbG(Rgb c) { return (int)((c >> 8) & 255); }
constexpr int RgbB(Rgb c) { return (int)((c >> 16) & 255); }

// A window rectangle in screen pixels
struct IntRect { int left = 0, top = 0, right = 0, bottom = 0; };

class Calculator;

enum ThemeColor
{
  TC_Background,
  TC_FnButton, TC_FnText,
  TC_NumButton, TC_NumText,
  TC_OpButton, TC_OpText,
  TC_Accent, TC_AccentText,
  TC_Danger, TC_DangerText,
  TC_Toggle, TC_ToggleText,
  TC_DisplayBg, TC_DisplayText, TC_DisplayLabel,
  TC_RadText,                 // text of the DEG/RAD button when in radians
  TC_SecondButton,            // background of function keys changed by 2nd
  TC_TopBackground,           // window background around the display
  TC_AccentLine,              // line framing the button area (same as background = off)
  TC_DisplayWarning,          // error / status messages, float mode and inexact values in the display
  TC_SecondText,              // text of function keys changed by 2nd
  TC_StackButton, TC_StackText,   // the stack keys: roll ↑ / ↓ and x⇄y
  TC_DigitAccent,             // a narrow band along the bottom of the digit keys (= digit button: none)
  TC_Count
};

extern const wchar_t* const kThemeColorNames[TC_Count];
extern const wchar_t* const kThemeColorKeys[TC_Count];

struct Theme
{
  Rgb c[TC_Count];
  int effects = 60;           // 0..100: amount of gradient / bevel / shadow on buttons
  int rounding = 100;         // 0..150: rounded corners; 0 = square corners and narrower gaps; over 100: only the keys round more
  bool plainDangerKeys = false;   // draw C / backspace as function keys (Danger only colors errors)

  // Display colors follow the system accent color (Windows: the title bar color), at the same
  // perceived lightness as the theme's own; a (nearly) gray accent keeps the theme's colors
  bool accentDisplay = false;

  // Windows 11: the title bar in the TopBackground color (set per preset)
  bool titleBarColor = true;
};

// Colors that accentDisplay recolors (editing one of them turns accentDisplay off)
bool IsAccentDisplayColor(int i);

struct ThemePreset
{
  const wchar_t* name;
  Theme theme;
};

const ThemePreset* GetThemePresets(int* count);

// Colors added after the first ones, from the older ones: as the keys looked before they existed
void DeriveNewColors(Theme& t, int from = TC_SecondText);

enum ModKey { MK_Off, MK_Shift, MK_Alt, MK_Ctrl, MK_Count };
extern const wchar_t* const kModKeyNames[MK_Count];

struct Settings
{
  std::wstring displayFont = L"Segoe UI";
  std::wstring buttonFont = L"Segoe UI";
  int displayFontPct = 148;
  int buttonFontPct = 100;
  int stackDepth = 4;         // visible stack lines (portrait layout)
  int stackDepthWide = 6;     // visible stack lines in the wide layout, 3..16
  bool wideActive = false;    // not saved: the wide layout is in use
  int& ActiveDepth() { return wideActive ? stackDepthWide : stackDepth; }
  int precision = 10;         // significant digits
  int memoryGap = 0;          // empty stack lines always kept between the stack and the memory lines (0..99)
  int vecPrecision = 6;       // ... for vectors that would otherwise be drawn too small
  bool topmost = false;
  bool showTooltips = true;
  int modKey = MK_Alt;        // keyboard key that gives 2nd while held
  bool showBF16 = false;      // show the bf16 button in the float mode row
  bool stickySecond = true;   // 2nd stays on until clicked again
  bool rollAll = true;        // R↑ / R↓ rotate the whole stack, not just the visible lines
  bool invertRoll = false;    // ↑ / ↓ swap: the stack rolls the other way (as if a cursor moved)
  bool hoverEffects = true;   // highlight the button and drag handle under the mouse
  bool roundSteps = false;    // float modes: round each step of vector / multi-step ops (GPU style)
  bool changeCue = true;     // fade changed display text briefly, so a change is noticed
  int rowScale = 70;          // height of the upper button rows vs. digit rows, 50..100 %
  Theme theme;
  bool windowsTheme = false;  // use WindowsTheme() instead of 'theme' (which is kept for later)
  bool hasCustomTheme = false; // a theme pasted in (Android: from a desktop ini), kept to choose again
  Theme customTheme;
  IntRect window;             // saved window position (empty = default)

  // Layouts chosen automatically by the window size (at least one of the first three is on)
  bool layoutLandscape = true;    // wide: display and upper rows left, enter + digits right
  bool layoutFull = true;         // portrait with all keys
  bool layoutHalf = true;         // portrait with the display and the rows under it
  bool layoutDisplay = true;      // just the display, when the window is too short for the others
  bool displayOnly = false;   // shrunk to just the display (title bar double-click), until resized
  IntRect fullWindow;         // window size before that shrink, to bring the keys back
  bool vecPage = false;

  Settings();
  void ResetTheme();

  // First start (no ini yet): the cgCalc preset in light mode, cgCalc VFD in dark mode. Chosen once
  // and saved like any theme (it doesn't follow later mode changes).
  void ChooseFirstTheme();
};

// Theme that follows the system light / dark app mode, in the style of the Windows calculator
// ("Windows" theme in the settings). Cached; RefreshWindowsTheme() re-reads the mode after the
// system settings change.
const Theme& WindowsTheme();
void RefreshWindowsTheme();

// A platform's own system theme in place of the Windows-style one (Android: Material You colors);
// nullptr: back to the Windows style
void SetSystemTheme(const Theme* t);

// A new random theme: tinted dark or light backgrounds, 1..3 accent colors from a color scheme,
// readable texts. Now and then it breaks some of those rules.
Theme RandomTheme();

// The theme in use: the Windows theme or the own theme; display colors from the system accent color
// if it has accentDisplay
const Theme& ActiveTheme(const Settings& s);

// The system accent color, from the platform (valid = false: none, the themes keep their colors)
void SetSystemAccent(Rgb color, bool valid);

// Settings and calculator state as ini text ("[Section]" lines, "Key=Value"; lines end with "\r\n")
void LoadSettingsText(const std::wstring& text, Settings& s, Calculator& calc);
std::wstring SaveSettingsText(const Settings& s, const Calculator& calc);

// A [Theme] section (or a whole ini, or only its "Key=Value" lines) as a theme, starting from 'base'
// for anything missing. Returns 0: no theme keys found, 1: a theme in 't', 2: the system theme ("Windows=1").
int ParseThemeText(const std::wstring& text, const Theme& base, Theme& t);

// The settings the engine reads itself (precision, rolling, rounding steps) copied into it.
// (rollDepth follows the active layout and is set when drawing.)
void ApplyCalcSettings(const Settings& s, Calculator& calc);

// --- From the platform ---
// The system uses a dark app mode
bool SystemDarkMode();

// Load / save settings and calculator state (Windows: cgCalc.ini next to the exe if writable,
// otherwise %APPDATA%\cgCalc)
void LoadAll(Settings& s, Calculator& calc);
void SaveAll(const Settings& s, const Calculator& calc);
