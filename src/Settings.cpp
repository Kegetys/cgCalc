// cgCalc - settings, theme and persistence
#include "Settings.h"
#include "Calc.h"
#include <map>
#include <vector>
#include <cwchar>
#include <cstdlib>
#include <cstdio>
#include <cmath>
#include <cstring>
#include <algorithm>
#include <random>
#include <chrono>
#include <utility>

using Value = Calculator::Value;
using FloatMode = Calculator::FloatMode;

const wchar_t* const kThemeColorNames[TC_Count] =
{
  L"Background",
  L"Function button", L"Function text",
  L"Digit button", L"Digit text",
  L"Operator button", L"Operator text",
  L"Accent button", L"Accent text",
  L"Clear button", L"Clear text",
  L"Selected button", L"Selected text",
  L"Display background", L"Display text", L"Display labels",
  L"RAD indicator text", L"2nd functions", L"Top background", L"Accent line", L"Display warnings",
  L"2nd functions text", L"Stack keys", L"Stack keys text", L"Digit button accent",
};

const wchar_t* const kModKeyNames[MK_Count] = { L"Off", L"Shift", L"Alt", L"Ctrl" };

const wchar_t* const kThemeColorKeys[TC_Count] =
{
  L"Background",
  L"FnButton", L"FnText",
  L"NumButton", L"NumText",
  L"OpButton", L"OpText",
  L"Accent", L"AccentText",
  L"Danger", L"DangerText",
  L"Toggle", L"ToggleText",
  L"DisplayBg", L"DisplayText", L"DisplayLabel",
  L"RadText", L"SecondButton", L"TopBackground", L"AccentLine", L"DisplayWarning",
  L"SecondText", L"StackButton", L"StackText", L"DigitAccent",
};

// Order: Background, Fn, FnText, Num, NumText, Op, OpText, Accent, AccentText,
//        Danger, DangerText, Toggle, ToggleText, DisplayBg, DisplayText, DisplayLabel, RadText, SecondButton, TopBackground, AccentLine, DisplayWarning
// (SecondText, StackButton, StackText, DigitAccent may be left out (all zero): DeriveNewColors fills them in)
#define HX(v) MakeRgb(((v) >> 16) & 255, ((v) >> 8) & 255, (v) & 255)
// The cgCalc themes: all colors, the display ones given (DisplayBg, DisplayText, DisplayLabel, TopBackground, DisplayWarning)
#define CGCALC_COLORS(dispBg, dispText, dispLabel, topBg, warning) \
  HX(0x4E545C), \
  HX(0x000409), HX(0xDFE2E6), \
  HX(0x05070C), HX(0xD2D2D2), \
  HX(0x05070C), HX(0xBDCAC8), \
  HX(0x0FE3B9), HX(0x1E140A), \
  HX(0xEF6F29), HX(0x000000), \
  HX(0xB0B6BD), HX(0x000000), \
  HX(dispBg), HX(dispText), HX(dispLabel), \
  HX(0xFF6B33), HX(0x000409), HX(topBg), HX(0x79838E), HX(warning), \
  HX(0xA3EDDE), HX(0x55626C), HX(0xEAEAEA), HX(0x636C76)
static ThemePreset kPresets[] =
{
  { L"cgCalc", { { CGCALC_COLORS(0x9EB1AC, 0x060909, 0x273232, 0x6F7882, 0xBD0404) }, 45, 73, false, false, false } },
  // (display colors from the system accent color; these are the ones for a gray accent)
  { L"cgCalc VFD", { { CGCALC_COLORS(0x131A18, 0x10E9BD, 0x0DB795, 0x131A18, 0xFF5717) }, 45, 73, false, true, false } },
  { L"Graphite", { {
    MakeRgb(44, 45, 48),
    MakeRgb(74, 77, 82),   MakeRgb(240, 240, 240),
    MakeRgb(226, 226, 226), MakeRgb(25, 25, 25),
    MakeRgb(108, 95, 89),  MakeRgb(245, 245, 245),
    MakeRgb(24, 178, 206), MakeRgb(255, 255, 255),
    MakeRgb(178, 38, 42),  MakeRgb(255, 255, 255),
    MakeRgb(232, 232, 232), MakeRgb(25, 25, 25),
    MakeRgb(206, 222, 178), MakeRgb(28, 30, 26), MakeRgb(84, 100, 66),
    MakeRgb(255, 170, 60), MakeRgb(66, 80, 104), MakeRgb(44, 45, 48), MakeRgb(44, 45, 48), MakeRgb(178, 38, 42) }, 33, 140 } },
  { L"Light", { {
    MakeRgb(214, 216, 220),
    MakeRgb(178, 182, 190), MakeRgb(30, 30, 30),
    MakeRgb(250, 250, 250), MakeRgb(30, 30, 30),
    MakeRgb(150, 160, 176), MakeRgb(255, 255, 255),
    MakeRgb(0, 170, 200),  MakeRgb(255, 255, 255),
    MakeRgb(210, 70, 70),  MakeRgb(255, 255, 255),
    MakeRgb(60, 64, 72),   MakeRgb(255, 255, 255),
    MakeRgb(242, 244, 238), MakeRgb(20, 20, 20), MakeRgb(120, 124, 130),
    MakeRgb(220, 90, 30), MakeRgb(160, 180, 214), MakeRgb(242, 244, 238), MakeRgb(214, 216, 220), MakeRgb(210, 70, 70) }, 10, 20, false, false, false } },
  { L"Value", { {
    HX(0xA0A0A0),
    HX(0x323232), HX(0xDCDCDC),
    HX(0x484848), HX(0xFFFFFF),
    HX(0x3C3C3C), HX(0xFFFFFF),
    HX(0x636363), HX(0xFFFFFF),
    HX(0xC73263), HX(0xFFFFFF),
    HX(0xC8C8C8), HX(0x141414),
    HX(0x121212), HX(0xEBEBEB), HX(0x888888),
    HX(0xFFAA3C), HX(0x323232), HX(0x1E1E1E), HX(0x515151), HX(0xC73263),
    HX(0xF4D5DE), HX(0x323232), HX(0xDCDCDC), HX(0xA0A0A0) }, 20, 80 } },
  { L"Forest", { {
    MakeRgb(30, 30, 30),
    MakeRgb(50, 50, 50),   MakeRgb(220, 220, 220),
    MakeRgb(207, 207, 207), MakeRgb(0, 0, 0),
    MakeRgb(60, 60, 60),   MakeRgb(255, 255, 255),
    MakeRgb(99, 99, 99),   MakeRgb(255, 255, 255),
    MakeRgb(70, 179, 73),  MakeRgb(255, 255, 255),
    MakeRgb(200, 200, 200), MakeRgb(20, 20, 20),
    MakeRgb(255, 255, 255), MakeRgb(0, 0, 0), MakeRgb(136, 136, 136),
    MakeRgb(255, 170, 60), MakeRgb(84, 99, 85), MakeRgb(221, 221, 221), MakeRgb(70, 179, 73), MakeRgb(70, 179, 73) }, 13, 130 } },
  { L"VFD-120", { {
    HX(0xE2DBC0),
    HX(0xBBB39F), HX(0x000000),
    HX(0x191919), HX(0xF1EEEB),
    HX(0x7A6949), HX(0xFFFFFF),
    HX(0xBBB39F), HX(0x000000),
    HX(0xD15E18), HX(0xFFFFFF),
    HX(0xFFFFFF), HX(0x2D2D2D),
    HX(0x062324), HX(0x2BF4FF), HX(0x2BC4D0),
    HX(0x33FFF4), HX(0xBBB39F), HX(0x062324), HX(0xDFD9C4), HX(0xD15E18),
    HX(0x000000), HX(0xBBB39F), HX(0x000000), HX(0x191919) }, 45, 60 } },
  { L"Vector", { {
    MakeRgb(35, 33, 31),
    MakeRgb(0, 0, 0),      MakeRgb(206, 206, 206),
    MakeRgb(247, 250, 241), MakeRgb(44, 38, 32),
    MakeRgb(247, 250, 241), MakeRgb(0, 0, 0),
    MakeRgb(45, 174, 236), MakeRgb(0, 0, 0),
    MakeRgb(236, 226, 45), MakeRgb(4, 3, 2),
    MakeRgb(28, 180, 253), MakeRgb(30, 20, 10),
    MakeRgb(9, 34, 10),    MakeRgb(53, 255, 43), MakeRgb(51, 204, 47),
    MakeRgb(28, 180, 253), MakeRgb(35, 35, 35), MakeRgb(9, 34, 10), MakeRgb(0, 0, 0), MakeRgb(236, 226, 45) }, 100, 150, false, false, false } },
  { L"Midnight", { {
    MakeRgb(18, 22, 32),
    MakeRgb(36, 44, 62),   MakeRgb(200, 214, 240),
    MakeRgb(52, 62, 86),   MakeRgb(255, 255, 255),
    MakeRgb(46, 58, 96),   MakeRgb(150, 220, 255),
    MakeRgb(0, 200, 230),  MakeRgb(10, 20, 30),
    MakeRgb(200, 50, 80),  MakeRgb(255, 255, 255),
    MakeRgb(0, 160, 200),  MakeRgb(255, 255, 255),
    MakeRgb(10, 14, 22),   MakeRgb(120, 230, 255), MakeRgb(70, 100, 130),
    MakeRgb(255, 190, 80), MakeRgb(30, 64, 92), MakeRgb(18, 22, 32), MakeRgb(18, 22, 32), MakeRgb(200, 50, 80) }, 0, 33 } },
  { L"Amber", { {
    HX(0x1C1814),
    HX(0x342E28), HX(0xFFBE5A),
    HX(0x463E36), HX(0xFFD28C),
    HX(0x5A462C), HX(0xFFC86E),
    HX(0x00BED2), HX(0x0A1414),
    HX(0xAA321E), HX(0xFFE6C8),
    HX(0xFFB03C), HX(0x1E140A),
    HX(0x14100A), HX(0xFFB43C), HX(0x966428),
    HX(0x78DCFF), HX(0x503A22), HX(0x14100A), HX(0x1C1814), HX(0xAA321E),
    HX(0xFFBE5A), HX(0x342E28), HX(0xFFBE5A), HX(0x1C1814) }, 20, 80 } },
  { L"Flat", { {
    MakeRgb(30, 30, 30),
    MakeRgb(50, 50, 50),   MakeRgb(220, 220, 220),
    MakeRgb(72, 72, 72),   MakeRgb(255, 255, 255),
    MakeRgb(60, 60, 60),   MakeRgb(255, 255, 255),
    MakeRgb(0, 180, 200),  MakeRgb(255, 255, 255),
    MakeRgb(150, 40, 40),  MakeRgb(255, 255, 255),
    MakeRgb(200, 200, 200), MakeRgb(20, 20, 20),
    MakeRgb(18, 18, 18),   MakeRgb(235, 235, 235), MakeRgb(110, 110, 110),
    MakeRgb(255, 170, 60), MakeRgb(44, 56, 70), MakeRgb(18, 18, 18), MakeRgb(30, 30, 30), MakeRgb(150, 40, 40) }, 0, 8 } },
  { L"Admiral", { {
    HX(0x393933),
    HX(0xD9CDA6), HX(0x000000),
    HX(0xD9CDA6), HX(0x000000),
    HX(0x4B9894), HX(0xFFFFFF),
    HX(0xD41D25), HX(0xECE2C8),
    HX(0xD41D25), HX(0xECE2C8),
    HX(0x78D93E), HX(0xF8E7B1),
    HX(0x091C16), HX(0x56C99E), HX(0x56C99E),
    HX(0x5C8E3E), HX(0x5C8E3E), HX(0x000000), HX(0x555142), HX(0xFFAF60),
    HX(0xECE2C8), HX(0xD41D25), HX(0xECE2C8), HX(0x7F7F7F) }, 100, 150 } },
  // Classic HP style: cream keys, orange / blue shift colors, red LED display
  { L"Woodstock", { {
    HX(0x3A3734),
    HX(0x282624), HX(0xECE2C8),
    HX(0xE8DEC4), HX(0x2C2620),
    HX(0xC4B89C), HX(0x2C2620),
    HX(0x282624), HX(0xF9F5EC),
    HX(0x2088DD), HX(0xF5F0E4),
    HX(0xE98C10), HX(0x1E140A),
    HX(0x22080A), HX(0xFF352B), HX(0xCB3730),
    HX(0xFF9632), HX(0x282624), HX(0x242220), HX(0x44413E), HX(0x2088DD),
    HX(0x81BCED), HX(0x282624), HX(0xECE2C8), HX(0xC4B89C) }, 78, 100 } },
  { L"Austin", { {
    HX(0x272523),
    HX(0x282624), HX(0xB5C6CE),
    HX(0xB5C6CE), HX(0x2C2620),
    HX(0xC89C4D), HX(0x2C2620),
    HX(0x282624), HX(0xF9F5EC),
    HX(0xC89C4D), HX(0x2C2620),
    HX(0xC89C4D), HX(0x1E140A),
    HX(0x22080A), HX(0xFF352B), HX(0xCB3730),
    HX(0xFF3338), HX(0x000000), HX(0x22080A), HX(0xD6C087), HX(0xC89C4D),
    HX(0xB5C6CE), HX(0x282624), HX(0xF9F5EC), HX(0xB5C6CE) }, 42, 81, false, false, false } },
  { L"Cinema", { {
    HX(0x1B1D19),
    HX(0x272629), HX(0xF1EFF1),
    HX(0x39373A), HX(0xDFD5E4),
    HX(0x23DBF0), HX(0x221D24),
    HX(0xE2B358), HX(0x232220),
    HX(0x23DBF0), HX(0x0F0D0B),
    HX(0x23DBF0), HX(0x090807),
    HX(0x0A0A08), HX(0x1CEBFE), HX(0x17B0BE),
    HX(0xE2B358), HX(0x000000), HX(0x0A0A08), HX(0x23D1E4), HX(0xF3EE1F),
    HX(0xF1EFF1), HX(0x39373A), HX(0xDFD5E4), HX(0x39373A) }, 27, 48 } },
  { L"Sage", { {
    HX(0xD6E0DB),
    HX(0xD3DDD7), HX(0x171B19),
    HX(0xC7D3CB), HX(0x151A17),
    HX(0xC7D3CB), HX(0x1C2820),
    HX(0x2BB0EB), HX(0xE8ECEE),
    HX(0xB15727), HX(0xD8E0E4),
    HX(0x2BB0EB), HX(0x070B0C),
    HX(0x081C10), HX(0x51B8EA), HX(0x217695),
    HX(0x090E0B), HX(0xAAD2DC), HX(0x081C10), HX(0xE0E9E4), HX(0xB15727),
    HX(0x171B19), HX(0x2BB0EB), HX(0xE8ECEE), HX(0xC7D3CB) }, 51, 88, false, false, false } },
  { L"Concrete", { {
    MakeRgb(74, 74, 74),
    MakeRgb(89, 89, 89),   MakeRgb(236, 226, 200),
    MakeRgb(83, 83, 83),   MakeRgb(239, 236, 233),
    MakeRgb(85, 85, 85),   MakeRgb(255, 255, 255),
    MakeRgb(173, 173, 173), MakeRgb(30, 20, 10),
    MakeRgb(173, 173, 173), MakeRgb(0, 0, 0),
    MakeRgb(201, 201, 201), MakeRgb(30, 20, 10),
    MakeRgb(122, 122, 122), MakeRgb(37, 37, 37), MakeRgb(54, 54, 54),
    MakeRgb(125, 147, 181), MakeRgb(115, 115, 115), MakeRgb(98, 98, 98), MakeRgb(120, 120, 120), MakeRgb(228, 211, 3) }, 31, 144 } },
  { L"Nightfall", { {
    HX(0x000000),
    HX(0x000000), HX(0xC8D9EC),
    HX(0x000000), HX(0xEFECE9),
    HX(0x000000), HX(0xFFFFFF),
    HX(0x000000), HX(0xFFFFFF),
    HX(0x000000), HX(0xE1E1E1),
    HX(0x5A6B7E), HX(0xFFFFFF),
    HX(0x000000), HX(0xD8D8D8), HX(0x9D9D9D),
    HX(0xB5AE7D), HX(0x000000), HX(0x000000), HX(0x000000), HX(0xE84B00),
    HX(0xB5AE7D), HX(0x000000), HX(0xC8D9EC), HX(0x232C32) }, 22, 70 } },
  { L"Snowfall", { {
    HX(0xFFFFFF),
    HX(0xFFFFFF), HX(0x000000),
    HX(0xFFFFFF), HX(0x201C17),
    HX(0xFFFFFF), HX(0x201C17),
    HX(0xFFFFFF), HX(0x201C17),
    HX(0xFFFFFF), HX(0x284E73),
    HX(0x8E9DAE), HX(0xFFFFFF),
    HX(0xFFFFFF), HX(0x182025), HX(0x3E5262),
    HX(0x968D54), HX(0xFFFFFF), HX(0xFFFFFF), HX(0xFFFFFF), HX(0xE84B00),
    HX(0x457092), HX(0xFFFFFF), HX(0x201C17), HX(0xD2DBDF) }, 19, 70 } },
  { L"Saturn", { {
    HX(0x62636C),
    HX(0x000000), HX(0xE4ECEF),
    HX(0x17171C), HX(0xFFFFFF),
    HX(0x000000), HX(0xFFFFFF),
    HX(0x35CAA2), HX(0x1E140A),
    HX(0xCA60AA), HX(0x000000),
    HX(0xFFFFFF), HX(0x1E140A),
    HX(0x7EAD92), HX(0x003D51), HX(0x00505B),
    HX(0xFF9632), HX(0x1B1B23), HX(0x7D7E88), HX(0x54555A), HX(0xB0EADA),
    HX(0xFFFFFF), HX(0x17171C), HX(0xFFFFFF), HX(0x191919) }, 73, 111, false, false, false } },
  // Voyager style (HP-12C / HP-15C): black keys, blue / orange shift colors, gray LCD
  { L"Voyager 12", { {
    MakeRgb(70, 70, 70),
    MakeRgb(0, 0, 0),      MakeRgb(236, 226, 200),
    MakeRgb(0, 0, 0),      MakeRgb(239, 236, 233),
    MakeRgb(0, 0, 0),      MakeRgb(255, 255, 255),
    MakeRgb(55, 160, 200), MakeRgb(30, 20, 10),
    MakeRgb(218, 104, 20), MakeRgb(0, 0, 0),
    MakeRgb(241, 222, 163), MakeRgb(30, 20, 10),
    MakeRgb(148, 145, 133), MakeRgb(0, 0, 0), HX(0x2A2A2A),
    MakeRgb(255, 150, 50), MakeRgb(29, 26, 24), MakeRgb(248, 231, 177), MakeRgb(150, 140, 105), MakeRgb(255, 175, 96),
    MakeRgb(236, 226, 200), MakeRgb(0, 0, 0), MakeRgb(236, 226, 200), HX(0x5A91A5) }, 69 } },
  { L"Voyager 15", { {
    MakeRgb(70, 70, 70),
    MakeRgb(0, 0, 0),      MakeRgb(236, 226, 200),
    MakeRgb(0, 0, 0),      MakeRgb(239, 236, 233),
    MakeRgb(0, 0, 0),      MakeRgb(255, 255, 255),
    MakeRgb(65, 171, 211), MakeRgb(30, 20, 10),
    MakeRgb(218, 104, 20), MakeRgb(0, 0, 0),
    MakeRgb(201, 201, 201), MakeRgb(30, 20, 10),
    MakeRgb(140, 140, 140), MakeRgb(0, 0, 0), HX(0x2A2A2A),
    MakeRgb(255, 150, 50), MakeRgb(20, 20, 20), MakeRgb(205, 205, 205), MakeRgb(164, 164, 164), MakeRgb(255, 165, 74) }, 89 } },
};

#undef CGCALC_COLORS
#undef HX

// Colors added after a theme was made (an older ini or preset) follow its existing ones
void DeriveNewColors(Theme& t, int from)
{
  Rgb* c = t.c;
  if (from <= TC_SecondText) c[TC_SecondText] = c[TC_FnText];
  if (from <= TC_StackButton) c[TC_StackButton] = c[TC_FnButton];
  if (from <= TC_StackText) c[TC_StackText] = c[TC_FnText];
  if (from <= TC_DigitAccent) c[TC_DigitAccent] = c[TC_NumButton];
}

// The built-in themes (their newer colors derived once, on first use)
const ThemePreset* GetThemePresets(int* count)
{
  static const bool derived = []
  {
    for (ThemePreset& p : kPresets)
    {
      const Rgb* c = p.theme.c;
      if (!c[TC_SecondText] && !c[TC_StackButton] && !c[TC_StackText] && !c[TC_DigitAccent])
        DeriveNewColors(p.theme);
    }

    return true;
  }();
  (void)derived;
  *count = (int)(sizeof(kPresets) / sizeof(kPresets[0]));
  return kPresets;
}

Settings::Settings() { ResetTheme(); }
void Settings::ResetTheme() { int n; theme = GetThemePresets(&n)[0].theme; }
void Settings::ChooseFirstTheme() { int n; theme = GetThemePresets(&n)[SystemDarkMode() ? 1 : 0].theme; }

// ---------------------------------------------------------------------------
// Windows theme (follows the system light / dark mode)
// ---------------------------------------------------------------------------

namespace
{
  // a blended towards b by t (0..1)
  Rgb MixColor(Rgb a, Rgb b, float t)
  {
    auto m = [t](int x, int y) { return (uint8_t)(x + (y - x) * t + 0.5f); };
    return MakeRgb(m(RgbR(a), RgbR(b)), m(RgbG(a), RgbG(b)), m(RgbB(a), RgbB(b)));
  }

  // The "Windows" theme: flat grays like the Windows calculator, light or dark by the system mode
  Theme BuildWindowsTheme()
  {
    const bool dark = SystemDarkMode();

    Theme t;
    Rgb* c = t.c;
    if (dark)
    {
      const Rgb bg = MakeRgb(31, 31, 31), fn = MakeRgb(19, 19, 19), num = MakeRgb(6, 6, 6), text = MakeRgb(255, 255, 255);
      c[TC_Background] = bg;
      c[TC_FnButton] = fn;        c[TC_FnText] = text;
      c[TC_NumButton] = num;      c[TC_NumText] = text;
      c[TC_OpButton] = fn;        c[TC_OpText] = text;
      c[TC_DisplayBg] = bg;       c[TC_DisplayText] = text; c[TC_DisplayLabel] = MakeRgb(158, 158, 158);
      c[TC_Danger] = MakeRgb(255, 153, 164); c[TC_DangerText] = MakeRgb(0, 0, 0);
      t.effects = 0;
    }
    else
    {
      const Rgb bg = MakeRgb(230, 230, 230), fn = MakeRgb(240, 240, 240), num = MakeRgb(250, 250, 250), text = MakeRgb(0, 0, 0);
      c[TC_Background] = bg;
      c[TC_FnButton] = fn;        c[TC_FnText] = text;
      c[TC_NumButton] = num;      c[TC_NumText] = text;
      c[TC_OpButton] = fn;        c[TC_OpText] = text;
      c[TC_DisplayBg] = bg;       c[TC_DisplayText] = text; c[TC_DisplayLabel] = MakeRgb(95, 95, 95);
      c[TC_Danger] = MakeRgb(196, 43, 28); c[TC_DangerText] = MakeRgb(255, 255, 255);
      t.effects = 0;
    }

    t.rounding = 0;     // flat, square keys with thin gaps

    // Like the Windows calculator, no colored keys: enter / undo look like function keys and
    // C / backspace too (plainDangerKeys). The red Danger color is only used for error and
    // status text in the display.
    c[TC_Accent] = c[TC_FnButton];  c[TC_AccentText] = c[TC_FnText];
    t.plainDangerKeys = true;

    // Selected mode key and the 2nd functions: a slightly different gray
    c[TC_Toggle] = MixColor(c[TC_FnButton], c[TC_FnText], dark ? 0.22f : 0.18f);
    c[TC_ToggleText] = c[TC_FnText];
    c[TC_SecondButton] = MixColor(c[TC_FnButton], c[TC_FnText], 0.08f);
    c[TC_RadText] = c[TC_FnText];
    c[TC_TopBackground] = c[TC_Background];
    c[TC_AccentLine] = c[TC_Background];     // off
    c[TC_DisplayWarning] = c[TC_Danger];
    t.titleBarColor = false;    // the Windows title bar as it is
    DeriveNewColors(t);
    return t;
  }

  Theme g_windowsTheme = BuildWindowsTheme();
  Theme g_systemTheme;
  bool g_haveSystemTheme = false;
}

const Theme& WindowsTheme() { return g_haveSystemTheme ? g_systemTheme : g_windowsTheme; }
void RefreshWindowsTheme() { g_windowsTheme = BuildWindowsTheme(); }

// (see Settings.h)
void SetSystemTheme(const Theme* t)
{
  g_haveSystemTheme = t != nullptr;
  if (t) g_systemTheme = *t;
}

// ---------------------------------------------------------------------------
// Display colors from the system accent color (accentDisplay, "cgCalc VFD")
// ---------------------------------------------------------------------------

namespace
{
  Rgb g_accent = 0;
  bool g_accentValid = false;

  // OKLCH (Oklab in polar form): L is perceived lightness, so a color keeps its apparent
  // brightness when only the hue changes (blue gets more light in RGB than green at the same L)
  struct Lch { float L, C, h; };     // h in radians

  // sRGB channel (0..255) to linear light, and back
  float ToLinear(int v)
  {
    const float c = v / 255.f;
    return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
  }

  float FromLinear(float x) { return x <= 0.0031308f ? x * 12.92f : 1.055f * std::pow(x, 1 / 2.4f) - 0.055f; }

  // sRGB to OKLCH
  Lch RgbToLch(Rgb c)
  {
    const float r = ToLinear(RgbR(c)), g = ToLinear(RgbG(c)), b = ToLinear(RgbB(c));
    const float l = std::cbrt(0.4122214708f * r + 0.5363325363f * g + 0.0514459929f * b);
    const float m = std::cbrt(0.2119034982f * r + 0.6806995451f * g + 0.1073969566f * b);
    const float s = std::cbrt(0.0883024619f * r + 0.2817188376f * g + 0.6299787005f * b);
    const float L = 0.2104542553f * l + 0.7936177850f * m - 0.0040720468f * s;
    const float A = 1.9779984951f * l - 2.4285922050f * m + 0.4505937099f * s;
    const float B = 0.0259040371f * l + 0.7827717662f * m - 0.8086757660f * s;
    return { L, std::sqrt(A * A + B * B), std::atan2(B, A) };
  }

  // false: outside sRGB (out is then clamped)
  bool LchToRgb(float L, float C, float h, Rgb* out)
  {
    const float A = C * std::cos(h), B = C * std::sin(h);
    const float l = L + 0.3963377774f * A + 0.2158037573f * B;
    const float m = L - 0.1055613458f * A - 0.0638541728f * B;
    const float s = L - 0.0894841775f * A - 1.2914855480f * B;
    const float l3 = l * l * l, m3 = m * m * m, s3 = s * s * s;
    const float lin[3] = {
      4.0767416621f * l3 - 3.3077115913f * m3 + 0.2309699292f * s3,
      -1.2684380046f * l3 + 2.6097574011f * m3 - 0.3413193965f * s3,
      -0.0041960863f * l3 - 0.7034186147f * m3 + 1.7076147010f * s3 };
    bool inside = true;
    int v[3];
    for (int i = 0; i < 3; i++)
    {
      if (lin[i] < -0.0001f || lin[i] > 1.0001f) inside = false;
      const float x = FromLinear((std::min)(1.f, (std::max)(0.f, lin[i])));
      v[i] = (int)std::lround(x * 255);
    }

    *out = MakeRgb(v[0], v[1], v[2]);
    return inside;
  }

  // The color at lightness L and hue h with chroma C, or the most C that sRGB has there
  Rgb LchInGamut(float L, float C, float h)
  {
    Rgb out;
    if (LchToRgb(L, C, h, &out)) return out;

    float lo = 0, hi = C;
    for (int i = 0; i < 20; i++)
    {
      const float mid = (lo + hi) * 0.5f;
      if (LchToRgb(L, mid, h, &out)) lo = mid; else hi = mid;
    }

    LchToRgb(L, lo, h, &out);
    return out;
  }

  // The display colors of an accentDisplay theme recolored to the accent's hue (see Theme::accentDisplay)
  void ApplyAccent(Theme& t, Rgb accent)
  {
    const Lch a = RgbToLch(accent);
    if (a.C < 0.03f) return;    // gray or grayish (Windows' "slate" grays, OKLCH chroma under 0.03): the theme's own colors

    // Each display color keeps its lightness and chroma and takes the accent's hue: a grayish
    // accent gets the theme's saturation, and every hue is about as bright as the original
    // (Hues that sRGB can't make that vivid that light, like red at the VFD text's lightness,
    // give up a little lightness (up to 0.1) to keep at least 80 % of the chroma; the labels by
    // the same amount, so they stay as much dimmer than the text)
    const Lch text = RgbToLch(t.c[TC_DisplayText]);
    float dl = 0;
    for (Rgb out; dl < 0.1f && !LchToRgb(text.L - dl, text.C * 0.8f, a.h, &out); dl += 0.005f) {}
    auto recolor = [&](Rgb c, float down) { const Lch p = RgbToLch(c); return LchInGamut(p.L - down, p.C, a.h); };
    const bool topIsDisplay = t.c[TC_TopBackground] == t.c[TC_DisplayBg];
    t.c[TC_DisplayBg] = recolor(t.c[TC_DisplayBg], 0);
    t.c[TC_DisplayText] = recolor(t.c[TC_DisplayText], dl);
    t.c[TC_DisplayLabel] = recolor(t.c[TC_DisplayLabel], dl);
    if (topIsDisplay) t.c[TC_TopBackground] = t.c[TC_DisplayBg];

    // Warnings must stand out from the text: a hue at least 60° away from the accent's
    const float kPi = 3.14159265f, minDist = kPi / 3;
    const Lch w = RgbToLch(t.c[TC_DisplayWarning]);
    float d = std::remainder(w.h - a.h, 2 * kPi);
    if (std::fabs(d) < minDist && w.C > 0.02f)
      t.c[TC_DisplayWarning] = LchInGamut(w.L, w.C, a.h + (d < 0 ? -minDist : minDist));
  }

  // All of two themes equal (the accent cache's key)
  bool SameTheme(const Theme& a, const Theme& b)
  {
    return !std::memcmp(a.c, b.c, sizeof(a.c)) && a.effects == b.effects && a.rounding == b.rounding &&
           a.plainDangerKeys == b.plainDangerKeys && a.accentDisplay == b.accentDisplay &&
           a.titleBarColor == b.titleBarColor;
  }
}

// (see Settings.h)
bool IsAccentDisplayColor(int i)
{
  return i == TC_DisplayBg || i == TC_DisplayText || i == TC_DisplayLabel || i == TC_TopBackground || i == TC_DisplayWarning;
}

// (see Settings.h)
void SetSystemAccent(Rgb color, bool valid)
{
  g_accent = color;
  g_accentValid = valid;
}

// (see Settings.h)
const Theme& ActiveTheme(const Settings& s)
{
  if (s.windowsTheme) return WindowsTheme();

  const Theme& own = s.theme;
  if (!own.accentDisplay || !g_accentValid) return own;

  // Cached: called for every key drawn
  static Theme src, result;
  static Rgb srcAccent = 0;
  static bool have = false;
  if (!have || srcAccent != g_accent || !SameTheme(src, own))
  {
    src = result = own;
    srcAccent = g_accent;
    ApplyAccent(result, g_accent);
    have = true;
  }

  return result;
}

// ---------------------------------------------------------------------------
// Random theme
// ---------------------------------------------------------------------------

namespace
{
  struct Rng
  {
    std::mt19937 g;
    float F(float a, float b) { return std::uniform_real_distribution<float>(a, b)(g); }
    int I(int a, int b) { return std::uniform_int_distribution<int>(a, b)(g); }
    bool P(float p) { return F(0.0f, 1.0f) < p; }
  };

  float Clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

  // Hue in degrees (any value), saturation and lightness 0..1
  Rgb Hsl(float h, float s, float l)
  {
    h = fmodf(h, 360.0f);
    if (h < 0.0f) h += 360.0f;
    s = Clamp01(s);
    l = Clamp01(l);
    const float c = (1.0f - fabsf(2.0f * l - 1.0f)) * s;
    const float x = c * (1.0f - fabsf(fmodf(h / 60.0f, 2.0f) - 1.0f));
    const float m = l - c * 0.5f;
    float r = 0, g = 0, b = 0;
    switch ((int)(h / 60.0f))
    {
    case 0: r = c; g = x; break;
    case 1: r = x; g = c; break;
    case 2: g = c; b = x; break;
    case 3: g = x; b = c; break;
    case 4: r = x; b = c; break;
    default: r = c; b = x; break;
    }

    auto q = [m](float v) { return (uint8_t)(Clamp01(v + m) * 255.0f + 0.5f); };
    return MakeRgb(q(r), q(g), q(b));
  }

  // Relative luminance (WCAG)
  float Luminance(Rgb c)
  {
    return 0.2126f * ToLinear(RgbR(c)) + 0.7152f * ToLinear(RgbG(c)) + 0.0722f * ToLinear(RgbB(c));
  }

  // WCAG contrast ratio (1..21)
  float Contrast(Rgb a, Rgb b)
  {
    float la = Luminance(a), lb = Luminance(b);
    if (la < lb) std::swap(la, lb);
    return (la + 0.05f) / (lb + 0.05f);
  }

  // Near-white or near-black text (slightly tinted), whichever reads better on bg
  Rgb TextFor(Rng& r, Rgb bg, float hue)
  {
    return Luminance(bg) < 0.18f ? Hsl(hue, r.F(0.0f, 0.3f), r.F(0.86f, 0.97f))
                                 : Hsl(hue, r.F(0.0f, 0.3f), r.F(0.03f, 0.14f));
  }

  // 'want' (e.g. an accent color) if it is readable on bg, otherwise a neutral text color
  Rgb TextPrefer(Rng& r, Rgb bg, Rgb want, float hue, float minContrast = 4.0f)
  {
    return Contrast(bg, want) >= minContrast ? want : TextFor(r, bg, hue);
  }
}

// (see Settings.h; the rules are in the comments below)
Theme RandomTheme()
{
  Rng r{ std::mt19937(std::random_device{}() ^ (unsigned)std::chrono::steady_clock::now().time_since_epoch().count()) };
  Theme t;
  Rgb* c = t.c;

  // About one in eight themes breaks some of the rules below
  const bool wild = r.P(0.12f);
  const bool dark = r.P(0.6f);

  // Background: a dark or light, only slightly tinted color
  const float baseHue = r.F(0.0f, 360.0f);
  const float bgSat = (wild && r.P(0.4f)) ? r.F(0.35f, 0.85f) : r.F(0.03f, 0.22f);
  const float bgL = dark ? r.F(0.06f, 0.17f) : r.F(0.80f, 0.93f);
  c[TC_Background] = Hsl(baseHue, bgSat, bgL);

  // Top background: the same, a darker shade of it, or a tinted color of its own
  const float topRoll = r.F(0.0f, 1.0f);
  if (topRoll < 0.3f) c[TC_TopBackground] = c[TC_Background];
  else if (topRoll < 0.7f) c[TC_TopBackground] = Hsl(baseHue + r.F(-20.0f, 20.0f), bgSat * r.F(0.5f, 1.5f), dark ? r.F(0.02f, bgL) : r.F(0.10f, 0.30f));
  else c[TC_TopBackground] = Hsl(r.F(0.0f, 360.0f), r.F(0.05f, 0.4f), dark ? r.F(0.04f, 0.22f) : r.F(0.55f, 0.85f));

  // 1..3 accent colors from a color scheme around a random hue
  const int nAcc = r.I(1, 3);
  float hues[3];
  hues[0] = r.F(0.0f, 360.0f);
  switch (r.I(0, 4))
  {
  case 0: hues[1] = hues[0] + 180.0f; hues[2] = hues[0] + r.F(-40.0f, 40.0f); break;    // complementary
  case 1: hues[1] = hues[0] + 30.0f;  hues[2] = hues[0] - 30.0f; break;                  // analogous
  case 2: hues[1] = hues[0] + 120.0f; hues[2] = hues[0] + 240.0f; break;                 // triadic
  case 3: hues[1] = hues[0] + 150.0f; hues[2] = hues[0] + 210.0f; break;                 // split complementary
  default: hues[1] = r.F(0.0f, 360.0f); hues[2] = r.F(0.0f, 360.0f); break;
  }

  Rgb acc[3];
  for (int i = 0; i < 3; i++) acc[i] = Hsl(hues[i], r.F(0.55f, 0.95f), r.F(0.42f, 0.62f));
  for (int i = nAcc; i < 3; i++) { acc[i] = acc[i - 1]; hues[i] = hues[i - 1]; }

  // A lighter version of an accent, for text on dark keys
  auto accText = [&](int i) { return Hsl(hues[i], 0.9f, dark ? 0.68f : 0.40f); };

  // Neutral keys: tinted like the background (sometimes with an own hue)
  const float keyHue = r.P(0.75f) ? baseHue + r.F(-15.0f, 15.0f) : r.F(0.0f, 360.0f);
  const float keySat = r.F(0.02f, 0.22f);
  float numL;
  if (r.P(0.7f)) numL = dark ? bgL + r.F(0.05f, 0.2f) : Clamp01(bgL + r.F(-0.12f, 0.08f));
  else numL = dark ? r.F(0.80f, 0.95f) : r.F(0.08f, 0.2f);     // contrasting, like cream keys on a dark body
  const float fnL = r.P(0.5f) ? Clamp01(bgL + (dark ? r.F(-0.05f, 0.12f) : r.F(-0.15f, 0.05f)))
                              : Clamp01(numL + (r.P(0.5f) ? 1.0f : -1.0f) * r.F(0.05f, 0.14f));
  c[TC_NumButton] = Hsl(keyHue, keySat, numL);
  c[TC_FnButton] = Hsl(keyHue + r.F(-10.0f, 10.0f), keySat * r.F(0.5f, 1.5f), fnL);

  // Operator keys: a muted accent, like the function keys or like the digit keys
  const float opRoll = r.F(0.0f, 1.0f);
  const int opAcc = nAcc > 1 ? 1 : 0;
  if (opRoll < 0.45f) c[TC_OpButton] = MixColor(acc[opAcc], c[TC_NumButton], r.F(0.0f, 0.6f));
  else if (opRoll < 0.75f) c[TC_OpButton] = c[TC_FnButton];
  else c[TC_OpButton] = c[TC_NumButton];

  // Enter / undo, C / backspace and the selected mode key
  c[TC_Accent] = acc[0];
  c[TC_Danger] = nAcc > 1 ? acc[nAcc - 1] : (r.P(0.5f) ? Hsl(r.F(0.0f, 30.0f), r.F(0.6f, 0.9f), r.F(0.42f, 0.55f)) : acc[0]);
  c[TC_Toggle] = acc[r.I(0, nAcc - 1)];
  c[TC_SecondButton] = MixColor(c[TC_FnButton], acc[0], r.F(0.12f, 0.35f));

  // Display: glowing (LED / VFD) on dark glass, plain light text, or an LCD
  const float dispRoll = r.F(0.0f, 1.0f);
  if (dispRoll < 0.6f)
  {
    static const float kGlow[] = { 120.0f, 185.0f, 38.0f, 2.0f, 210.0f, 300.0f };
    const float h = r.P(0.3f) ? hues[0] : kGlow[r.I(0, 5)];
    c[TC_DisplayBg] = Hsl(r.P(0.6f) ? h : baseHue, r.F(0.15f, 0.6f), r.F(0.03f, 0.10f));
    c[TC_DisplayText] = Hsl(h, r.F(0.75f, 1.0f), r.F(0.52f, 0.68f));
  }
  else if (dispRoll < 0.85f)
  {
    c[TC_DisplayBg] = Hsl(baseHue, bgSat * r.F(0.5f, 1.5f), dark ? r.F(0.02f, 0.10f) : r.F(0.04f, 0.14f));
    c[TC_DisplayText] = Hsl(baseHue, r.F(0.0f, 0.25f), r.F(0.88f, 0.97f));
  }
  else
  {
    c[TC_DisplayBg] = Hsl(r.F(60.0f, 140.0f), r.F(0.08f, 0.3f), r.F(0.55f, 0.75f));
    c[TC_DisplayText] = Hsl(r.F(0.0f, 360.0f), r.F(0.0f, 0.3f), r.F(0.06f, 0.15f));
  }

  // The accent line: off, an accent color or a dark line
  const float lineRoll = r.F(0.0f, 1.0f);
  if (lineRoll < 0.35f) c[TC_AccentLine] = c[TC_Background];
  else if (lineRoll < 0.7f) c[TC_AccentLine] = MixColor(acc[r.I(0, nAcc - 1)], c[TC_Background], r.F(0.0f, 0.4f));
  else c[TC_AccentLine] = Hsl(baseHue, bgSat, dark ? r.F(0.0f, 0.05f) : r.F(0.3f, 0.6f));

  t.effects = r.I(0, 80);
  t.rounding = r.P(0.15f) ? r.I(0, 15) : r.I(25, 100);

  // Breaking the rules: a few colors go their own way
  if (wild)
  {
    const int breaks = r.I(1, 3);
    for (int b = 0; b < breaks; b++)
    {
      switch (r.I(0, 5))
      {
      case 0: // saturated digit keys
        c[TC_NumButton] = Hsl(r.F(0.0f, 360.0f), r.F(0.5f, 1.0f), r.F(0.3f, 0.7f));
        break;

      case 1: // the function keys take an accent color
        c[TC_FnButton] = Hsl(hues[r.I(0, 2)], r.F(0.4f, 0.9f), r.F(0.25f, 0.55f));
        c[TC_SecondButton] = MixColor(c[TC_FnButton], MakeRgb(255, 255, 255), 0.2f);
        break;

      case 2: // loud top background and line
        c[TC_TopBackground] = Hsl(r.F(0.0f, 360.0f), r.F(0.6f, 1.0f), r.F(0.35f, 0.6f));
        c[TC_AccentLine] = c[TC_TopBackground];
        break;

      case 3: // bright operator keys
        c[TC_OpButton] = Hsl(r.F(0.0f, 360.0f), 1.0f, r.F(0.45f, 0.6f));
        break;

      case 4: // black body and neon accents
        c[TC_Background] = c[TC_TopBackground] = MakeRgb(0, 0, 0);
        c[TC_NumButton] = c[TC_FnButton] = Hsl(baseHue, 0.2f, r.F(0.03f, 0.1f));
        c[TC_Accent] = Hsl(hues[0], 1.0f, 0.55f);
        c[TC_Toggle] = c[TC_Accent];
        break;

      default: // full effects
        t.effects = 100;
        t.rounding = 100;
        break;
      }
    }
  }

  // A display background close to the top background: both get the darker one, so the display
  // blends into the window (VFD style; on Android a dark one becomes black)
  {
    const Lch a = RgbToLch(c[TC_DisplayBg]), b = RgbToLch(c[TC_TopBackground]);
    const float da = a.C * std::cos(a.h) - b.C * std::cos(b.h), db = a.C * std::sin(a.h) - b.C * std::sin(b.h);
    if (std::sqrt((a.L - b.L) * (a.L - b.L) + da * da + db * db) < 0.03f)
    {
      const Rgb darker = a.L < b.L ? c[TC_DisplayBg] : c[TC_TopBackground];
      if (c[TC_AccentLine] == c[TC_TopBackground]) c[TC_AccentLine] = darker;
      c[TC_DisplayBg] = c[TC_TopBackground] = darker;
    }
  }

  // Texts last, so they read on whatever the keys turned out to be.
  // Some keys use an accent color as text when it reads well enough.
  c[TC_NumText] = TextFor(r, c[TC_NumButton], keyHue);
  c[TC_FnText] = r.P(0.2f) ? TextPrefer(r, c[TC_FnButton], accText(0), keyHue) : TextFor(r, c[TC_FnButton], keyHue);
  c[TC_OpText] = r.P(0.3f) ? TextPrefer(r, c[TC_OpButton], accText(opAcc), keyHue) : TextFor(r, c[TC_OpButton], keyHue);
  c[TC_AccentText] = TextFor(r, c[TC_Accent], hues[0]);
  c[TC_DangerText] = TextFor(r, c[TC_Danger], hues[0]);
  c[TC_DisplayWarning] = TextPrefer(r, c[TC_DisplayBg], c[TC_Danger], hues[0], 3.0f);   // readable on the display
  c[TC_ToggleText] = TextFor(r, c[TC_Toggle], hues[0]);
  c[TC_RadText] = TextPrefer(r, c[TC_FnButton], accText(r.I(0, nAcc - 1)), keyHue, 3.0f);
  if (c[TC_RadText] == c[TC_FnText]) c[TC_RadText] = TextPrefer(r, c[TC_FnButton], Hsl(hues[0], 1.0f, Luminance(c[TC_FnButton]) < 0.18f ? 0.7f : 0.3f), keyHue, 2.0f);
  if (Contrast(c[TC_DisplayBg], c[TC_DisplayText]) < 4.5f) c[TC_DisplayText] = TextFor(r, c[TC_DisplayBg], baseHue);
  c[TC_DisplayLabel] = MixColor(c[TC_DisplayText], c[TC_DisplayBg], r.F(0.2f, 0.4f));
  DeriveNewColors(t);
  return t;
}

// ---------------------------------------------------------------------------
// Minimal INI text. Keys are stored as "Section.Key".
// ---------------------------------------------------------------------------

namespace
{
  typedef std::map<std::wstring, std::wstring> IniMap;

  // Keys as "Section.Key"
  IniMap ParseIni(std::wstring text)
  {
    IniMap out;
    if (!text.empty() && text[0] == 0xFEFF) text.erase(0, 1);  // UTF-8 BOM (e.g. saved by an editor)

    std::wstring section;
    size_t pos = 0;
    while (pos < text.size())
    {
      size_t eol = text.find(L'\n', pos);
      if (eol == std::wstring::npos) eol = text.size();
      std::wstring line = text.substr(pos, eol - pos);
      pos = eol + 1;
      while (!line.empty() && (line.back() == L'\r' || line.back() == L' ')) line.pop_back();
      if (line.empty() || line[0] == L';' || line[0] == L'#') continue;

      if (line[0] == L'[')
      {
        size_t close = line.find(L']');
        section = line.substr(1, close == std::wstring::npos ? std::wstring::npos : close - 1);
        continue;
      }

      size_t eq = line.find(L'=');
      if (eq == std::wstring::npos) continue;
      out[section + L"." + line.substr(0, eq)] = line.substr(eq + 1);
    }

    return out;
  }

  // An ini value as an int, clamped; def if missing
  int GetInt(const IniMap& m, const wchar_t* key, int def, int lo, int hi);

  // A theme's keys in section 'sec' (effects, rounding, colors) over 't'; false if it has none of them
  bool ReadTheme(const IniMap& m, const std::wstring& sec, Theme& t);
  int GetInt(const IniMap& m, const wchar_t* key, int def, int lo, int hi)
  {
    auto it = m.find(key);
    if (it == m.end()) return def;

    int v = (int)wcstol(it->second.c_str(), nullptr, 10);
    return v < lo ? lo : (v > hi ? hi : v);
  }

  // An ini value as text; def if missing or empty
  std::wstring GetStr(const IniMap& m, const wchar_t* key, const std::wstring& def)
  {
    auto it = m.find(key);
    return (it == m.end() || it->second.empty()) ? def : it->second;
  }

  // Colors in the ini are "#RRGGBB"
  std::wstring ColorToStr(Rgb c)
  {
    wchar_t buf[16];
    swprintf(buf, 16, L"#%02X%02X%02X", RgbR(c), RgbG(c), RgbB(c));
    return buf;
  }

  bool StrToColor(const std::wstring& s, Rgb& c)
  {
    if (s.size() != 7 || s[0] != L'#') return false;

    wchar_t* end = nullptr;
    unsigned long v = wcstoul(s.c_str() + 1, &end, 16);
    if (*end) return false;

    c = MakeRgb((int)((v >> 16) & 255), (int)((v >> 8) & 255), (int)(v & 255));
    return true;
  }
}

void ApplyCalcSettings(const Settings& s, Calculator& calc)
{
  Calculator::Options o;
  o.precision = s.precision;
  o.rollAll = s.rollAll;
  o.roundSteps = s.roundSteps;
  calc.SetOptions(o);
}

// Settings, modes and the stack from ini text; missing keys keep their current values
void LoadSettingsText(const std::wstring& text, Settings& s, Calculator& calc)
{
  const IniMap m = ParseIni(text);

  s.displayFont = GetStr(m, L"Settings.DisplayFont", s.displayFont);
  s.buttonFont = GetStr(m, L"Settings.ButtonFont", s.buttonFont);
  s.displayFontPct = GetInt(m, L"Settings.DisplayFontPct", s.displayFontPct, 50, 200);
  s.buttonFontPct = GetInt(m, L"Settings.ButtonFontPct", s.buttonFontPct, 50, 200);
  s.stackDepth = GetInt(m, L"Settings.StackDepth", s.stackDepth, 1, 16);
  s.stackDepthWide = GetInt(m, L"Settings.StackDepthWide", s.stackDepthWide, 3, 16);
  s.precision = GetInt(m, L"Settings.Precision", s.precision, 3, 17);
  s.vecPrecision = GetInt(m, L"Settings.VecPrecision", s.vecPrecision, 3, 17);
  s.memoryGap = GetInt(m, L"Settings.MemoryGap", s.memoryGap, 0, 99);
  s.topmost = GetInt(m, L"Settings.Topmost", s.topmost, 0, 1) != 0;
  s.vecPage = GetInt(m, L"Settings.VectorPage", s.vecPage, 0, 1) != 0;
  s.showTooltips = GetInt(m, L"Settings.Tooltips", s.showTooltips, 0, 1) != 0;
  s.modKey = GetInt(m, L"Settings.SecondKey", s.modKey, 0, MK_Count - 1);
  s.showBF16 = GetInt(m, L"Settings.ShowBF16", s.showBF16, 0, 1) != 0;
  s.stickySecond = GetInt(m, L"Settings.Sticky2nd", s.stickySecond, 0, 1) != 0;
  s.rollAll = GetInt(m, L"Settings.RollWholeStack", s.rollAll, 0, 1) != 0;
  s.invertRoll = GetInt(m, L"Settings.InvertRoll", s.invertRoll, 0, 1) != 0;
  s.hoverEffects = GetInt(m, L"Settings.HoverEffects", s.hoverEffects, 0, 1) != 0;
  s.changeCue = GetInt(m, L"Settings.ChangeCue", s.changeCue, 0, 1) != 0;
  s.roundSteps = GetInt(m, L"Settings.RoundSteps", s.roundSteps, 0, 1) != 0;
  s.rowScale = GetInt(m, L"Settings.RowScale", s.rowScale, 50, 100);
  s.window.left = GetInt(m, L"Settings.WindowX", 0, -100000, 100000);
  s.window.top = GetInt(m, L"Settings.WindowY", 0, -100000, 100000);
  s.window.right = s.window.left + GetInt(m, L"Settings.WindowW", 0, 0, 100000);
  s.window.bottom = s.window.top + GetInt(m, L"Settings.WindowH", 0, 0, 100000);
  s.displayOnly = GetInt(m, L"Settings.DisplayOnly", s.displayOnly, 0, 1) != 0;
  s.layoutLandscape = GetInt(m, L"Settings.LayoutLandscape", s.layoutLandscape, 0, 1) != 0;
  s.layoutFull = GetInt(m, L"Settings.LayoutPortraitFull", s.layoutFull, 0, 1) != 0;
  s.layoutHalf = GetInt(m, L"Settings.LayoutPortraitHalf", s.layoutHalf, 0, 1) != 0;
  s.layoutDisplay = GetInt(m, L"Settings.LayoutDisplayOnly", s.layoutDisplay, 0, 1) != 0;
  if (!s.layoutLandscape && !s.layoutFull && !s.layoutHalf) s.layoutFull = true;
  s.fullWindow.right = GetInt(m, L"Settings.FullWindowW", 0, 0, 100000);
  s.fullWindow.bottom = GetInt(m, L"Settings.FullWindowH", 0, 0, 100000);

  s.windowsTheme = GetInt(m, L"Theme.Windows", s.windowsTheme, 0, 1) != 0;
  ReadTheme(m, L"Theme", s.theme);
  s.hasCustomTheme = m.count(L"CustomTheme.Background") > 0;
  if (s.hasCustomTheme) { s.customTheme = s.theme; ReadTheme(m, L"CustomTheme", s.customTheme); }

  Calculator::Modes modes;
  modes.degrees = GetInt(m, L"State.Degrees", 1, 0, 1) != 0;
  const int base = GetInt(m, L"State.Base", 10, 1, 16);
  modes.base = (base == 16 || base == 2 || base == Calculator::kIntBase) ? base : 10;
  modes.fmode = (FloatMode)GetInt(m, L"State.FloatMode", 0, 0, (int)FloatMode::F64);
  calc.SetModes(modes);
  ApplyCalcSettings(s, calc);

  int count = GetInt(m, L"Stack.Count", 0, 0, 10000000);
  std::vector<Value> stack;
  for (int i = 0; i < count; i++)
  {
    auto it = m.find(L"Stack." + std::to_wstring(i));
    Value v;
    if (it != m.end() && Calculator::Deserialize(it->second, v)) stack.push_back(v);
  }

  calc.SetStack(std::move(stack));

  // Memory: "name value" (the value as in [Stack])
  count = GetInt(m, L"Memory.Count", 0, 0, 100000);
  std::vector<Calculator::Variable> vars;
  for (int i = 0; i < count; i++)
  {
    auto it = m.find(L"Memory." + std::to_wstring(i));
    if (it == m.end()) continue;

    const size_t sp = it->second.find(L' ');
    Calculator::Variable var;
    if (sp == std::wstring::npos || sp == 0 || sp > Calculator::kMaxNameLen) continue;
    var.name = it->second.substr(0, sp);
    if (Calculator::Deserialize(it->second.substr(sp + 1), var.v)) vars.push_back(var);
  }

  calc.SetVariables(std::move(vars));
}

namespace
{
  bool ReadTheme(const IniMap& m, const std::wstring& sec, Theme& t)
  {
    bool any = false;
    auto key = [&](const wchar_t* k) { const std::wstring s = sec + L'.' + k; any |= m.count(s) > 0; return s; };
    t.effects = GetInt(m, key(L"Effects").c_str(), t.effects, 0, 100);
    t.rounding = GetInt(m, key(L"Rounding").c_str(), t.rounding, 0, 150);
    t.accentDisplay = GetInt(m, key(L"AccentDisplay").c_str(), t.accentDisplay, 0, 1) != 0;
    for (int i = 0; i < TC_Count; i++)
    {
      auto it = m.find(key(kThemeColorKeys[i]));
      if (it != m.end()) StrToColor(it->second, t.c[i]);
      else if (i == TC_TopBackground || i == TC_AccentLine) t.c[i] = t.c[TC_Background];  // older ini files
      else if (i == TC_DisplayWarning) t.c[i] = t.c[TC_Danger];
      else if (i >= TC_SecondText) DeriveNewColors(t, i);    // (only i and later: each is read in turn)
    }

    // Older ini files: as in the preset the theme is, else on unless the display and the top are one color
    const int titleBar = GetInt(m, key(L"TitleBarColor").c_str(), -1, 0, 1);
    if (titleBar >= 0) t.titleBarColor = titleBar != 0;
    else
    {
      t.titleBarColor = t.c[TC_DisplayBg] != t.c[TC_TopBackground];
      int n;
      const ThemePreset* presets = GetThemePresets(&n);
      for (int i = 0; i < n; i++)
        if (!std::memcmp(presets[i].theme.c, t.c, sizeof(t.c)) && presets[i].theme.effects == t.effects && presets[i].theme.rounding == t.rounding)
          t.titleBarColor = presets[i].theme.titleBarColor;
    }

    return any;
  }
}

int ParseThemeText(const std::wstring& textIn, const Theme& base, Theme& t)
{
  // Lines may come indented (copied from a message); with no "[Section]" line they are the theme's keys
  std::wstring text;
  bool sections = false;
  size_t pos = 0;
  while (pos <= textIn.size())
  {
    size_t eol = textIn.find(L'\n', pos);
    if (eol == std::wstring::npos) eol = textIn.size();
    std::wstring line = textIn.substr(pos, eol - pos);
    pos = eol + 1;
    while (!line.empty() && (line[0] == L' ' || line[0] == L'\t')) line.erase(0, 1);
    if (!line.empty() && line[0] == L'[') sections = true;
    text += line + L'\n';
  }

  if (!sections) text = L"[Theme]\n" + text;
  const IniMap m = ParseIni(text);
  if (GetInt(m, L"Theme.Windows", 0, 0, 1)) return 2;

  t = base;
  return ReadTheme(m, L"Theme", t) ? 1 : 0;
}

// ... and back to ini text
std::wstring SaveSettingsText(const Settings& s, const Calculator& calc)
{
  std::wstring t;
  auto kv = [&](const wchar_t* k, const std::wstring& v) { t += k; t += L'='; t += v; t += L"\r\n"; };
  auto ki = [&](const wchar_t* k, int v) { kv(k, std::to_wstring(v)); };

  t += L"; cgCalc settings and saved stack\r\n[Settings]\r\n";
  kv(L"DisplayFont", s.displayFont);
  kv(L"ButtonFont", s.buttonFont);
  ki(L"DisplayFontPct", s.displayFontPct);
  ki(L"ButtonFontPct", s.buttonFontPct);
  ki(L"StackDepth", s.stackDepth);
  ki(L"StackDepthWide", s.stackDepthWide);
  ki(L"Precision", s.precision);
  ki(L"VecPrecision", s.vecPrecision);
  ki(L"MemoryGap", s.memoryGap);
  ki(L"Topmost", s.topmost);
  ki(L"VectorPage", s.vecPage);
  ki(L"Tooltips", s.showTooltips);
  ki(L"SecondKey", s.modKey);
  ki(L"ShowBF16", s.showBF16);
  ki(L"Sticky2nd", s.stickySecond);
  ki(L"RollWholeStack", s.rollAll);
  ki(L"InvertRoll", s.invertRoll);
  ki(L"HoverEffects", s.hoverEffects);
  ki(L"ChangeCue", s.changeCue);
  ki(L"RoundSteps", s.roundSteps);
  ki(L"RowScale", s.rowScale);
  ki(L"WindowX", s.window.left);
  ki(L"WindowY", s.window.top);
  ki(L"WindowW", s.window.right - s.window.left);
  ki(L"WindowH", s.window.bottom - s.window.top);
  ki(L"DisplayOnly", s.displayOnly);
  ki(L"LayoutLandscape", s.layoutLandscape);
  ki(L"LayoutPortraitFull", s.layoutFull);
  ki(L"LayoutPortraitHalf", s.layoutHalf);
  ki(L"LayoutDisplayOnly", s.layoutDisplay);
  ki(L"FullWindowW", s.fullWindow.right - s.fullWindow.left);
  ki(L"FullWindowH", s.fullWindow.bottom - s.fullWindow.top);

  t += L"\r\n[Theme]\r\n";
  ki(L"Windows", s.windowsTheme);
  ki(L"Effects", s.theme.effects);
  ki(L"Rounding", s.theme.rounding);
  ki(L"AccentDisplay", s.theme.accentDisplay);
  ki(L"TitleBarColor", s.theme.titleBarColor);
  for (int i = 0; i < TC_Count; i++) kv(kThemeColorKeys[i], ColorToStr(s.theme.c[i]));

  if (s.hasCustomTheme)
  {
    t += L"\r\n[CustomTheme]\r\n";
    ki(L"Effects", s.customTheme.effects);
    ki(L"Rounding", s.customTheme.rounding);
    ki(L"AccentDisplay", s.customTheme.accentDisplay);
    ki(L"TitleBarColor", s.customTheme.titleBarColor);
    for (int i = 0; i < TC_Count; i++) kv(kThemeColorKeys[i], ColorToStr(s.customTheme.c[i]));
  }

  t += L"\r\n[State]\r\n";
  ki(L"Degrees", calc.Degrees());
  ki(L"Base", calc.Base());
  ki(L"FloatMode", (int)calc.GetFloatMode());

  // A number still being typed is saved as if Enter had been pressed
  std::vector<Value> stack = calc.GetState().stack;
  Value entry;
  if (calc.HasEntry() && calc.ParseEntry(entry))
  {
    for (int i = 0; i < entry.n; i++) entry.v[i] = calc.Quantize(entry.v[i]);
    stack.push_back(entry);
  }

  t += L"\r\n[Stack]\r\n";
  ki(L"Count", (int)stack.size());
  for (size_t i = 0; i < stack.size(); i++) kv(std::to_wstring(i).c_str(), Calculator::Serialize(stack[i]));

  const auto& vars = calc.Variables();
  if (!vars.empty())
  {
    t += L"\r\n[Memory]\r\n";
    ki(L"Count", (int)vars.size());
    for (size_t i = 0; i < vars.size(); i++) kv(std::to_wstring(i).c_str(), vars[i].name + L' ' + Calculator::Serialize(vars[i].v));
  }

  return t;
}
