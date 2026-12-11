#include "../../../src/Calc.h"
#include <cstdio>

using Value = Calculator::Value;
static void P(const char* what, Calculator& c)
{
  std::wstring e = c.GetState().entry; e.insert(c.CursorPos(), L"|");
  printf("%-28s [%ls]  stack=%zu\n", what, e.c_str(), c.GetState().stack.size());
}

static void T(Calculator& c, const wchar_t* s) { for (; *s; s++) c.TypeChar(*s); }
int main()
{
  Calculator c;
  T(c, L"1234"); P("type 1234", c);
  c.MoveCursor(-1); c.MoveCursor(-1); P("left x2", c);
  T(c, L"9"); P("type 9", c);
  c.Backspace(); P("backspace", c);
  c.DeleteRight(); P("del", c);
  c.TypeChar(L'.'); P("type .", c);
  c.TypeChar(L'.'); P("type . again (rejected)", c);
  c.ChangeSign(); P("+/-", c);
  c.CursorHome(); P("home", c);
  c.TypeChar(L'5'); P("type 5 before '-' (rejected)", c);
  c.ChangeSign(); P("+/- at home", c);
  c.TypeChar(L'.'); P("type . at start", c);
  c.CursorEnd(); P("end", c);
  c.Eex(); T(c, L"12"); P("EE 12", c);
  c.MoveCursor(-1); c.ChangeSign(); P("left, +/- (exponent)", c);
  c.CursorHome(); c.MoveCursor(1); c.ChangeSign(); P("home,right,+/- (mantissa)", c);
  c.Enter(); P("enter", c); printf("  X = %g\n", c.GetState().stack.back().v[0]);

  // vector entry
  Value v; v.n = 3; v.v[0] = 1; v.v[1] = 22; v.v[2] = 3;
  c.PushValues({ v }); c.EditX(L""); P("edit vec3", c);
  c.MoveCursor(-1); P("left", c); c.MoveCursor(-1); P("left (skip sep)", c);
  c.Backspace(); P("backspace", c);
  c.Backspace(); P("backspace at sep (step over)", c);
  c.DeleteRight(); P("del at sep (step over)", c);
  T(c, L"7"); P("type 7", c);
  c.Enter(); auto& x = c.GetState().stack.back(); printf("  X = (%g, %g, %g) n=%d\n", x.v[0], x.v[1], x.v[2], x.n);

  // delete everything from the middle
  T(c, L"12"); c.CursorHome(); c.DeleteRight(); c.DeleteRight(); P("12, home, del del", c);
  printf("  canUndo=%d HasEntry=%d\n", c.CanUndo(), c.HasEntry());

  // hex insert
  c.SetBase(16); T(c, L"AB"); c.MoveCursor(-1); T(c, L"C"); P("hex AB, left, C", c);
}
