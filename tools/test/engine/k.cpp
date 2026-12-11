#include "../../../src/Calc.h"
#include <cstdio>

using Value = Calculator::Value;
using Op = Calculator::Op;
static Value S(double x) { return Value::Scalar(x); }
static void Dump(const char* n, Calculator& c, bool kept)
{
  printf("%-30s kept=%d stack:", n, kept);
  for (auto& v : c.GetState().stack) printf(" %ls", c.Format(v).c_str());
  printf("\n");
}

static Calculator C(std::initializer_list<double> v) { Calculator c; for (double x : v) c.PushValues({S(x)}); return c; }
int main()
{
  { auto c = C({5, 9}); c.Execute(Op::Sqrt); bool k = c.KeepArguments(); Dump("5 9 sqrt", c, k); c.Undo(); Dump("  undo", c, k); }
  { auto c = C({1}); c.Execute(Op::Sqrt); bool k = c.KeepArguments(); Dump("1 sqrt (result = arg)", c, k); }
  { auto c = C({7, 3, 4}); c.Execute(Op::Add); bool k = c.KeepArguments(); Dump("7 3 4 +", c, k); c.Undo(); Dump("  undo", c, k); }
  { auto c = C({3, 4}); c.Execute(Op::Vec2); c.Execute(Op::Normalize); bool k = c.KeepArguments(); Dump("(3,4) normalize", c, k); }
  { auto c = C({9, 1, 2, 3}); c.Execute(Op::Vec3); bool k = c.KeepArguments(); Dump("9 1 2 3 vec3", c, k); }
  { auto c = C({1, 2}); c.Execute(Op::Vec2); c.PushValues({S(3)}); c.Execute(Op::Vec3); bool k = c.KeepArguments(); Dump("(1,2) 3 vec3", c, k); }
  { auto c = C({1, 2, 3}); c.Execute(Op::Vec3); c.Execute(Op::Split); bool k = c.KeepArguments(); Dump("(1,2,3) split", c, k); }
  { auto c = C({0, 10, 0.25}); c.Execute(Op::Lerp); bool k = c.KeepArguments(); Dump("lerp 0 10 .25", c, k); }
  { auto c = C({3, 4}); c.Execute(Op::Swap); bool k = c.KeepArguments(); Dump("swap (no)", c, k); }
  { auto c = C({3}); c.Execute(Op::Dup); bool k = c.KeepArguments(); Dump("dup (no)", c, k); }
  { auto c = C({3}); c.Execute(Op::Pi); bool k = c.KeepArguments(); Dump("pi (no)", c, k); }
  { auto c = C({3}); c.Execute(Op::Add); bool k = c.KeepArguments(); Dump("3 + error (no)", c, k); }
  { auto c = C({6}); c.TypeChar(L'4'); c.Execute(Op::Mul); bool k = c.KeepArguments(); Dump("6 [4] x", c, k); }
  { auto c = C({2, 3}); c.Execute(Op::Mul); bool k1 = c.KeepArguments(); bool k2 = c.KeepArguments(); Dump("2 3 x keep twice", c, k1 && !k2); }
}
