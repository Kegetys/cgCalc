// Memory names beyond ASCII: which characters a name takes, and comparing them without case
#include "../../../src/Calc.h"
#include <cstdio>
#include <clocale>
#include <cwctype>

static void Type(Calculator& c, const wchar_t* s)
{
  for (; *s; s++)
  {
    if (*s == L'\n') c.Enter();
    else if (c.InName() || *s == L'=') c.TypeNameChar(*s);
    else c.TypeChar(*s);
  }
}

// Store under 'stored', look up 'asked': found or not (expected in 'want')
static int Same(const wchar_t* stored, const wchar_t* asked, bool want)
{
  Calculator c;
  std::wstring s = L"5="; s += stored; s += L"\n";
  Type(c, s.c_str());
  const bool found = c.FindVariable(asked) >= 0;
  printf("%-4s store U+%04X..  ask U+%04X..  %s\n", found == want ? "ok" : "FAIL",
         (unsigned)stored[0], (unsigned)asked[0], found ? "same" : "different");
  return found == want ? 0 : 1;
}

static int NameChar(wchar_t ch, bool want)
{
  const bool r = Calculator::IsNameChar(ch);
  printf("%-4s U+%04X %s\n", r == want ? "ok" : "FAIL", (unsigned)ch, r ? "name char" : "not a name char");
  return r == want ? 0 : 1;
}

int main()
{
  // As the apps: the system's LC_CTYPE (in the "C" locale towlower knows only ASCII)
  if (!setlocale(LC_CTYPE, "") || !iswalpha(0xE4)) setlocale(LC_CTYPE, "C.UTF-8");
  int fails = 0;
  fails += Same(L"Width", L"wIDTH", true);
  fails += Same(L"\u00C4iti", L"\u00E4ITI", true);          // Äiti / äITI
  fails += Same(L"\u00D8l", L"\u00F8L", true);              // Øl / øL
  fails += Same(L"\u0141\u00F3d\u017A", L"\u0142\u00D3D\u0179", true);   // Łódź / łÓDŹ
  fails += Same(L"\u0178", L"\u00FF", true);                // Ÿ / ÿ
  fails += Same(L"\u03A3\u03B1", L"\u03C3\u0391", true);    // Σα / σΑ
  fails += Same(L"\u0386", L"\u03AC", true);                // Ά / ά
  fails += Same(L"\u0416\u0451", L"\u0436\u0401", true);    // Жё / жЁ
  fails += Same(L"\u0490", L"\u0491", true);                // Ґ / ґ
  fails += Same(L"\u00E4", L"a", false);                    // ä is not a
  fails += Same(L"\u0131", L"I", false);                    // dotless ı is not I

  fails += NameChar(L'_', true);
  fails += NameChar(L'\u00E4', true);
  fails += NameChar(L'\u00D7', false);   // ×
  fails += NameChar(L'\u03C9', true);    // ω
  fails += NameChar(L'\u0387', false);   // ·
  fails += NameChar(L'\u044F', true);    // я
  fails += NameChar(L'\u0483', false);   // combining titlo
  fails += NameChar(L'\u4E2D', true);    // 中 (by iswalpha: may depend on the C library)
  fails += NameChar((wchar_t)0xD83D, false);   // a surrogate (half of an emoji on Windows)
  fails += NameChar(L'+', false);
  fails += NameChar(L' ', false);

  // A digit can't start a name, but can follow
  Calculator c;
  Type(c, L"1=9x2\n");
  printf("%-4s 1=9x2 stored as '%ls'\n", c.FindVariable(L"x2") >= 0 ? "ok" : "FAIL",
         c.Variables().empty() ? L"" : c.Variables()[0].name.c_str());

  printf("%d failed\n", fails);
  return fails;
}
