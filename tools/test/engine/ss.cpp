// smoothstep: Z = edge0, Y = edge1, X = x
#include "../../../src/Calc.h"
#include <cstdio>
#include <initializer_list>
using Value = Calculator::Value;
using Op = Calculator::Op;

static void Run(const char* n, std::initializer_list<Value> vals, Calculator::FloatMode fm = Calculator::FloatMode::Off)
{
  Calculator c;
  c.SetFloatMode(fm);
  for (const Value& v : vals) c.PushValues({ v });
  const bool ok = c.Execute(Op::Smoothstep);
  const Value& r = c.GetState().stack.back();
  printf("%-28s ok %d  n %d  %.9g %.9g %.9g  '%ls'\n", n, ok, r.n, r.v[0], r.v[1], r.v[2], c.Message().c_str());
}

int main()
{
  Run("0 1 0.5", { Value::Scalar(0), Value::Scalar(1), Value::Scalar(0.5) });
  Run("0 1 0.25", { Value::Scalar(0), Value::Scalar(1), Value::Scalar(0.25) });
  Run("0 1 -1 (clamped)", { Value::Scalar(0), Value::Scalar(1), Value::Scalar(-1) });
  Run("0 1 2 (clamped)", { Value::Scalar(0), Value::Scalar(1), Value::Scalar(2) });
  Run("1 0 0.25 (reversed)", { Value::Scalar(1), Value::Scalar(0), Value::Scalar(0.25) });
  Value v; v.n = 3; v.v[0] = 0; v.v[1] = 0.5; v.v[2] = 1;
  Run("0 1 (0,.5,1)", { Value::Scalar(0), Value::Scalar(1), v });
  Run("2 2 1 (equal edges)", { Value::Scalar(2), Value::Scalar(2), Value::Scalar(1) });
  Run("0 1 0.3 f16", { Value::Scalar(0), Value::Scalar(1), Value::Scalar(0.3) }, Calculator::FloatMode::F16);
}
