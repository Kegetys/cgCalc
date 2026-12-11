#include "../../../src/Calc.h"
#include <cstdio>

using Value = Calculator::Value;
using FloatMode = Calculator::FloatMode;
static Value S(double x) { return Value::Scalar(x); }
static void Show(const char* n, Calculator& c, const Value& v)
{
  std::wstring t = c.FormatForClipboard(v);
  std::vector<Value> back = c.ParseText(t);
  bool same = back.size() == 1 && back[0].n == v.n;
  for (int i = 0; same && i < v.n; i++) same = back[0].v[i] == v.v[i];
  printf("%-20s %-40ls roundtrip=%s\n", n, t.c_str(), same ? "ok" : "FAIL");
}

int main()
{
  Calculator c;
  Value v3; v3.n = 3; v3.v[0] = 1.5; v3.v[1] = -2; v3.v[2] = 0.1;
  Show("dec scalar", c, S(3.25));
  Show("dec vec3", c, v3);
  c.SetBase(16); Show("hex 255", c, S(255)); Show("hex -2", c, S(-2));
  Value vi; vi.n = 2; vi.v[0] = 10; vi.v[1] = 4096; Show("hex vec2", c, vi);
  c.SetBase(2); Show("bin 5", c, S(5)); Show("bin -1", c, S(-1)); Show("bin vec2", c, vi);
  c.SetBase(Calculator::kIntBase); Show("int -7", c, S(-7));
  c.SetBase(2); c.SetFloatMode(FloatMode::F16); Show("bin f16 1.5", c, S(1.5)); c.SetFloatMode(FloatMode::Off);

  // copied stack: several lines
  c.SetBase(10);
  std::vector<Value> st = c.ParseText(L"1.5\r\n(1, 2, 3)\r\n7\r\n");
  printf("multiline paste: %zu items:", st.size()); for (auto& v : st) printf(" [n=%d %g]", v.n, v.v[0]); printf("\n");
  c.SetBase(16); st = c.ParseText(L"0xFF\r\n0x10\r\n"); printf("hex lines: %zu items: %g %g\n", st.size(), st[0].v[0], st[1].v[0]);
  st = c.ParseText(L"0b101"); printf("hex mode '0b101' -> %zu items: %g (0xB101 = 45313)\n", st.size(), st[0].v[0]);
  c.SetBase(10); st = c.ParseText(L"0b101"); printf("dec mode '0b101' -> %zu items: %g\n", st.size(), st[0].v[0]);
  st = c.ParseText(L"1, 2, 3"); printf("dec '1, 2, 3' -> %zu items n=%d\n", st.size(), st[0].n);
}
