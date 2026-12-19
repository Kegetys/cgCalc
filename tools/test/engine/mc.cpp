// Memory clear (reset / "Clear memory") taken back by undo, until something is stored
#include "../../../src/Calc.h"
#include <cstdio>

using Value = Calculator::Value;
using Op = Calculator::Op;

static void Type(Calculator& c, const wchar_t* s)
{
  for (; *s; s++)
    if (*s == L'\n') c.Enter();
    else if (*s == L'=' || c.InName()) c.TypeNameChar(*s);
    else c.TypeChar(*s);
}

static void Show(const char* n, Calculator& c)
{
  printf("%-40s mem:", n);
  for (auto& v : c.Variables()) printf(" %ls=%g", v.name.c_str(), v.v.v[0]);
  printf("   stack %zu  '%ls'\n", c.GetState().stack.size(), c.Message().c_str());
}

int main()
{
  Calculator c;
  Type(c, L"1=a\n2=b\n7\n");
  Show("a=1 b=2, 7 on the stack", c);
  c.Execute(Op::Clear); c.ClearVariables();
  Show("reset (clear + memory)", c);
  Type(c, L"=a\n"); Show("=a while cleared", c);
  c.Undo(); Show("undo", c);
  c.Redo(); Show("redo: cleared again", c);
  c.Undo(); Show("undo again", c);
  c.Undo(); Show("undo once more (before 7)", c);
  c.Redo(); c.Redo(); Show("redo twice", c);

  Calculator d;
  Type(d, L"1=a\n2=b\n");
  d.Execute(Op::Clear); d.ClearVariables();
  Type(d, L"5=c\n"); Show("cleared, then c=5 stored", d);
  d.Undo(); Show("undo: a, b stay gone", d);
  d.Redo(); Show("redo", d);

  Calculator e;
  Type(e, L"1=a\n");
  e.ClearVariables(true); Show("Clear memory (own undo step)", e);
  e.Execute(Op::Clear); e.ClearVariables(); Show("then a reset (already empty)", e);
  e.Undo(); e.Undo(); Show("undo twice", e);

  Calculator f;
  Type(f, L"1=a\n");
  f.Execute(Op::Clear); f.ClearVariables();
  f.DeleteVariable(0); Show("cleared, delete (nothing to delete)", f);
  f.Undo(); Show("undo: a back", f);
  f.DeleteVariable(0); Show("delete a", f);
}
