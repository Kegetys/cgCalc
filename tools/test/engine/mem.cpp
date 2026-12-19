// Memory: "=name" in the entry stores (with a number) or recalls (without)
#include "../../../src/Calc.h"
#include <cstdio>

using Value = Calculator::Value;
using Op = Calculator::Op;
using FloatMode = Calculator::FloatMode;

static void Dump(const char* n, Calculator& c)
{
  printf("%-34s stack", n);
  for (auto& v : c.GetState().stack) { printf(" "); for (int i = 0; i < v.n; i++) printf("%s%g", i ? "," : "", v.v[i]); }
  printf("  entry '%ls'  mem", c.GetState().entry.c_str());
  for (auto& m : c.Variables()) { printf(" %ls=", m.name.c_str()); for (int i = 0; i < m.v.n; i++) printf("%s%g", i ? "," : "", m.v.v[i]); }
  printf("  [%ls]%s\n", c.Message().c_str(), c.CanUndo() ? "" : " (no undo)");
}

static void Type(Calculator& c, const wchar_t* s)
{
  for (; *s; s++)
  {
    if (*s == L'\n') c.Enter();
    else if (*s == L'\b') c.Backspace();
    else if (c.InName() || *s == L'=') c.TypeNameChar(*s);
    else c.TypeChar(*s);
  }
}

int main()
{
  Calculator c;
  Type(c, L"7\n");                         Dump("7 enter", c);
  Type(c, L"1.5=Width");                   Dump("1.5=Width (typing)", c);
  Type(c, L"\n");                          Dump("enter: stored, stack unchanged", c);
  c.Undo();                                Dump("undo (memory stays)", c);
  c.Redo();
  Type(c, L"=width\n");                    Dump("=width enter: recalled", c);
  c.Undo();                                Dump("undo: recall gone", c);
  Type(c, L"=nope\n");                     Dump("=nope: no variable, entry kept", c);
  c.CancelEntry();                         Dump("esc", c);
  Type(c, L"2=a");  c.CancelEntry();       Dump("2=a esc: name goes, 2 stays", c);
  c.CancelEntry();
  Type(c, L"3=ab\b\b\b");                  Dump("3=ab + 3 backspaces", c);
  c.CancelEntry();
  Type(c, L"=1x");                         Dump("=1x: no digit first", c);
  c.CancelEntry();
  Type(c, L"12");  c.MoveCursor(-1);  Type(c, L"=");   Dump("'=' in the middle: nothing", c);
  c.CancelEntry();

  // X moved in for editing, then stored: it stays on the stack
  c.EditX(L"7");                           Dump("edit X (7)", c);
  Type(c, L"=seven\n");                    Dump("=seven: stored, 7 back", c);
  Type(c, L"8=WIDTH\n");                   Dump("8=WIDTH replaces width, newest last", c);

  // An operation in the middle of a name: the name is dropped, the number goes in
  Type(c, L"4=q");  c.Execute(Op::Add);    Dump("4=q then +", c);

  // Float mode: stored rounded, recalled rounded to the current mode
  c.SetFloatMode(FloatMode::F16);
  Type(c, L"0.1=tenth\n");                 Dump("f16 0.1=tenth", c);
  c.SetFloatMode(FloatMode::Off);
  c.RecallVariable((size_t)c.FindVariable(L"TENTH"));    Dump("off: recall TENTH", c);

  c.DeleteVariable(0);                     Dump("delete the oldest", c);
  printf("parse entry with name: ");
  Type(c, L"9=z"); Value v; const bool ok = c.ParseEntry(v); printf("%d %g\n", ok, v.v[0]);
}
