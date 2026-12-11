// Float modes: "no change" note when the result rounds back to an argument
#include "../../../src/Calc.h"
#include <cstdio>

using Value = Calculator::Value;
using Op = Calculator::Op;
using FloatMode = Calculator::FloatMode;
static Value S(double x) { return Value::Scalar(x); }
static Value V(double a, double b) { Value v; v.n = 2; v.v[0] = a; v.v[1] = b; return v; }

static void Run(const char* name, FloatMode m, std::vector<Value> vals, Op op)
{
  Calculator c;
  c.SetFloatMode(m);
  c.PushValues(vals);
  c.Execute(op);
  const Value& r = c.GetState().stack.back();
  printf("%-28s ->", name);
  for (int i = 0; i < r.n; i++) printf(" %g", r.v[i]);
  printf("  [%ls]\n", c.Message().c_str());
}

int main()
{
  Run("f16 2048 + 1", FloatMode::F16, {S(2048), S(1)}, Op::Add);
  Run("f16 1 + 2048", FloatMode::F16, {S(1), S(2048)}, Op::Add);
  Run("f16 2048 + 0", FloatMode::F16, {S(2048), S(0)}, Op::Add);
  Run("f16 2048 + 2", FloatMode::F16, {S(2048), S(2)}, Op::Add);
  Run("f16 2048 - 1", FloatMode::F16, {S(2048), S(1)}, Op::Sub);
  Run("f32 1e8 + 1", FloatMode::F32, {S(1e8), S(1)}, Op::Add);
  Run("f16 1 max 2", FloatMode::F16, {S(1), S(2)}, Op::Max);
  Run("f16 y=3 sqrt 9 (unary, no)", FloatMode::F16, {S(3), S(9)}, Op::Sqrt);
  Run("f16 vec2 + small", FloatMode::F16, {V(2048, 4096), S(1)}, Op::Add);
  Run("off 2048 + 1", FloatMode::Off, {S(2048), S(1)}, Op::Add);
  Run("f16 70000 (overflow note)", FloatMode::F16, {S(60000), S(10000)}, Op::Add);
}
