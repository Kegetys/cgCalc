#include "../../../src/Calc.h"
#include <cstdio>

using Value = Calculator::Value;
using Op = Calculator::Op;
using FloatMode = Calculator::FloatMode;
static Value S(double x) { return Value::Scalar(x); }
static void P(const char* name, Calculator& c)
{
  printf("%-34s", name);
  if (c.GetState().stack.empty()) printf(" (empty)");
  else printf(" X=%ls | copy %ls", c.Format(c.GetState().stack.back()).c_str(), c.FormatForCopy(c.GetState().stack.back()).c_str());
  printf("  [%ls]\n", c.Message().c_str());
}

static void Type(Calculator& c, const wchar_t* t) { for (; *t; t++) if (*t == L'-') c.ChangeSign(); else c.TypeChar(*t); }
static Calculator Mk(FloatMode fm = FloatMode::Off) { Calculator c; Calculator::Modes m; m.base = Calculator::kIntBase; m.fmode = fm; c.SetModes(m); return c; }
int main()
{
  { auto c = Mk(); Type(c, L"7"); c.Enter(); Type(c, L"2"); c.Execute(Op::Div); P("7 / 2", c); }
  { auto c = Mk(); Type(c, L"5-"); c.Enter(); P("typed -5", c); }
  { auto c = Mk(); Type(c, L"1234567"); c.Enter(); P("1234567 grouped", c); }
  { auto c = Mk(); Type(c, L"9223372036854775807"); c.Enter(); Type(c, L"1"); c.Execute(Op::Add); P("MAX+1", c); }
  { auto c = Mk(); Type(c, L"18446744073709551615"); c.Enter(); P("2^64-1 typed (-1)", c); }
  { auto c = Mk(); Type(c, L"18446744073709551616"); c.Enter(); P("2^64 typed (invalid)", c); }
  { auto c = Mk(); Type(c, L"123456789012345678"); c.Enter(); P("> 2^53 (lost)", c); }
  { auto c = Mk(); Type(c, L"255"); c.Enter(); Type(c, L"15"); c.Execute(Op::And); P("255 AND 15", c); }
  { auto c = Mk(); c.PushValues({ S(3.7) }); P("3.7 shown in int", c); }
  { auto c = Mk(FloatMode::F32); c.PushValues({ S(1.0) }); P("f32 1.0 bits", c); }
  { auto c = Mk(FloatMode::F32); Type(c, L"1065353216"); c.Enter(); c.SetBase(10); P("type f32 bits 1065353216 -> dec", c); }
  { auto c = Mk(FloatMode::F32); Type(c, L"4294967296"); c.Enter(); P("f32 bits too wide (invalid)", c); }
  { auto c = Mk(FloatMode::F32); Type(c, L"12345678901"); printf("f32 digit cap: entry %ls\n", c.GetState().entry.c_str()); }
  { auto c = Mk(); c.PushValues(c.ParseText(L"-42")); P("paste -42", c); }
  { auto c = Mk(); c.TypeChar(L'.'); c.TypeChar(L'A'); printf("dot/A rejected: entry '%ls'\n", c.GetState().entry.c_str()); }
  { auto c = Mk(); Type(c, L"7-"); c.Enter(); Type(c, L"2"); c.Execute(Op::Div); P("-7 / 2 (rem -1)", c); }
  { auto c = Mk(); Type(c, L"8"); c.Enter(); Type(c, L"2"); c.Execute(Op::Div); P("8 / 2 (no rem)", c); }
  { Calculator c; c.SetBase(16); Type(c, L"FF"); c.Enter(); Type(c, L"10"); c.Execute(Op::Div); P("hex FF / 10 (rem F)", c); }
  { auto c = Mk(); c.PushValues({ S(7) }); c.PushValues({ S(2) }); c.PushValues({ S(9) }); c.Execute(Op::Vec2); Type(c, L"4"); c.Execute(Op::Div); P("(2,9)/4 vec rem", c); }
  { auto c = Mk(); Type(c, L"9223372036854775807"); c.Enter(); Type(c, L"2"); c.Execute(Op::Mul); P("overflow keeps priority", c); }
  { Calculator c; c.PushValues({ S(7) }); c.PushValues({ S(2) }); c.Execute(Op::Div); P("dec 7/2 no rem", c); }
  { Calculator c; c.SetBase(16); c.TypeChar(L'F'); c.TypeChar(L'F'); c.Enter(); c.SetBase(2); P("hex FF in bin", c); }
}
