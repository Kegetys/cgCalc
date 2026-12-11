// Undo history trimmed at clears: it lasts for the calculations after the last two clears
#include "../../../src/Calc.h"
#include <cstdio>

using Value = Calculator::Value;
using Op = Calculator::Op;
static Value S(double x) { return Value::Scalar(x); }
static void Dump(const char* n, Calculator& c)
{
  printf("%-40s undo %2zu  redo %2zu  stack", n, c.CanUndo() ? (size_t)1 : 0, c.RedoCount());
  for (auto& v : c.GetState().stack) for (int i = 0; i < v.n; i++) printf(" %g", v.v[i]);
  printf("\n");
}
static int UndoAll(Calculator& c) { int n = 0; while (c.CanUndo()) { c.Undo(); n++; } return n; }
static void Calc(Calculator& c, double a, double b) { c.PushValues({S(a)}); c.PushValues({S(b)}); c.Execute(Op::Add); }

int main()
{
  // A: 1+2, clear, B: 10+20, clear, C: 100+200, clear, D: 5+6
  Calculator c;
  Calc(c, 1, 2);       c.Execute(Op::Clear);
  Calc(c, 10, 20);     c.Execute(Op::Clear);
  Calc(c, 100, 200);   Dump("A clr B clr C (no trim yet)", c);
  { Calculator d = c; printf("  undo all: %d steps\n", UndoAll(d)); Dump("  oldest state (empty, start)", d); }
  c.Execute(Op::Clear);
  c.Execute(Op::Clear);                                  // empty stack: doesn't count
  c.Execute(Op::Clear);
  Calc(c, 5, 6);       Dump("... clr clr clr D (A forgotten)", c);
  { Calculator d = c; printf("  undo all: %d steps\n", UndoAll(d)); Dump("  oldest state (empty after 1st clr)", d); Dump("  ", d);
    d.Redo(); Dump("  redo: B starts", d); }
  c.Execute(Op::Clear);
  { Calculator d = c; printf("  undo all: %d steps\n", UndoAll(d)); Dump("  after 4th clr, oldest (after 2nd)", d);
    while (d.CanRedo()) d.Redo(); Dump("  redo all", d); }

  // Clear with only an entry typed counts (the entry is pushed first)
  Calculator e;
  e.TypeChar(L'7'); e.Execute(Op::Clear);
  e.TypeChar(L'8'); e.Execute(Op::Clear);
  e.TypeChar(L'9'); e.Execute(Op::Clear);
  printf("entries 7 clr 8 clr 9 clr: undo all %d steps\n", UndoAll(e)); Dump("  oldest (after clr of 7)", e);
}
