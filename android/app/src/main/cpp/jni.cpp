// JNI bridge between the Kotlin front end (com.cgcalc.Native) and the shared UI model.
// Everything runs on the UI thread. Structured data (keypad rows, display) goes to Kotlin as one
// string with separator characters, parsed there: simpler than building Java objects here.
#include <jni.h>
#include <cstdarg>
#include <string>
#include <vector>
#include <cstring>
#include "model/UiModel.h"
#include "version.h"

using KeyMods = UiModel::KeyMods;
using KeyPress = UiModel::KeyPress;
using DisplayLine = UiModel::DisplayLine;
using DisplayState = UiModel::DisplayState;

namespace
{
  const wchar_t kGroup = 0x1D, kRecord = 0x1E, kField = 0x1F;

  JNIEnv* g_env = nullptr;       // of the current call (all calls come from the UI thread)
  jobject g_host = nullptr;      // global ref to the Kotlin Host
  bool g_dark = true;
  UiModel g_model;

  // wchar_t is 32 bits here: convert to / from UTF-16
  jstring ToJ(JNIEnv* env, const std::wstring& s)
  {
    std::u16string u;
    u.reserve(s.size());
    for (wchar_t c : s)
    {
      uint32_t cp = (uint32_t)c;
      if (cp >= 0x10000)
      {
        cp -= 0x10000;
        u.push_back((char16_t)(0xD800 + (cp >> 10)));
        u.push_back((char16_t)(0xDC00 + (cp & 0x3FF)));
      }
      else u.push_back((char16_t)cp);
    }

    return env->NewString((const jchar*)u.data(), (jsize)u.size());
  }

  // Java string (UTF-16) to wstring (UTF-32 on Android: surrogate pairs joined)
  std::wstring FromJ(JNIEnv* env, jstring js)
  {
    std::wstring r;
    if (!js) return r;

    const jsize n = env->GetStringLength(js);
    const jchar* p = env->GetStringChars(js, nullptr);
    for (jsize i = 0; i < n; i++)
    {
      uint32_t c = p[i];
      if (c >= 0xD800 && c < 0xDC00 && i + 1 < n && p[i + 1] >= 0xDC00 && p[i + 1] < 0xE000)
      {
        c = 0x10000 + ((c - 0xD800) << 10) + (p[i + 1] - 0xDC00);
        i++;
      }

      r.push_back((wchar_t)c);
    }

    env->ReleaseStringChars(js, p);
    return r;
  }

  // Calls a void method of the Kotlin Host (on the JNI thread of the current call)
  void CallHost(const char* name, const char* sig, ...)
  {
    if (!g_env || !g_host) return;

    jclass cls = g_env->GetObjectClass(g_host);
    jmethodID m = g_env->GetMethodID(cls, name, sig);
    va_list args;
    va_start(args, sig);
    g_env->CallVoidMethodV(g_host, m, args);
    va_end(args);
    g_env->DeleteLocalRef(cls);
  }

  class AndroidHost : public UiHost
  {
  public:
    void Redraw() override { CallHost("redraw", "()V"); }
    void ScheduleSave() override { CallHost("scheduleSave", "()V"); }
    void StartTimer(UiModel::Timer, unsigned ms) override { CallHost("startHoldTimer", "(I)V", (jint)ms); }
    void StopTimer(UiModel::Timer) override { CallHost("stopHoldTimer", "()V"); }
    void Flash(int cmd) override { CallHost("flash", "(I)V", (jint)cmd); }
    void OpenSettings() override { CallHost("openSettings", "()V"); }
    void ShowHelp() override { CallHost("showHelp", "()V"); }
    void SetClipboardText(const std::wstring& s) override
    {
      if (!g_env || !g_host) return;

      jstring js = ToJ(g_env, s);
      CallHost("setClipboard", "(Ljava/lang/String;)V", js);
      g_env->DeleteLocalRef(js);
    }

    bool GetClipboardText(std::wstring& s) override
    {
      if (!g_env || !g_host) return false;

      jclass cls = g_env->GetObjectClass(g_host);
      jmethodID m = g_env->GetMethodID(cls, "getClipboard", "()Ljava/lang/String;");
      jstring js = (jstring)g_env->CallObjectMethod(g_host, m);
      g_env->DeleteLocalRef(cls);
      if (!js) return false;

      s = FromJ(g_env, js);
      g_env->DeleteLocalRef(js);
      return true;
    }
  };

  AndroidHost g_androidHost;

  // Sets g_env for the host callbacks during one call from Kotlin
  struct Call
  {
    JNIEnv* prev;
    explicit Call(JNIEnv* env) : prev(g_env) { g_env = env; }
    ~Call() { g_env = prev; }
  };

  void Add(std::wstring& s, const std::wstring& v) { s += v; s += kField; }
  void Add(std::wstring& s, long long v) { s += std::to_wstring(v); s += kField; }
  void AddF(std::wstring& s, float v) { s += std::to_wstring(v); s += kField; }

  // 0x00BBGGRR -> Android ARGB
  jint Argb(Rgb c) { return (jint)(0xFF000000u | (RgbR(c) << 16) | (RgbG(c) << 8) | RgbB(c)); }
}

// The "Windows" theme preset follows the system's light / dark mode
bool SystemDarkMode() { return g_dark; }

#define FN(name) JNIEXPORT JNICALL Java_com_cgcalc_Native_##name

extern "C" {

// Start: the Kotlin host, the ini text (empty on the first start) and the system dark mode
void FN(init)(JNIEnv* env, jobject, jobject host, jstring iniText, jboolean dark)
{
  Call c(env);
  if (g_host) env->DeleteGlobalRef(g_host);
  g_host = env->NewGlobalRef(host);
  g_dark = dark;
  RefreshWindowsTheme();
  g_model.SetHost(&g_androidHost);
  const std::wstring text = FromJ(env, iniText);
  if (!text.empty()) LoadSettingsText(text, g_model.set, g_model.calc);
  else g_model.set.ChooseFirstTheme();    // first start: by the system's light / dark mode
}

// System dark mode changed (the Windows-style theme follows it)
void FN(setDark)(JNIEnv*, jobject, jboolean dark)
{
  g_dark = dark;
  RefreshWindowsTheme();
}

// The system theme from Material You colors: TC_Count colors (ARGB), then effects, rounding;
// null: the Windows-style grays. accent: the hue for accentDisplay themes (cgCalc VFD), 0 = none.
void FN(setSystemColors)(JNIEnv* env, jobject, jintArray colors, jint accent)
{
  if (accent != 0) SetSystemAccent(MakeRgb((accent >> 16) & 255, (accent >> 8) & 255, accent & 255), true);
  else SetSystemAccent(0, false);
  if (!colors || env->GetArrayLength(colors) < TC_Count + 2) { SetSystemTheme(nullptr); return; }

  jint v[TC_Count + 2];
  env->GetIntArrayRegion(colors, 0, TC_Count + 2, v);
  Theme t;
  for (int i = 0; i < TC_Count; i++) t.c[i] = MakeRgb((v[i] >> 16) & 255, (v[i] >> 8) & 255, v[i] & 255);
  t.effects = v[TC_Count];
  t.rounding = v[TC_Count + 1];
  SetSystemTheme(&t);
}

// Everything as ini text (Kotlin writes the file)
jstring FN(saveText)(JNIEnv* env, jobject)
{
  return ToJ(env, SaveSettingsText(g_model.set, g_model.calc));
}

// Keypad rows: rows separated by GS, keys by RS, fields by US:
// label, cmd, style, weight, active, shifted, cmd2, label2, enabled, enabled2
jstring FN(rows)(JNIEnv* env, jobject)
{
  std::vector<std::vector<KeyDef>> rows;
  g_model.BuildRows(rows);
  std::wstring s;
  for (size_t r = 0; r < rows.size(); r++)
  {
    if (r) s += kGroup;
    for (size_t i = 0; i < rows[r].size(); i++)
    {
      const KeyDef& k = rows[r][i];
      if (i) s += kRecord;
      Add(s, k.label);
      Add(s, k.cmd);
      Add(s, k.style);
      AddF(s, k.weight);
      Add(s, k.active ? 1 : 0);
      Add(s, k.shifted ? 1 : 0);
      Add(s, k.cmd2);
      Add(s, k.label2 ? std::wstring(k.label2) : std::wstring());
      Add(s, g_model.CmdEnabled(k.cmd) ? 1 : 0);
      Add(s, k.cmd2 && g_model.CmdEnabled(k.cmd2) ? 1 : 0);
    }
  }

  return ToJ(env, s);
}

// Display: a header record (modes, hlStart, hlLen, status, statusIsError, cursorPos, cueValues,
// cueModes, redrawAfterMs, shifted, degrees, stack size, depth, levels, stackRows, memory count,
// memoryOnly ('m' held: no stack lines, levels 0), memoryGap), then
// one record per line (label, text, isEntry, inexact, exact, shortText, bitsVectorN), X first, then one
// record per memory line (name, then its texts with fewer and fewer digits), oldest first. extraLines:
// lines past the depth (for scrolling the stack); levels: the lines there are to show (stack + entry).
jstring FN(display)(JNIEnv* env, jobject, jlong nowMs, jint extraLines)
{
  const DisplayState d = g_model.GetDisplay((unsigned long long)nowMs, (int)extraLines);
  if (!d.lines.empty() && !d.lines[0].isEntry) g_model.SetShownX(d.lines[0].text);
  std::wstring s;
  Add(s, d.modes);
  Add(s, (long long)d.modesHlStart);
  Add(s, (long long)d.modesHlLen);
  Add(s, d.status);
  Add(s, d.statusIsError ? 1 : 0);
  Add(s, (long long)d.cursorPos);
  Add(s, d.cueValues ? 1 : 0);
  Add(s, d.cueModes ? 1 : 0);
  Add(s, d.redrawAfterMs);
  Add(s, g_model.Shifted() ? 1 : 0);
  Add(s, g_model.calc.Degrees() ? 1 : 0);
  Add(s, (long long)g_model.ShownStack().size());
  Add(s, (long long)g_model.set.ActiveDepth());
  Add(s, d.memoryOnly ? 0LL : (long long)(g_model.calc.GetState().stack.size() + (g_model.calc.HasEntry() ? 1 : 0)));
  Add(s, (long long)d.stackRows);
  Add(s, (long long)d.memory.size());
  Add(s, d.memoryOnly ? 1 : 0);
  Add(s, (long long)d.memoryGap);
  for (const DisplayLine& l : d.lines)
  {
    s += kRecord;
    Add(s, l.label);
    Add(s, l.text);
    Add(s, l.isEntry ? 1 : 0);
    Add(s, l.inexact ? 1 : 0);
    Add(s, l.exact);
    Add(s, l.shortText);
    Add(s, l.bitsVectorN);
  }

  for (const UiModel::MemoryLine& m : d.memory)
  {
    s += kRecord;
    Add(s, m.name);
    for (const std::wstring& t : m.texts) Add(s, t);
  }

  return ToJ(env, s);
}

// Theme colors (TC_Count, ARGB), then rounding, effects, plainDangerKeys, stackDepth, rowScale,
// buttonFontPct, displayFontPct
jintArray FN(theme)(JNIEnv* env, jobject)
{
  const Theme& t = ActiveTheme(g_model.set);
  std::vector<jint> v;
  for (int i = 0; i < TC_Count; i++) v.push_back(Argb(t.c[i]));

  // VFD style (a dark display with the same color around it): pure black there instead, for OLED
  // screens (Android only; the desktop keeps the theme's color)
  const Rgb d = t.c[TC_DisplayBg];
  if (d == t.c[TC_TopBackground] && RgbR(d) * 299 + RgbG(d) * 587 + RgbB(d) * 114 < 64 * 1000)
    v[TC_DisplayBg] = v[TC_TopBackground] = (jint)0xFF000000;

  v.push_back(t.rounding);
  v.push_back(t.effects);
  v.push_back(t.plainDangerKeys ? 1 : 0);
  v.push_back(g_model.set.stackDepth);
  v.push_back(g_model.set.rowScale);
  v.push_back(g_model.set.buttonFontPct);
  v.push_back(g_model.set.displayFontPct);
  jintArray a = env->NewIntArray((jsize)v.size());
  env->SetIntArrayRegion(a, 0, (jsize)v.size(), v.data());
  return a;
}

jint FN(base)(JNIEnv*, jobject) { return g_model.calc.Base(); }

jstring FN(describe)(JNIEnv* env, jobject, jint cmd) { return ToJ(env, g_model.Describe(cmd)); }

void FN(doCommand)(JNIEnv* env, jobject, jint cmd) { Call c(env); g_model.DoCommand(cmd); }
void FN(pressKey)(JNIEnv* env, jobject, jint cmd) { Call c(env); g_model.PressKey(cmd); }
void FN(secondOffAfterClick)(JNIEnv* env, jobject) { Call c(env); g_model.SecondOffAfterClick(); }
void FN(pressEnded)(JNIEnv* env, jobject) { Call c(env); g_model.PressEnded(); }

// True when the hold did something (arguments kept, modes reset): the front end gives a second pulse
jboolean FN(holdTimer)(JNIEnv* env, jobject, jboolean down, jboolean onKey)
{
  Call c(env);
  const std::wstring before = SaveSettingsText(g_model.set, g_model.calc);
  g_model.OnHoldTimer(down, onKey);
  return SaveSettingsText(g_model.set, g_model.calc) != before;
}

static KeyMods Mods(jboolean shift, jboolean ctrl, jboolean alt)
{
  KeyMods m;
  m.shift = shift;
  m.ctrl = ctrl;
  m.alt = alt;
  return m;
}

// Results: 0 = not handled, 1 = handled, 2 = swallow (KeyResult)
jint FN(keyDown)(JNIEnv* env, jobject, jint key, jboolean shift, jboolean ctrl, jboolean alt, jint id, jboolean repeat)
{
  Call c(env);
  return (jint)g_model.OnKeyDown(key, Mods(shift, ctrl, alt), KeyPress{ (unsigned)id, (bool)repeat });
}

// Hardware keyboard: same results as keyDown
jint FN(keyUp)(JNIEnv* env, jobject, jint key, jint id)
{
  Call c(env);
  return (jint)g_model.OnKeyUp(key, KeyPress{ (unsigned)id, false });
}

jint FN(onChar)(JNIEnv* env, jobject, jint ch, jboolean shift, jboolean ctrl, jboolean alt, jint id, jboolean repeat)
{
  Call c(env);
  return (jint)g_model.OnChar((wchar_t)ch, Mods(shift, ctrl, alt), KeyPress{ (unsigned)id, (bool)repeat });
}

void FN(focusLost)(JNIEnv* env, jobject) { Call c(env); g_model.OnFocusLost(); }

void FN(copyLevel)(JNIEnv* env, jobject, jint level) { Call c(env); g_model.CopyLevel(level); }
void FN(copyStack)(JNIEnv* env, jobject) { Call c(env); g_model.CopyStack(); }
void FN(paste)(JNIEnv* env, jobject) { Call c(env); g_model.Paste(); }
void FN(flipStack)(JNIEnv* env, jobject) { Call c(env); g_model.DoCommand(OPC(Flip)); }
void FN(recallMemory)(JNIEnv* env, jobject, jint i) { Call c(env); g_model.RecallMemory((size_t)i); }
void FN(deleteMemory)(JNIEnv* env, jobject, jint i) { Call c(env); g_model.DeleteMemory((size_t)i); }
void FN(clearMemory)(JNIEnv* env, jobject) { Call c(env); g_model.ClearMemory(); }
void FN(storeRegister)(JNIEnv* env, jobject, jstring name) { Call c(env); g_model.StoreRegister(FromJ(env, name)); }
void FN(recallRegister)(JNIEnv* env, jobject, jstring name) { Call c(env); g_model.RecallRegister(FromJ(env, name)); }
jboolean FN(canUndo)(JNIEnv*, jobject) { return g_model.calc.CanUndo(); }
jboolean FN(canRedo)(JNIEnv*, jobject) { return g_model.calc.CanRedo(); }

// Commands the Kotlin side needs: x⇄y, LASTx
jintArray FN(opCmds)(JNIEnv* env, jobject)
{
  const jint v[] = { OPC(Swap), OPC(LastX), OPC(RollDown), OPC(RollUp), OPC(Pi), OPC(Div), OPC(Mul), OPC(Sub), OPC(Add) };
  const jsize n = (jsize)(sizeof(v) / sizeof(v[0]));
  jintArray a = env->NewIntArray(n);
  env->SetIntArrayRegion(a, 0, n, v);
  return a;
}

// The page toggles: 1 = 2nd, 2 = vec page
jint FN(pageState)(JNIEnv*, jobject) { return g_model.PageState(); }

jstring FN(version)(JNIEnv* env, jobject) { return ToJ(env, CGCALC_VERSION_NUM_W); }
jstring FN(byline)(JNIEnv* env, jobject) { return ToJ(env, CGCALC_BYLINE_W); }

// --- Theme settings ---

// Preset names separated by US
jstring FN(presetNames)(JNIEnv* env, jobject)
{
  int count;
  const ThemePreset* p = GetThemePresets(&count);
  std::wstring s;
  for (int i = 0; i < count; i++) { if (i) s += kField; s += p[i].name; }
  return ToJ(env, s);
}

static bool SameTheme(const Theme& a, const Theme& b)
{
  return a.effects == b.effects && a.rounding == b.rounding && !memcmp(a.c, b.c, sizeof(a.c));
}

// The preset the theme is now (-1: the system theme, -2: a theme of its own, -3: the pasted custom theme)
jint FN(currentPreset)(JNIEnv*, jobject)
{
  const Settings& s = g_model.set;
  if (s.windowsTheme) return -1;
  if (s.hasCustomTheme && SameTheme(s.theme, s.customTheme)) return -3;

  int count;
  const ThemePreset* p = GetThemePresets(&count);
  for (int i = 0; i < count; i++)
    if (p[i].theme.effects == s.theme.effects && p[i].theme.rounding == s.theme.rounding &&
        !memcmp(p[i].theme.c, s.theme.c, sizeof(s.theme.c))) return i;
  return -2;
}

// i >= 0: a preset; -1: the system theme (follows light / dark); -3: the pasted custom theme
void FN(applyPreset)(JNIEnv* env, jobject, jint i)
{
  Call c(env);
  int count;
  const ThemePreset* p = GetThemePresets(&count);
  if (i == -3) { if (g_model.set.hasCustomTheme) { g_model.set.windowsTheme = false; g_model.set.theme = g_model.set.customTheme; } }
  else if (i < 0) { RefreshWindowsTheme(); g_model.set.windowsTheme = true; }
  else if (i < count) { g_model.set.windowsTheme = false; g_model.set.theme = p[i].theme; }
  g_androidHost.ScheduleSave();
}

// Calculator settings of the shared ini: precision, vecPrecision, stickySecond, rollAll,
// invertRoll, roundSteps, changeCue, showBF16 (flags 0 / 1), memoryGap
jintArray FN(calcSettings)(JNIEnv* env, jobject)
{
  const Settings& s = g_model.set;
  const jint v[] = { s.precision, s.vecPrecision, s.stickySecond, s.rollAll, s.invertRoll, s.roundSteps,
                     s.changeCue, s.showBF16, s.memoryGap };
  jintArray a = env->NewIntArray(9);
  env->SetIntArrayRegion(a, 0, 9, v);
  return a;
}

// Calculator settings from the settings screen, in the order calcSettings() gives them
void FN(setCalcSettings)(JNIEnv* env, jobject, jintArray values)
{
  Call c(env);
  if (env->GetArrayLength(values) < 9) return;

  jint v[9];
  env->GetIntArrayRegion(values, 0, 9, v);
  Settings& s = g_model.set;
  s.precision = std::max(3, std::min(17, (int)v[0]));
  s.vecPrecision = std::max(3, std::min(17, (int)v[1]));
  s.stickySecond = v[2] != 0;
  s.rollAll = v[3] != 0;
  s.invertRoll = v[4] != 0;
  s.roundSteps = v[5] != 0;
  s.changeCue = v[6] != 0;
  s.showBF16 = v[7] != 0;
  s.memoryGap = std::max(0, std::min(99, (int)v[8]));
  ApplyCalcSettings(s, g_model.calc);
  g_androidHost.ScheduleSave();
}

// Effects and rounding of the own theme (the system theme has fixed ones)
void FN(setEffects)(JNIEnv* env, jobject, jint effects, jint rounding)
{
  Call c(env);
  Settings& s = g_model.set;
  const bool custom = !s.windowsTheme && s.hasCustomTheme && SameTheme(s.theme, s.customTheme);
  s.theme.effects = effects;
  s.theme.rounding = rounding;
  if (custom) s.customTheme = s.theme;      // (the custom theme keeps its own effects and rounding)
  g_androidHost.ScheduleSave();
}

// A theme pasted from a desktop ini ([Theme] section): applied and kept as the custom theme.
// 0: no theme in the text, 1: done, 2: it was the system theme (that is chosen instead)
jint FN(pasteTheme)(JNIEnv* env, jobject, jstring text)
{
  Call c(env);
  Settings& s = g_model.set;
  Theme t;
  const int r = ParseThemeText(FromJ(env, text), s.theme, t);
  if (r == 1) { s.customTheme = t; s.hasCustomTheme = true; s.theme = t; s.windowsTheme = false; }
  else if (r == 2) { RefreshWindowsTheme(); s.windowsTheme = true; }
  if (r) g_androidHost.ScheduleSave();
  return r;
}

jboolean FN(hasCustomTheme)(JNIEnv*, jobject) { return g_model.set.hasCustomTheme; }

// Visible stack lines (the drag handle under the display)
// The stack lines of the layout in use (portrait and landscape have their own)
jint FN(stackDepth)(JNIEnv*, jobject) { return g_model.set.ActiveDepth(); }
void FN(setStackDepth)(JNIEnv*, jobject, jint depth) { g_model.set.ActiveDepth() = depth; }

// The landscape layout is in use (its own stack depth); true if that changed
jboolean FN(setWide)(JNIEnv*, jobject, jboolean wide)
{
  if (g_model.set.wideActive == (bool)wide) return false;

  g_model.set.wideActive = wide;
  return true;
}

// Font sizes, % (display: 148 is the default)
void FN(setFontPct)(JNIEnv* env, jobject, jint buttonPct, jint displayPct)
{
  Call c(env);
  g_model.set.buttonFontPct = buttonPct;
  g_model.set.displayFontPct = displayPct;
  g_androidHost.ScheduleSave();
}

// For the backspace key repeat: typing (digits go) or not (stack lines go)
jboolean FN(hasEntry)(JNIEnv*, jobject) { return g_model.calc.HasEntry(); }
jint FN(stackSize)(JNIEnv*, jobject) { return (jint)g_model.ShownStack().size(); }

// Height of the rows above the digit keys, 50..100 % of a digit row
void FN(setRowScale)(JNIEnv* env, jobject, jint pct)
{
  Call c(env);
  g_model.set.rowScale = pct;
  g_androidHost.ScheduleSave();
}

}
