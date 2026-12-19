// Vector typed in parentheses: "(1, 2, 3)" from the keyboard
#include "../../../src/Calc.h"
#include <cstdio>

static void Show(const char* n, Calculator& c)
{
  printf("%-34s entry '%ls' cursor %zu  stack %zu\n", n, c.GetState().entry.c_str(), c.CursorPos(), c.GetState().stack.size());
}

static void Type(Calculator& c, const wchar_t* s)
{
  for (; *s; s++)
    if (*s == L'(' || *s == L')' || ((*s == L',' || *s == L'-') && !c.GetState().entry.empty() && c.GetState().entry[0] == L'('))
      c.TypeVectorChar(*s);
    else c.TypeChar(*s);
}

int main()
{
  Calculator c;
  Type(c, L"(1,2,3"); Show("typed (1,2,3", c);
  for (int i = 0; i < 7; i++) c.MoveCursor(-1);
  Show("cursor far left (stops after '(')", c);
  c.Backspace(); Show("backspace there: '(' kept", c);
  c.MoveCursor(1); c.Backspace(); Show("backspace after 1", c);
  Type(c, L"5"); Show("typed 5", c);
  c.MoveCursor(1); c.MoveCursor(1); c.MoveCursor(1); c.MoveCursor(1); c.MoveCursor(1);
  for (int i = 0; i < 9; i++) c.Backspace();
  Show("backspaced all from the end", c);
  c.Backspace(); Show("one more", c);

  Calculator d;
  Type(d, L"12"); for (int i = 0; i < 2; i++) d.MoveCursor(-1);
  Type(d, L"("); Show("'(' in front of 12", d);
  Type(d, L"x"); d.MoveCursor(1); d.MoveCursor(1); Type(d, L",3)"); Show("then ,3)", d);
  d.Enter(); printf("pushed: n=%d %g %g\n", d.GetState().stack.back().n, d.GetState().stack.back().v[0], d.GetState().stack.back().v[1]);
}
