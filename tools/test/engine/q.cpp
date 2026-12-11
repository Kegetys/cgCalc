#include "../../../src/Calc.h"
#include <cstdio>

using Value = Calculator::Value;
using Op = Calculator::Op;
using FloatMode = Calculator::FloatMode;
static Value S(double x) { return Value::Scalar(x); }
static void Dump(const char* n, Calculator& c)
{
  printf("%-34s", n);
  for (auto& v : c.GetState().stack) for (int i = 0; i < v.n; i++) printf(" %.10g", v.v[i]);
  printf("  [%ls]\n", c.Message().c_str());
}

int main()
{
  Calculator c;
  c.PushValues({S(1.1), S(2.2), S(3.3)});
  c.SetFloatMode(FloatMode::F16);                 Dump("1.1 2.2 3.3 -> f16", c);
  c.Execute(Op::Add);                             Dump("+ (f16)", c);
  c.Execute(Op::Sqrt);                            Dump("sqrt", c);
  c.Undo();                                       Dump("undo", c);
  c.Undo();                                       Dump("undo", c);
  c.Redo();                                       Dump("redo", c);
  c.Redo();                                       Dump("redo", c);
  c.Execute(Op::Vec2); c.PushValues({S(1)}); c.Execute(Op::Vec3); c.Execute(Op::Normalize); Dump("vec3 normalize", c);
  c.Execute(Op::Split);                           Dump("split", c);
  c.Execute(Op::RollUp);                          Dump("rollup", c);
  c.Execute(Op::Pi);                              Dump("pi", c);
  Calculator d; d.PushValues({S(1.1)}); d.Execute(Op::Sqrt); d.SetFloatMode(FloatMode::F8); d.Execute(Op::LastX); Dump("lastx after f8 (1.1 -> f8)", d);
  d.Execute(Op::Add); d.Execute(Op::Mod);         Dump("+ then mod (error)", d);
  d.Undo(); d.Undo(); d.Undo();                   Dump("undo x3", d);
  while (d.CanUndo()) d.Undo();                   Dump("undo all", d);
  while (d.CanRedo()) d.Redo();                   Dump("redo all", d);
}
