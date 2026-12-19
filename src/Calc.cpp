// cgCalc - RPN calculator engine
#include "Calc.h"
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cwchar>
#include <cwctype>
#include <algorithm>
#include <cstring>
#ifdef _MSC_VER
#include <intrin.h>
#endif

using Value = Calculator::Value;
using Op = Calculator::Op;
using FloatMode = Calculator::FloatMode;

// a * b wrapped to 64 bits; true when the exact product does not fit
static bool MulOverflow(int64_t a, int64_t b, int64_t& r)
{
#if defined(_MSC_VER) && defined(_M_X64)
  int64_t hi;
  r = _mul128(a, b, &hi);
  return hi != (r >> 63);
#elif defined(_MSC_VER)
  // (no _mul128 on other MSVC targets, e.g. ARM64) The wrapped product divided back gives b
  // only if nothing was lost: the error would be a multiple of 2^64, more than |a|
  r = (int64_t)((uint64_t)a * (uint64_t)b);
  if (a == -1) return b == INT64_MIN;     // (INT64_MIN / -1 itself would overflow)
  return a != 0 && r / a != b;
#else
  return __builtin_mul_overflow(a, b, &r);
#endif
}

// Number of set bits. (Not __popcnt64: it needs the POPCNT instruction, which old x64 CPUs
// lack, and it doesn't exist on ARM64.)
static int PopCount64(uint64_t u)
{
#if defined(__GNUC__) || defined(__clang__)
  return __builtin_popcountll(u);
#else
  u = u - ((u >> 1) & 0x5555555555555555ull);
  u = (u & 0x3333333333333333ull) + ((u >> 2) & 0x3333333333333333ull);
  u = (u + (u >> 4)) & 0x0F0F0F0F0F0F0F0Full;
  return (int)((u * 0x0101010101010101ull) >> 56);
#endif
}

static const wchar_t* const kDomainError = L"domain error";
static const wchar_t* const kIntLost = L"> 53 bits: low bits lost";
static const wchar_t* const kIntOverflow = L"64-bit overflow (wrapped)";

static const double kPi = 3.14159265358979323846;

// ---------------------------------------------------------------------------
// Entry editing
// ---------------------------------------------------------------------------

// "-1234567" -> "-1 234 567" (when grouped)
static std::wstring GroupDigits(const std::wstring& s, bool grouped)
{
  if (!grouped) return s;

  std::wstring r;
  const size_t start = (!s.empty() && s[0] == L'-') ? 1 : 0;
  for (size_t i = 0; i < s.size(); i++)
  {
    if (i > start && (s.size() - i) % 3 == 0) r += L' ';
    r += s[i];
  }

  return r;
}

// Value of a hex / decimal digit character, -1 if it isn't one
static int DigitValue(wchar_t c)
{
  if (c >= L'0' && c <= L'9') return c - L'0';
  if (c >= L'a' && c <= L'f') return c - L'a' + 10;
  if (c >= L'A' && c <= L'F') return c - L'A' + 10;
  return -1;
}

// The entry holds a scalar ("1.5e3") or, when editing a vector, its components
// separated by ", " ("1, 2.5, -3"). A vector typed from the keyboard is in parentheses
// ("(1, 2.5, -3)", the ')' optional). Typing always edits the last component.

// Where the last vector component of the entry starts
static size_t LastComponentStart(const std::wstring& e)
{
  size_t c = e.rfind(L',');
  return c == std::wstring::npos ? (!e.empty() && e[0] == L'(' ? 1 : 0) : c + 2;
}

// The component of the entry that position pos is in: [start, end) (without the parentheses)
static void ComponentAt(const std::wstring& e, size_t pos, size_t& start, size_t& end)
{
  const size_t sep = pos == 0 ? std::wstring::npos : e.rfind(L',', pos - 1);
  start = sep == std::wstring::npos ? (!e.empty() && e[0] == L'(' ? 1 : 0) : std::min(sep + 2, e.size());
  end = std::min(e.find(L',', pos), e.size());
  if (end == e.size() && end > start && e.back() == L')') end--;
  if (end < start) end = start;
}

// The entry is a vector typed in parentheses
static bool IsParenVector(const std::wstring& e) { return !e.empty() && e[0] == L'('; }

// A typed digit or '.' at the cursor; false (nothing changes) if it can't go there
bool Calculator::TypeChar(wchar_t c)
{
  std::wstring& e = _st.entry;
  if (e.empty()) _st.cursorFromEnd = 0;
  if (InName()) return false;

  // Typing goes in at the cursor, in the component it is in (not outside the parentheses)
  const size_t pos = CursorPos();
  if (IsParenVector(e) && (pos == 0 || (e.back() == L')' && pos == e.size()))) return false;
  size_t cs, ce;
  ComponentAt(e, pos, cs, ce);
  const std::wstring comp = e.substr(cs, ce - cs);
  const size_t p = pos - cs;
  size_t ePos = (_base == 10) ? comp.find(L'e') : std::wstring::npos;
  const bool inExponent = ePos != std::wstring::npos && p > ePos;

  // Nothing goes in front of a sign
  if (p < comp.size() && comp[p] == L'-') return false;

  if (c == L'.')
  {
    if (_base != 10 || inExponent || comp.find(L'.') != std::wstring::npos)
      return false;
  }
  else
  {
    int d = DigitValue(c);
    if (d < 0 || d >= Radix()) return false;

    if (inExponent)
    {
      // Limit exponent to 3 digits
      size_t digits = 0;
      for (size_t i = ePos + 1; i < comp.size(); i++) if (iswdigit(comp[i])) digits++;
      if (digits >= 3) return false;
    }

    c = (wchar_t)towupper(c);
    if (_base != 10)
    {
      // No more digits than the word (64 bits, or the float format's width) holds
      const int bits = FloatBits();
      size_t maxDigits = _base == 16 ? (bits + 3) / 4 : _base == 2 ? bits : (bits * 30103 + 99999) / 100000;
      size_t digits = comp.size() - ((!comp.empty() && comp[0] == L'-') ? 1 : 0);
      if (digits >= maxDigits) return false;
    }
  }

  if (e.size() >= 300) return false;

  if (e.empty()) { Checkpoint(); _message.clear(); }
  if (c == L'.' && (p == 0 || comp[p - 1] == L'-')) e.insert(pos, L"0.");
  else e.insert(pos, 1, c);
  return true;
}

// Entry character i is a digit that a click can roll
bool Calculator::CanRollEntryDigit(size_t i) const
{
  if (i >= _st.entry.size() || i >= _st.entry.find(L'=')) return false;   // (not in a name)

  int d = DigitValue(_st.entry[i]);
  return d >= 0 && d < Radix();   // the 'e' of an exponent is not a decimal digit
}

// Clicked digit: one up or down, wrapping within the base (no carry)
bool Calculator::RollEntryDigit(size_t i, int dir)
{
  if (!CanRollEntryDigit(i)) return false;

  int d = (DigitValue(_st.entry[i]) + dir + Radix()) % Radix();
  _st.entry[i] = L"0123456789ABCDEF"[d];
  _message.clear();
  return true;
}

// EE: start the exponent ("1e" when nothing is typed)
void Calculator::Eex()
{
  if (_base != 10 || InName()) return;

  std::wstring& e = _st.entry;
  if (e.empty()) { Checkpoint(); _message.clear(); _st.cursorFromEnd = 0; e = L"1e"; return; }

  // The exponent goes on the last component; the cursor moves to the end to type it
  if (e.back() == L')') return;
  std::wstring comp = e.substr(LastComponentStart(e));
  if (comp.find(L'e') != std::wstring::npos) return;

  _st.cursorFromEnd = 0;
  if (comp.empty() || comp == L"-") { e += L"1e"; return; }
  e += L'e';
}

// ±: the entry's sign at the cursor, or X negated when nothing is typed
void Calculator::ChangeSign()
{
  std::wstring& e = _st.entry;
  if (e.empty()) { Execute(Op::Neg); return; }
  if (InName()) return;

  // The sign of the component the cursor is in; in its exponent (or at the end of a number
  // that has one), the exponent's sign. The cursor stays at the same character.
  size_t pos = CursorPos();
  if (IsParenVector(e) && pos == 0) pos = 1;
  size_t cs, ce;
  ComponentAt(e, pos, cs, ce);
  const size_t ePos = e.find(L'e', cs);
  const bool expSign = ePos < ce && (pos > ePos || _st.cursorFromEnd == 0);
  const size_t at = expSign ? ePos + 1 : cs;
  if (at < e.size() && e[at] == L'-')
  {
    e.erase(at, 1);
    if (at >= pos) _st.cursorFromEnd--;
  }
  else
  {
    e.insert(at, 1, L'-');
    if (at > pos) _st.cursorFromEnd++;
  }
}

// All typing erased: the undo step it started would change nothing (unless X was moved in to edit)
void Calculator::EntryErased()
{
  _st.cursorFromEnd = 0;
  if (!_undo.empty() && _undo.back().st.entry.empty() && _undo.back().st.stack.size() == _st.stack.size())
    _undo.pop_back();
}

static bool IsSeparator(wchar_t c) { return c == L',' || c == L' '; }

// '(' with nothing typed starts a vector; in it ',' goes to the next component (at most 4),
// ')' closes it and '-' starts a component negative, all at the end of the entry.
// False: not a vector character there.
bool Calculator::TypeVectorChar(wchar_t c)
{
  std::wstring& e = _st.entry;
  if (InName()) return false;
  if (c == L'(')
  {
    // In front of a vector being edited ("1, 2" with the cursor at its start): it becomes one typed in parentheses
    if (!e.empty())
    {
      if (IsParenVector(e) || CursorPos() != 0) return false;
      e.insert(0, 1, L'(');
      _message.clear();
      return true;
    }

    Checkpoint();
    _message.clear();
    _st.cursorFromEnd = 0;
    e = L"(";
    return true;
  }

  if (!IsParenVector(e) || _st.cursorFromEnd != 0 || e.back() == L')') return false;
  const std::wstring comp = e.substr(LastComponentStart(e));
  if (c == L'-' && comp.empty()) { e += L'-'; return true; }    // a component's sign
  if (comp.empty() || comp == L"-") return false;     // (nothing typed in the component yet)
  if (c == L')') { e += L')'; return true; }
  if (c != L',' || std::count(e.begin(), e.end(), L',') >= 3) return false;
  e += L", ";
  return true;
}

// Delete left of the cursor, or drop X when nothing is typed
void Calculator::Backspace()
{
  std::wstring& e = _st.entry;
  if (e.empty())
  {
    // Nothing typed: drop X. With an empty stack there is nothing to do (no error).
    if (!_st.stack.empty()) Execute(Op::Drop);
    return;
  }

  size_t pos = CursorPos();
  if (pos == 0) return;
  if (pos == 1 && IsParenVector(e) && e.size() > 1) return;   // (the '(' goes last, with the rest of the vector)

  if (_st.cursorFromEnd > 0)
  {
    // Inside the entry: the ", " between vector components is stepped over, not deleted
    if (IsSeparator(e[pos - 1]))
    {
      while (pos > 0 && IsSeparator(e[pos - 1])) { pos--; _st.cursorFromEnd++; }
      return;
    }

    e.erase(pos - 1, 1);
  }
  else
  {
    e.pop_back();

    // Don't leave a dangling separator behind
    while (!e.empty() && IsSeparator(e.back())) e.pop_back();
  }

  _message.clear();
  if (e == L"-") e.clear();
  if (e.empty()) EntryErased();
}

// Esc: the entry is thrown away
void Calculator::CancelEntry()
{
  if (_st.entry.empty()) return;
  if (InName()) { CancelName(); return; }

  _st.entry.clear();
  _message.clear();
  EntryErased();
}

// Delete key: the character right of the cursor
bool Calculator::DeleteRight()
{
  std::wstring& e = _st.entry;
  if (e.empty() || _st.cursorFromEnd == 0) return false;

  size_t pos = CursorPos();
  if (IsSeparator(e[pos]))
  {
    while (pos < e.size() && IsSeparator(e[pos])) { pos++; _st.cursorFromEnd--; }
    return true;
  }

  e.erase(pos, 1);
  _st.cursorFromEnd--;
  _message.clear();
  if (e == L"-") e.clear();
  if (e.empty()) EntryErased();
  return true;
}

// Cursor one character left / right, never between ',' and ' '
void Calculator::MoveCursor(int dir)
{
  if (InName()) return;     // (a name is typed at the end only)
  const std::wstring& e = _st.entry;
  size_t pos = CursorPos();
  do
  {
    if (dir < 0) { if (pos == 0) break; pos--; }
    else { if (pos >= e.size()) break; pos++; }
  } while (pos > 0 && pos < e.size() && e[pos - 1] == L',');  // not between ',' and ' '
  if (IsParenVector(e) && pos == 0) pos = 1;                   // (nor in front of '(')
  _st.cursorFromEnd = e.size() - pos;
}

// Enter: push the entry, or duplicate X when nothing is typed
void Calculator::Enter()
{
  if (_st.entry.empty()) { Execute(Op::Dup); return; }
  if (InName()) { StoreOrRecall(); return; }
  if (!Begin()) return;

  _redo.clear();
  _message.clear();
  if (!_entryNote.empty()) SetError(_entryNote);
  else if (_entryRounded) { _message = RoundedEntryNote(); _messageIsError = false; }
}

// The typed number isn't exact in the float format (no note when it was typed exactly)
std::wstring Calculator::RoundedEntryNote() const
{
  return std::wstring(L"entry rounded to ") + FloatModeName(_floatMode);
}

// The entry line as a value
bool Calculator::ParseEntry(Value& out) const
{
  return ParseNumber(_st.entry.substr(0, _st.entry.find(L'=')), out);   // (a name typed after it doesn't count)
}

// X back into the entry line for editing, as text that parses back to exactly X
bool Calculator::EditX(const std::wstring& shown)
{
  if (HasEntry() || _st.stack.empty()) return false;

  const Value& xv = _st.stack.back();
  for (int i = 0; i < xv.n; i++)
    if (!std::isfinite(xv.v[i])) return false;

  auto exact = [&](const std::wstring& text) -> bool
  {
    Value v;
    if (!ParseNumber(text, v) || v.n != xv.n) return false;

    for (int i = 0; i < v.n; i++)
    {
      double b = Quantize(v.v[i]);
      if (b != xv.v[i] || std::signbit(b) != std::signbit(xv.v[i])) return false;
    }

    return true;
  };

  std::wstring t;
  bool sameText = false;
  if (xv.IsScalar())
  {
    // Prefer the text as displayed (minus digit grouping), if it gives back exactly X
    for (wchar_t c : shown) if (c != L' ') t += c;
    sameText = exact(t);
  }

  if (!sameText)
  {
    // Shortest exact text; vectors become "x, y, z". Integer views can't show fractions.
    t = FormatForCopy(xv);
    t.erase(std::remove(t.begin(), t.end(), L'+'), t.end());   // "1e+20" -> "1e20"
    if (!exact(t)) return false;
  }

  Checkpoint();
  _st.stack.pop_back();
  _st.entry = t;
  _st.editedX = true;
  _st.cursorFromEnd = 0;
  _message.clear();
  return true;
}

// A number (or "a, b, c" vector) in the current base; int views read 64-bit two's complement or raw float bits
bool Calculator::ParseNumber(const std::wstring& textIn, Value& out) const
{
  // A vector typed in parentheses: "(1, 2, 3)", the ')' and a last empty component optional
  std::wstring text = textIn;
  if (!text.empty() && text[0] == L'(')
  {
    text.erase(0, 1);
    if (!text.empty() && text.back() == L')') text.pop_back();
    while (!text.empty() && (text.back() == L' ' || text.back() == L',')) text.pop_back();
  }

  // Vector: components separated by commas
  if (text.find(L',') != std::wstring::npos)
  {
    Value r;
    r.n = 0;
    size_t pos = 0;
    while (pos <= text.size())
    {
      size_t comma = text.find(L',', pos);
      if (comma == std::wstring::npos) comma = text.size();
      std::wstring comp = text.substr(pos, comma - pos);
      while (!comp.empty() && comp.front() == L' ') comp.erase(0, 1);
      while (!comp.empty() && comp.back() == L' ') comp.pop_back();
      Value c;
      if (r.n >= 4 || !ParseNumber(comp, c) || !c.IsScalar()) return false;

      r.v[r.n++] = c.v[0];
      pos = comma + 1;
    }

    if (r.n < 2) return false;

    out = r;
    return true;
  }

  std::wstring e = text;
  if (e.empty()) return false;

  if (_base == 10)
  {
    // Allow incomplete exponent ("1e", "1e-")
    while (!e.empty() && (e.back() == L'e' || e.back() == L'-')) e.pop_back();
    if (e.empty()) e = L"0";
    wchar_t* end = nullptr;
    double x = wcstod(e.c_str(), &end);
    if (end == e.c_str() || *end) return false;

    out = Value::Scalar(x);
    return true;
  }

  bool neg = false;
  size_t i = 0;
  if (e[0] == L'-') { neg = true; i = 1; }
  if (i >= e.size()) return false;

  uint64_t acc = 0;
  const uint64_t radix = (uint64_t)Radix();
  for (; i < e.size(); i++)
  {
    int d = DigitValue(e[i]);
    if (d < 0 || d >= (int)radix || acc > (UINT64_MAX - (uint64_t)d) / radix) return false;   // also > 64 bits
    acc = acc * radix + (uint64_t)d;
  }

  if (BitsView() && FloatBits() < 64 && (acc >> FloatBits())) return false;  // wider than the float format

  // Values typed in int/hex/bin are 64-bit two's complement, or raw bits in float modes
  double x = BitsView() ? FromBits(acc) : IntToDouble((int64_t)acc);
  out = Value::Scalar(neg ? -x : x);
  return true;
}

// Push the entry, rounded to the float format; notes why if it overflowed / was rounded
bool Calculator::CommitEntry()
{
  _entryNote.clear();
  _entryRounded = false;
  if (InName()) _st.entry.erase(_st.entry.find(L'='));
  if (_st.entry.empty()) { _st.cursorFromEnd = 0; return true; }

  Value v;
  _intNote = nullptr;
  if (!ParseEntry(v)) { SetError(L"invalid number"); return false; }

  if (_intNote) _entryNote = _intNote;
  for (int i = 0; i < v.n; i++)
  {
    const double q = Quantize(v.v[i]);
    if (_entryNote.empty()) _entryNote = QuantizeNote(v.v[i], q);
    if (q != v.v[i] && std::isfinite(v.v[i])) _entryRounded = true;
    v.v[i] = q;
  }

  _st.stack.push_back(v);
  _st.entry.clear();
  _st.cursorFromEnd = 0;
  return true;
}

// ---------------------------------------------------------------------------
// Memory
// ---------------------------------------------------------------------------

// Letters (any alphabet), digits and '_'. (iswalpha and towlower below follow LC_CTYPE: the platforms
// set it from the system, in the "C" locale they know only ASCII.)
bool Calculator::IsNameChar(wchar_t c)
{
  return c == L'_' || (c >= L'0' && c <= L'9') || iswalpha((wint_t)c);
}

static bool SameName(const std::wstring& a, const std::wstring& b)
{
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); i++)
    if (towlower(a[i]) != towlower(b[i])) return false;
  return true;
}

const std::vector<Calculator::Variable>& Calculator::Variables() const
{
  static const std::vector<Variable> none;
  return MemoryHidden() ? none : _vars;
}

void Calculator::MemoryChanging()
{
  if (MemoryHidden()) _vars.clear();
  _pendingClear = 0;      // (from here on, undo and redo don't hide or bring back anything)
}

// Clearing only hides the memory in this state and the ones after it: undoing to a state before
// shows it again, redo hides it again. Storing something then clears it for good.
void Calculator::ClearVariables(bool undoStep)
{
  if (Variables().empty()) return;
  if (undoStep) { CancelName(); Checkpoint(); }
  _st.memClear = _pendingClear = ++_clearCount;
}

int Calculator::FindVariable(const std::wstring& name) const
{
  if (MemoryHidden()) return -1;
  for (size_t i = 0; i < _vars.size(); i++)
    if (SameName(_vars[i].name, name)) return (int)i;
  return -1;
}

// '=' starts a name at the end of the entry (or with nothing typed); then the name's characters
bool Calculator::TypeNameChar(wchar_t c)
{
  std::wstring& e = _st.entry;
  if (!InName())
  {
    if (c != L'=' || (!e.empty() && _st.cursorFromEnd != 0)) return false;   // '=' in the middle: nothing

    if (e.empty()) { Checkpoint(); _st.cursorFromEnd = 0; }
    e += L'=';
    _message.clear();
    return true;
  }

  const size_t len = e.size() - e.find(L'=') - 1;
  if (!IsNameChar(c) || len >= kMaxNameLen || (len == 0 && c >= L'0' && c <= L'9')) return false;   // (not a digit first)

  e += c;
  _st.cursorFromEnd = 0;
  return true;
}

// Esc in a name: the name goes, the number stays
void Calculator::CancelName()
{
  if (!InName()) return;

  _st.entry.erase(_st.entry.find(L'='));
  _st.cursorFromEnd = 0;
  _message.clear();
  if (_st.entry.empty()) EntryErased();
}

// Enter after "number=name": the number is stored under the name (X being edited goes back on the
// stack too). After "=name" alone: the stored value is pushed.
void Calculator::StoreOrRecall()
{
  std::wstring& e = _st.entry;
  const size_t eq = e.find(L'=');
  const std::wstring name = e.substr(eq + 1), num = e.substr(0, eq);
  if (name.empty()) { SetError(L"type a name after ="); return; }

  if (num.empty())
  {
    const int i = FindVariable(name);
    if (i < 0) { SetError(L"no variable " + name); return; }

    e.clear();
    EntryErased();      // (the step that typing the name started)
    RecallVariable((size_t)i);
    return;
  }

  Value v;
  if (!ParseNumber(num, v)) { SetError(L"invalid number"); return; }

  for (int k = 0; k < v.n; k++) v.v[k] = Quantize(v.v[k]);
  MemoryChanging();
  const int old = FindVariable(name);
  const std::wstring oldName = old >= 0 ? _vars[(size_t)old].name : name;
  if (old >= 0) _vars.erase(_vars.begin() + old);

  // Storing a plain zero deletes the name instead (a zero in memory is no use)
  const bool zero = IsStoreZero(v);
  if (!zero) _vars.push_back({ name, v });      // (the newest last; the name as typed this time)

  const bool backToStack = _st.editedX;
  e.clear();
  _st.cursorFromEnd = 0;
  _st.editedX = false;
  if (backToStack) _st.stack.push_back(v);    // (the undo step that editing started brings back the X before it)
  else EntryErased();                         // the stack didn't change: no undo step
  _message = !zero ? L"stored " + name : old >= 0 ? L"deleted " + oldName : L"0 is not stored";
  _messageIsError = false;
}

// STO (Android's memory registers): X stored under the name. A number being typed is pushed first
// (one undo step), as Enter would; the memory itself is not part of undo.
bool Calculator::StoreX(const std::wstring& name)
{
  CancelName();
  if (HasEntry())
  {
    if (!Begin()) return false;
    _redo.clear();
  }

  if (_st.stack.empty()) { SetError(L"nothing to store"); return false; }

  const Value v = _st.stack.back();
  MemoryChanging();
  const int old = FindVariable(name);
  const std::wstring oldName = old >= 0 ? _vars[(size_t)old].name : name;
  if (old >= 0) _vars.erase(_vars.begin() + old);
  const bool zero = IsStoreZero(v);
  if (!zero) _vars.push_back({ name, v });
  _message = !zero ? L"stored " + name : old >= 0 ? L"deleted " + oldName : L"0 is not stored";
  _messageIsError = false;
  return true;
}

// A scalar zero: storing it deletes the name
bool Calculator::IsStoreZero(const Value& v) { return v.IsScalar() && v.v[0] == 0; }

// A stored value pushed (rounded to the float format)
bool Calculator::RecallVariable(size_t i)
{
  if (i >= Variables().size()) return false;

  CancelName();
  if (!Begin()) return false;

  _redo.clear();
  Value v = _vars[i].v;
  for (int k = 0; k < v.n; k++) v.v[k] = Quantize(v.v[k]);
  _st.stack.push_back(v);
  _message.clear();
  return true;
}

void Calculator::DeleteVariable(size_t i)
{
  if (i >= Variables().size()) return;
  MemoryChanging();
  _vars.erase(_vars.begin() + i);
}

// ---------------------------------------------------------------------------
// Undo
// ---------------------------------------------------------------------------

// A new undo step (the redo history ends here)
void Calculator::Checkpoint()
{
  _undo.push_back({ _st, _floatMode, _base });
  _redo.clear();
  _st.cleared = false;
  _st.editedX = false;
}

// An undo step for an operation; the entry is pushed first
bool Calculator::Begin()
{
  _undo.push_back({ _st, _floatMode, _base });
  _st.cleared = false;
  _st.editedX = false;
  if (CommitEntry()) return true;

  Rollback();
  return false;
}

// Back to the state saved by Begin() (a failed operation)
void Calculator::Rollback()
{
  _st = std::move(_undo.back().st);
  _undo.pop_back();
}

// The history lasts for the calculations after the last two clears: a clear forgets the steps before the
// second-to-last earlier one (its empty stack is the oldest state left). Clearing an empty stack doesn't count.
void Calculator::TrimUndoAtClear()
{
  int found = 0;
  for (size_t i = _undo.size(); i-- > 0;)
    if (_undo[i].st.cleared && ++found == 2)
    {
      _undo.erase(_undo.begin(), _undo.begin() + i);
      return;
    }
}

// (the step is moved from: it is popped right after)
void Calculator::Restore(UndoStep&& u)
{
  _st = std::move(u.st);
  _floatMode = u.fmode;
  if (!_st.entry.empty()) _base = u.base;   // the entry text is in the base it was typed in
  _message.clear();
}

// Undo / redo swap whole states between the two histories
void Calculator::Undo()
{
  if (_undo.empty()) { SetError(L"nothing to undo"); return; }

  _redo.push_back({ std::move(_st), _floatMode, _base });
  Restore(std::move(_undo.back()));
  _undo.pop_back();
}

void Calculator::Redo()
{
  if (_redo.empty()) { SetError(L"nothing to redo"); return; }

  _undo.push_back({ std::move(_st), _floatMode, _base });
  Restore(std::move(_redo.back()));
  _redo.pop_back();
}

// ---------------------------------------------------------------------------
// Operations
// ---------------------------------------------------------------------------

// TAKEx: X of an undone state carried to the newest one (LASTx with redo available)
bool Calculator::TakeX()
{
  _canKeepArgs = false;
  if (!Begin()) return false;     // the entry being typed, if any, is X
  if (_st.stack.empty()) { Rollback(); SetError(L"nothing to take"); return false; }

  const Value x = _st.stack.back();
  Rollback();
  while (!_redo.empty()) Redo();
  if (!Begin()) return false;

  _st.stack.push_back(x);
  QuantizeStack(_st.stack.size() - 1);     // (the newest state may be in another float mode)
  _message = L"taken from undo history";
  _messageIsError = false;
  return true;
}

// Run an operation as one undo step: commit the entry, apply, round to the float format, set the status note
bool Calculator::Execute(Op op)
{
  if (op == Op::LastX && !_redo.empty()) return TakeX();

  _canKeepArgs = false;
  if (!Begin()) return false;

  _intNote = nullptr;
  _remainderNote.clear();
  std::wstring err;

  // Functions remember their X argument for LASTx; pure stack operations don't
  const bool keepsLastX = op == Op::Swap || op == Op::Drop || op == Op::Dup || op == Op::RollDown ||
                          op == Op::RollUp || op == Op::Clear || op == Op::Pi || op == Op::LastX ||
                          op == Op::Flip;
  const bool hadX = !_st.stack.empty();
  const size_t sizeBefore = _st.stack.size();

  // The top items, for putting back the arguments later (an op takes at most 4: vec4 from scalars)
  std::vector<Value> top(_st.stack.end() - std::min<size_t>(sizeBefore, 4), _st.stack.end());
  _argsTaken = 0;
  const Value x = hadX ? _st.stack.back() : Value();
  const bool hadY = _st.stack.size() >= 2;
  const Value y = hadY ? _st.stack[_st.stack.size() - 2] : Value();
  const std::wstring typedNote = _entryNote;
  const bool typedRounded = _entryRounded;
  _entryNote.clear();
  _entryRounded = false;
  if (!Apply(op, err))
  {
    Rollback();
    if (err == kDomainError && hadX) err = ExplainNonFinite(op, x, hadY ? &y : nullptr);
    if (!err.empty()) SetError(err);
    return false;
  }

  _redo.clear();
  if (op == Op::Clear && hadX) { _st.cleared = true; TrimUndoAtClear(); }
  if (!keepsLastX && hadX) { _st.lastX = x; _st.hasLastX = true; }
  _canKeepArgs = !keepsLastX && _argsTaken > 0 && _argsTaken <= top.size();
  if (_canKeepArgs) { _lastArgs.assign(top.end() - _argsTaken, top.end()); _lastSizeBefore = sizeBefore; }

  // In float modes, explain an inf / NaN / underflow in the new X (bit ops just make bit patterns)
  std::wstring note = typedNote;
  const bool bitOp = op >= Op::And && op <= Op::AlignUp;
  if (FloatOn() && note.empty() && !_st.stack.empty() && !keepsLastX && !bitOp)
  {
    const Value& r = _st.stack.back();
    for (int i = 0; i < r.n && note.empty(); i++)
      note = std::isfinite(r.v[i]) ? QuantizeNote(r.v[i], Quantize(r.v[i])) : ExplainNonFinite(op, x, hadY ? &y : nullptr);
  }

  // Float modes: the result rounded back to an argument (2048 + 1 in f16): the op changed nothing
  if (FloatOn() && note.empty() && !_st.stack.empty() && !keepsLastX && !bitOp && _argsTaken >= 1)
    note = NoChangeNote(x, _argsTaken >= 2 && hadY ? &y : nullptr);

  if (note.empty() && _intNote) note = _intNote;

  // The stack was already in the format: only what the op pushed (above the items it took) needs it
  QuantizeStack(std::min(_st.stack.size(), sizeBefore - _argsTaken));
  _message.clear();
  if (!note.empty()) SetError(note);
  else if (typedRounded || !_remainderNote.empty())
  {
    _message = typedRounded ? RoundedEntryNote() : L"";
    if (!_remainderNote.empty()) _message += (_message.empty() ? L"" : L"  ·  ") + _remainderNote;
    _messageIsError = false;
  }

  return true;
}

// Held function key: the arguments go back under the results
bool Calculator::KeepArguments()
{
  if (!_canKeepArgs) return false;

  _canKeepArgs = false;

  // The results are what the op pushed above the untouched part of the stack
  const size_t at = std::min(_st.stack.size(), _lastSizeBefore - _argsTaken);
  _st.stack.insert(_st.stack.begin() + at, _lastArgs.begin(), _lastArgs.end());

  // Say what happened (it may have been by accident); a note from the op stays after it
  const std::wstring note = _lastArgs.size() == 1 ? L"argument kept" : L"arguments kept";
  if (_message.empty()) { _message = note; _messageIsError = false; }
  else _message = note + L"  ·  " + _message;
  return true;
}

// Round stack items from..top to the float format
size_t Calculator::QuantizeStack(size_t from)
{
  if (!FloatOn()) return 0;

  size_t changed = 0;
  for (size_t k = from; k < _st.stack.size(); k++)
  {
    Value& v = _st.stack[k];
    bool c = false;
    for (int i = 0; i < v.n; i++)
    {
      const double q = Quantize(v.v[i]);
      if (q != v.v[i] && !(std::isnan(q) && std::isnan(v.v[i]))) c = true;
      v.v[i] = q;
    }

    if (c) changed++;
  }

  return changed;
}

// Switch the float format; the stack is rounded to it (one undo step)
void Calculator::SetFloatMode(FloatMode m)
{
  if (m == _floatMode) return;

  if (HasEntry()) Enter();
  Checkpoint();
  _floatMode = m;
  const size_t changed = QuantizeStack();
  _message.clear();

  // Say how many stack entries the new format couldn't hold exactly
  if (changed)
  {
    _message = std::to_wstring(changed) + (changed == 1 ? L" entry" : L" entries") + L" rounded to " + FloatModeName(m);
    _messageIsError = false;
  }
}

bool Calculator::PushValues(std::vector<Value> vals)
{
  if (vals.empty()) { SetError(L"nothing to paste"); return false; }

  const wchar_t* pasteNote = _intNote;     // from ParseText
  if (!Begin()) return false;

  _redo.clear();
  for (const Value& v : vals) _st.stack.push_back(v);
  QuantizeStack();
  _message.clear();
  if (pasteNote) SetError(pasteNote);
  return true;
}

// ---------------------------------------------------------------------------
// IEEE float formats
// ---------------------------------------------------------------------------

namespace
{
  // Float layouts, indexed by FloatMode (Off works like f64).
  // f8 is OCP FP8 E4M3: no infinities, max 448, single NaN pattern.
  struct MiniFloat { int ebits, mbits; bool ieee; int Bits() const { return 1 + ebits + mbits; } };
  const MiniFloat kFormats[] = { { 11, 52, true }, { 4, 3, false }, { 5, 10, true }, { 8, 7, true }, { 8, 23, true }, { 11, 52, true } };
  const MiniFloat& FormatOf(FloatMode m) { return kFormats[(int)m]; }

  int Bias(const MiniFloat& f) { return (1 << (f.ebits - 1)) - 1; }

  // Largest finite value of the format
  double MaxFinite(const MiniFloat& f)
  {
    int bias = Bias(f);
    if (f.ieee) return std::ldexp(2.0 - std::ldexp(1.0, -f.mbits), bias);
    return std::ldexp(2.0 - std::ldexp(1.0, 1 - f.mbits), bias + 1);    // E4M3: 1.75 * 2^8 = 448
  }

  // x rounded to an emulated small float format (subnormals, overflow to inf, or NaN for E4M3)
  double QuantizeMini(double x, const MiniFloat& f)
  {
    if (std::isnan(x)) return x;
    if (std::isinf(x)) return f.ieee ? x : NAN;
    if (x == 0) return x;

    const int emin = 1 - Bias(f);
    double a = std::fabs(x);
    int e;
    std::frexp(a, &e);
    e -= 1;                                     // a = 1.xxx * 2^e
    if (e < emin) e = emin;                     // subnormal range
    double q = std::ldexp(1.0, e - f.mbits);
    double r = std::nearbyint(a / q) * q;       // round to nearest, ties to even
    if (r > MaxFinite(f)) r = f.ieee ? INFINITY : NAN;
    return std::copysign(r, x);
  }

  // Bit pattern of an already-rounded value in a small float format
  uint64_t MiniToBits(double x, const MiniFloat& f)
  {
    const uint64_t expAll = (1u << f.ebits) - 1, mantAll = (1u << f.mbits) - 1;
    const uint64_t sign = std::signbit(x) ? 1ull << (f.ebits + f.mbits) : 0;
    if (std::isnan(x)) return sign | (expAll << f.mbits) | (f.ieee ? 1ull << (f.mbits - 1) : mantAll);
    if (std::isinf(x)) return sign | (expAll << f.mbits);

    double a = std::fabs(x);
    if (a == 0) return sign;

    const int bias = Bias(f), emin = 1 - bias;
    int e;
    std::frexp(a, &e);
    e -= 1;
    if (e < emin) return sign | (uint64_t)std::llround(a / std::ldexp(1.0, emin - f.mbits));

    uint64_t mant = (uint64_t)std::llround((a / std::ldexp(1.0, e) - 1.0) * std::ldexp(1.0, f.mbits));
    return sign | ((uint64_t)(e + bias) << f.mbits) | mant;
  }

  // Value of a small float format's bit pattern
  double MiniFromBits(uint64_t u, const MiniFloat& f)
  {
    const uint64_t expAll = (1u << f.ebits) - 1, mantAll = (1u << f.mbits) - 1;
    bool neg = (u >> (f.ebits + f.mbits)) & 1;
    uint64_t ex = (u >> f.mbits) & expAll, mant = u & mantAll;
    double r;
    if (f.ieee && ex == expAll) r = mant ? NAN : INFINITY;
    else if (!f.ieee && ex == expAll && mant == mantAll) r = NAN;
    else if (ex == 0) r = std::ldexp((double)mant, 1 - Bias(f) - f.mbits);
    else r = std::ldexp(1.0 + (double)mant / (double)(mantAll + 1), (int)ex - Bias(f));
    return neg ? -r : r;
  }
}

// Short name for status texts ("f16")
const wchar_t* Calculator::FloatModeName(FloatMode m)
{
  switch (m)
  {
  case FloatMode::F8:   return L"f8";
  case FloatMode::F16:  return L"f16";
  case FloatMode::BF16: return L"bf16";
  case FloatMode::F32:  return L"f32";
  case FloatMode::F64:  return L"f64";
  default: return L"";
  }
}

int Calculator::FloatBits() const
{
  return FormatOf(_floatMode).Bits();
}

// f32 and f64 use the hardware types, the 8 / 16-bit formats are emulated
double Calculator::Quantize(double x) const
{
  switch (_floatMode)
  {
  case FloatMode::Off:
  case FloatMode::F64: return x;
  case FloatMode::F32: return (double)(float)x;
  default: return QuantizeMini(x, FormatOf(_floatMode));
  }
}

// x rounded to the float format, as its bit pattern
uint64_t Calculator::ToBits(double x) const
{
  switch (_floatMode)
  {
  case FloatMode::Off:
  case FloatMode::F64: { uint64_t u; memcpy(&u, &x, 8); return u; }
  case FloatMode::F32: { float v = (float)x; uint32_t u; memcpy(&u, &v, 4); return u; }
  default: return MiniToBits(QuantizeMini(x, FormatOf(_floatMode)), FormatOf(_floatMode));
  }
}

// An integer as a double; notes when its low bits don't fit in 53
double Calculator::IntToDouble(int64_t i) const
{
  const double d = (double)i;
  if ((d >= 9.2233720368547758e18 || (int64_t)d != i) && !_intNote) _intNote = kIntLost;
  return d;
}

// The value of a bit pattern in the float format
double Calculator::FromBits(uint64_t u) const
{
  switch (_floatMode)
  {
  case FloatMode::Off:
  case FloatMode::F64: { double d; memcpy(&d, &u, 8); return d; }
  case FloatMode::F32: { uint32_t w = (uint32_t)u; float v; memcpy(&v, &w, 4); return v; }
  default: return MiniFromBits(u, FormatOf(_floatMode));
  }
}

namespace
{
  // No inf / NaN components
  bool AllFinite(const Value& a)
  {
    for (int i = 0; i < a.n; i++) if (!std::isfinite(a.v[i])) return false;
    return true;
  }

  // Truncated to int64, saturating (NaN: 0)
  int64_t ToInt(double x)
  {
    if (std::isnan(x)) return 0;
    if (x >= 9.2233720368547758e18) return INT64_MAX;
    if (x <= -9.2233720368547758e18) return INT64_MIN;
    return (int64_t)x;
  }

  // Radians: a sin / cos / tan result smaller than the rounding error of its argument is noise
  // (sin(π) = 1.2e-16 only because π isn't exact) and becomes exactly zero
  double Snap(double r, double arg) { return std::fabs(r) <= std::fabs(arg) * 0x1p-52 ? 0.0 : r; }

  // sin of an angle in degrees. Reduced in degrees first (exact), so 30°, 90°, 180°... give
  // exact results and huge angles keep their accuracy.
  double SinDeg(double d)
  {
    double r = std::fmod(d, 360.0);                 // -360 < r < 360
    if (r > 180) r -= 360;
    else if (r < -180) r += 360;                    // -180..180
    if (r > 90) r = 180 - r;
    else if (r < -90) r = -180 - r;                 // -90..90, same sine
    if (r == 0) return 0.0 * d;                     // keeps the sign of zero
    if (std::fabs(r) == 30) return std::copysign(0.5, r);
    if (std::fabs(r) == 90) return std::copysign(1.0, r);
    return std::sin(r * (kPi / 180));
  }

  double CosDeg(double d) { return SinDeg(std::fmod(d, 360.0) + 90); }
}

// The new X rounds back to an argument although the exact result differs (too little precision)
std::wstring Calculator::NoChangeNote(const Value& xv, const Value* yv) const
{
  const Value& r = _st.stack.back();
  Value q = r;
  bool rounded = false;
  for (int i = 0; i < r.n; i++)
  {
    if (!std::isfinite(r.v[i])) return L"";
    q.v[i] = Quantize(r.v[i]);
    rounded |= q.v[i] != r.v[i];
  }
  if (!rounded) return L"";

  auto same = [&](const Value& a) {
    if (a.n != q.n) return false;
    for (int i = 0; i < q.n; i++) if (a.v[i] != q.v[i]) return false;
    return true;
  };
  if (!same(xv) && !(yv && same(*yv))) return L"";

  const wchar_t* name = FloatModeName(_floatMode);
  wchar_t buf[128];
  if (r.IsScalar()) swprintf(buf, 128, L"no change: %.10g rounds to %.10g in %ls", r.v[0], q.v[0], name);
  else swprintf(buf, 128, L"no change: the result rounds back to an argument in %ls", name);
  return buf;
}

// Status note when rounding to the float format overflowed or underflowed
std::wstring Calculator::QuantizeNote(double raw, double q) const
{
  if (!FloatOn() || !std::isfinite(raw)) return L"";

  const wchar_t* name = FloatModeName(_floatMode);
  wchar_t buf[96];
  if (!std::isfinite(q))
  {
    swprintf(buf, 96, L"%ls overflow (max %g)", name, MaxFinite(FormatOf(_floatMode)));
    return buf;
  }

  if (q == 0 && raw != 0)
  {
    swprintf(buf, 96, L"%ls underflow to 0", name);
    return buf;
  }

  return L"";
}

// A readable reason for an inf / NaN result ("0 / 0 → NaN", "log 0 = −∞")
std::wstring Calculator::ExplainNonFinite(Op op, const Value& xv, const Value* yv) const
{
  const bool binaryOp = op == Op::Add || op == Op::Sub || op == Op::Mul || op == Op::Div || op == Op::Pow ||
                        op == Op::Root || op == Op::Mod || op == Op::Atan2 || op == Op::Min || op == Op::Max;
  const Value* yp = binaryOp ? yv : nullptr;
  const int n = std::max(xv.n, yp ? yp->n : 1);
  for (int i = 0; i < n; i++)
  {
    const double x = xv.v[xv.IsScalar() ? 0 : std::min(i, xv.n - 1)];
    const double y = yp ? yp->v[yp->IsScalar() ? 0 : std::min(i, yp->n - 1)] : 0.0;
    if (std::isnan(x) || (yp && std::isnan(y))) return L"NaN operand";

    const bool inf = std::isinf(x) || (yp && std::isinf(y));
    switch (op)
    {
    case Op::Add: case Op::Sub:
      if (std::isinf(x) && std::isinf(y)) return L"∞ − ∞ → NaN";
      break;

    case Op::Mul:
      if ((std::isinf(x) && y == 0) || (std::isinf(y) && x == 0)) return L"0 × ∞ → NaN";
      break;

    case Op::Div:
      if (x == 0) return y == 0 && FloatOn() ? L"0 / 0 → NaN" : L"division by zero";
      if (std::isinf(x) && std::isinf(y)) return L"∞ / ∞ → NaN";
      break;

    case Op::Mod:
      if (x == 0) return L"mod 0";
      if (std::isinf(y)) return L"∞ mod x → NaN";
      break;

    case Op::Inv:
      if (x == 0) return L"division by zero";
      break;

    case Op::Sqrt:
      if (x < 0) return L"√x, x < 0";
      break;

    case Op::Ln: case Op::Log10: case Op::Log2:
      if (x < 0) return L"log x, x < 0";
      if (x == 0) return L"log 0 = −∞";
      break;

    case Op::ASin: case Op::ACos:
      if (std::fabs(x) > 1) return op == Op::ASin ? L"asin x, |x| > 1" : L"acos x, |x| > 1";
      break;

    case Op::Tan:
      if (!inf) return _degrees ? L"tan pole at ±90°" : L"tan pole at ±π/2";
      break;

    case Op::Sin: case Op::Cos:
      if (std::isinf(x)) return L"sin / cos of ∞ → NaN";
      break;

    case Op::Pow:
      if (y < 0 && std::isfinite(x) && x != std::floor(x)) return L"yˣ, y < 0, non-integer x";
      if (y == 0 && x < 0) return L"0ˣ, x < 0";
      break;

    case Op::Root:
      if (x == 0) return L"ˣ√y, x = 0";
      if (y < 0) return L"ˣ√y, y < 0, x not odd";
      break;

    default: break;
    }

    if (inf) return L"∞ operand";
  }

  // Nothing specific: the exact result was too big
  if (FloatOn()) return std::wstring(FloatModeName(_floatMode)) + L" overflow";
  return L"overflow";
}

// The operations themselves, on the stack (Execute wraps them in an undo step). false + err on failure.
bool Calculator::Apply(Op op, std::wstring& err)
{
  std::vector<Value>& s = _st.stack;
  const double toRad = _degrees ? kPi / 180.0 : 1.0;

  auto need = [&](size_t n) -> bool
  {
    if (s.size() < n) { err = L"too few arguments (needs " + std::to_wstring(n) + L")"; return false; }
    return true;
  };

  auto pop = [&]() { Value v = s.back(); s.pop_back(); _argsTaken++; return v; };
  auto needVec = [&](const Value& v) -> bool
  {
    if (v.IsScalar()) { err = L"vector required"; return false; }
    return true;
  };

  auto sameDim = [&](const Value& a, const Value& b) -> bool
  {
    if (a.n != b.n) { err = L"dimension mismatch"; return false; }
    return true;
  };

  // In IEEE float modes inf / NaN are legal results, as on real hardware
  const bool ieee = FloatOn();

  // Round every intermediate result to the float format, like a GPU (only multi-step ops differ)
  const bool steps = ieee && _options.roundSteps;
  auto R = [&](double x) { return steps ? Quantize(x) : x; };
  auto dot = [&](const Value& a, const Value& b)
  {
    double d = R(a.v[0] * b.v[0]);
    for (int i = 1; i < a.n; i++) d = R(d + R(a.v[i] * b.v[i]));
    return d;
  };

  // |v|. GPU style it's sqrt(dot) with every step rounded; otherwise scaled by the largest
  // component, so huge or tiny vectors don't overflow / underflow on the way.
  auto length = [&](const Value& v) -> double
  {
    if (steps || !AllFinite(v)) return R(std::sqrt(dot(v, v)));

    double m = 0, sum = 0;
    for (int i = 0; i < v.n; i++) m = std::max(m, std::fabs(v.v[i]));
    if (m == 0) return 0;

    for (int i = 0; i < v.n; i++) sum += (v.v[i] / m) * (v.v[i] / m);
    return m * std::sqrt(sum);
  };

  auto finish = [&](const Value& r) -> bool
  {
    if (!ieee && !AllFinite(r)) { err = kDomainError; return false; }

    s.push_back(r);
    return true;
  };

  // Component-wise unary op
  auto unary = [&](auto f) -> bool
  {
    if (!need(1)) return false;

    Value a = pop();
    for (int i = 0; i < a.n; i++) a.v[i] = f(a.v[i]);
    return finish(a);
  };

  // Component-wise binary op: Y op X, scalars broadcast
  auto binary = [&](auto f) -> bool
  {
    if (!need(2)) return false;

    Value b = pop(), a = pop();
    if (!a.IsScalar() && !b.IsScalar() && a.n != b.n) { err = L"dimension mismatch"; return false; }

    Value r; r.n = std::max(a.n, b.n);
    for (int i = 0; i < r.n; i++)
      r.v[i] = f(a.v[a.IsScalar() ? 0 : i], b.v[b.IsScalar() ? 0 : i]);
    return finish(r);
  };

  // Integer ops work on 64-bit integers, or on the raw bits in float modes
  const int bits = FloatBits();
  const uint64_t bitMask = bits == 64 ? ~0ull : ((1ull << bits) - 1);
  auto toI = [&](double x) -> int64_t { return ieee ? (int64_t)ToBits(x) : ToInt(x); };
  auto fromI = [&](int64_t i) -> double { return ieee ? FromBits((uint64_t)i & bitMask) : IntToDouble(i); };
  auto intUnary = [&](auto f) { return unary([&](double x) { return fromI(f(toI(x))); }); };
  auto intBinary = [&](auto f) { return binary([&](double x, double y) { return fromI(f(toI(x), toI(y))); }); };

  // int / hex / bin outside float modes: ÷ and mod work on integers
  const bool intMath = _base != 10 && !ieee;
  auto intZeroDivisor = [&]() -> bool
  {
    if (!need(2)) return true;

    for (int i = 0; i < s.back().n; i++)
      if (ToInt(s.back().v[i]) == 0) { err = L"division by zero"; return true; }
    return false;
  };

  // Build a vector of n components from stack items (scalars or smaller vectors), HLSL style
  auto build = [&](int n) -> bool
  {
    int total = 0;
    size_t count = 0;
    while (total < n && count < s.size())
    {
      total += s[s.size() - 1 - count].n;
      count++;
    }

    if (total < n) { err = L"too few arguments (needs " + std::to_wstring(n) + L" components)"; return false; }
    if (total > n) { err = L"dimension mismatch"; return false; }

    Value r; r.n = n;
    int k = 0;
    for (size_t i = s.size() - count; i < s.size(); i++)
      for (int j = 0; j < s[i].n; j++) r.v[k++] = s[i].v[j];

    s.resize(s.size() - count);
    _argsTaken = count;
    s.push_back(r);
    return true;
  };

  auto component = [&](int c) -> bool
  {
    if (!need(1)) return false;

    Value a = pop();
    if (!needVec(a)) return false;
    if (c >= a.n) { err = L"no such component"; return false; }

    s.push_back(Value::Scalar(a.v[c]));
    return true;
  };

  switch (op)
  {
  // Integer + − × wrap around like 64-bit ints, with a warning
  case Op::Add:
    if (intMath) return intBinary([&](int64_t a, int64_t b) {
      const int64_t r = (int64_t)((uint64_t)a + (uint64_t)b);
      if (((a ^ r) & (b ^ r)) < 0) _intNote = kIntOverflow;
      return r;
    });

    return binary([](double a, double b) { return a + b; });

  case Op::Sub:
    if (intMath) return intBinary([&](int64_t a, int64_t b) {
      const int64_t r = (int64_t)((uint64_t)a - (uint64_t)b);
      if (((a ^ b) & (a ^ r)) < 0) _intNote = kIntOverflow;
      return r;
    });

    return binary([](double a, double b) { return a - b; });

  case Op::Mul:
    if (intMath) return intBinary([&](int64_t a, int64_t b) {
      int64_t r;
      if (MulOverflow(a, b, r)) _intNote = kIntOverflow;
      return r;
    });

    return binary([](double a, double b) { return a * b; });

  case Op::Div:
    if (intMath)
    {
      if (intZeroDivisor()) return false;

      // Truncating integer division; INT64_MIN / -1 wraps. The remainder (sign of Y, so that
      // Y = q·X + r) is shown in the status line when it isn't 0.
      std::vector<int64_t> rems;
      if (!intBinary([&](int64_t a, int64_t b) {
          rems.push_back(b == -1 ? 0 : a % b);
          return b == -1 ? (int64_t)(0 - (uint64_t)a) : a / b;
        }))

        return false;
      if (std::any_of(rems.begin(), rems.end(), [](int64_t r) { return r != 0; }))
      {
        auto fmt = [&](int64_t r) { return (r < 0 ? L"-" : L"") + FormatScalar(IntToDouble(r < 0 ? -r : r)); };
        _remainderNote = L"remainder: ";
        if (rems.size() > 1) _remainderNote += L"(";
        for (size_t i = 0; i < rems.size(); i++) _remainderNote += (i ? L", " : L"") + fmt(rems[i]);
        if (rems.size() > 1) _remainderNote += L")";
      }

      return true;
    }

    return binary([](double a, double b) { return a / b; });

  case Op::Pow:  return binary([](double a, double b) { return std::pow(a, b); });
  case Op::Root: return binary([&](double a, double b) {
      if (b == 2) return std::sqrt(a);
      if (b == 3) return std::cbrt(a);                // exact cubes stay exact, negatives work
      return (a < 0 && std::fabs(std::fmod(b, 2.0)) == 1.0) ? -std::pow(-a, R(1.0 / b)) : std::pow(a, R(1.0 / b));
    });

  case Op::Mod:
    // Result has the sign of X (floored), also for integers
    if (intMath)
    {
      if (intZeroDivisor()) return false;
      return intBinary([](int64_t a, int64_t b) {
        if (b == -1) return (int64_t)0;

        const int64_t m = a % b;
        return (m != 0 && ((m < 0) != (b < 0))) ? m + b : m;
      });
    }

    return binary([](double a, double b) { double m = std::fmod(a, b); return (m != 0 && ((m < 0) != (b < 0))) ? m + b : m; });

  // NaN only if both are NaN (IEEE minNum / maxNum, as in D3D)
  case Op::Min: return binary([](double a, double b) { return std::fmin(a, b); });
  case Op::Max: return binary([](double a, double b) { return std::fmax(a, b); });

  case Op::Neg:   return unary([](double x) { return -x; });
  case Op::Inv:   return unary([](double x) { return 1.0 / x; });
  case Op::Sq:    return unary([](double x) { return x * x; });
  case Op::Cube:  return unary([&](double x) { return R(x * x) * x; });
  case Op::Sqrt:  return unary([](double x) { return std::sqrt(x); });
  case Op::Cbrt:  return unary([](double x) { return std::cbrt(x); });
  case Op::Exp:   return unary([](double x) { return std::exp(x); });
  case Op::Ln:    return unary([](double x) { return std::log(x); });
  case Op::Exp10: return unary([](double x) { return std::pow(10.0, x); });
  case Op::Log10: return unary([](double x) { return std::log10(x); });
  case Op::Exp2:  return unary([](double x) { return std::exp2(x); });
  case Op::Log2:  return unary([](double x) { return std::log2(x); });
  case Op::Floor: return unary([](double x) { return std::floor(x); });
  case Op::Ceil:  return unary([](double x) { return std::ceil(x); });

  // Halves go to the even neighbour, like HLSL / GLSL round (default FP rounding mode)
  case Op::Trunc: return unary([](double x) { return std::trunc(x); });
  case Op::Round: return unary([](double x) { return std::nearbyint(x); });
  case Op::Frac:  return unary([](double x) { return x - std::floor(x); });
  case Op::Saturate: return unary([](double x) { return std::min(1.0, std::max(0.0, x)); });

  case Op::Sin: return unary([&](double x) { return _degrees ? SinDeg(x) : Snap(std::sin(x), x); });
  case Op::Cos: return unary([&](double x) { return _degrees ? CosDeg(x) : Snap(std::cos(x), x); });
  case Op::Tan: return unary([&](double x)
      {
        const double c = _degrees ? CosDeg(x) : Snap(std::cos(x), x);
        const double sn = _degrees ? SinDeg(x) : std::sin(x);
        if (c == 0) return ieee ? std::copysign(INFINITY, sn) : (double)NAN;   // pole: ±inf, or an error
        return _degrees ? sn / c : Snap(std::tan(x), x);
      });

  // asin / acos of ±0.5 in degrees: exact (the radian result rounded doesn't convert back exactly)
  case Op::ASin: return unary([&](double x) { return _degrees && std::fabs(x) == 0.5 ? std::copysign(30.0, x) : std::asin(x) / toRad; });
  case Op::ACos: return unary([&](double x) { return _degrees && std::fabs(x) == 0.5 ? (x > 0 ? 60.0 : 120.0) : std::acos(x) / toRad; });
  case Op::ATan: return unary([&](double x) { return std::atan(x) / toRad; });
  case Op::Atan2: return binary([&](double y, double x) { return std::atan2(y, x) / toRad; });

  case Op::And: return intBinary([](int64_t a, int64_t b) { return a & b; });
  case Op::Or:  return intBinary([](int64_t a, int64_t b) { return a | b; });
  case Op::Xor: return intBinary([](int64_t a, int64_t b) { return a ^ b; });
  case Op::Not: return intUnary([](int64_t a) { return ~a; });
  case Op::Shl:
  case Op::Shr:
    // One bit per press, on X
    if (op == Op::Shl) return intUnary([&](int64_t a) { return (int64_t)((uint64_t)a << 1); });
    return intUnary([&](int64_t a) { return (int64_t)(((uint64_t)a & bitMask) >> 1); });

  case Op::Rol:
  case Op::Ror:
    // Rotate by one bit within the word: 64 bits, or the float format's width in float modes
    return intUnary([&](int64_t a) {
      const uint64_t u = (uint64_t)a & bitMask;
      const uint64_t r = op == Op::Rol ? (u << 1) | (u >> (bits - 1)) : (u >> 1) | ((u & 1) << (bits - 1));
      return (int64_t)(r & bitMask);
    });

  case Op::ShlN:
  case Op::ShrN:
    // Y shifted by X bits (X is a plain count, also in float modes; negative shifts the other way)
    return binary([&](double y, double x) {
      const int64_t c = ToInt(x);
      const bool left = (op == Op::ShlN) == (c >= 0);
      const uint64_t n = c < 0 ? 0 - (uint64_t)c : (uint64_t)c;
      const uint64_t u = (uint64_t)toI(y) & bitMask;
      if (n >= (uint64_t)bits) return fromI(0);
      return fromI((int64_t)((left ? u << n : u >> n) & bitMask));
    });

  case Op::ByteSwap:
    // Reverse the byte order of the word (64 bits, or the float format's width)
    return intUnary([&](int64_t a) {
      uint64_t u = (uint64_t)a & bitMask, r = 0;
      for (int i = 0; i < bits / 8; i++) { r = (r << 8) | (u & 0xFF); u >>= 8; }
      return (int64_t)r;
    });

  case Op::PopCount:
  case Op::Clz:
    // Counts are plain numbers, also in float modes
    return unary([&](double x) {
      const uint64_t u = (uint64_t)toI(x) & bitMask;
      if (op == Op::PopCount) return (double)PopCount64(u);

      int n = 0;
      for (int i = bits - 1; i >= 0 && !((u >> i) & 1); i--) n++;
      return (double)n;
    });

  case Op::AlignUp:
    // Y rounded up to a multiple of X
    if (!need(2)) return false;

    for (int i = 0; i < s.back().n; i++)
      if (ToInt(s.back().v[i]) <= 0) { err = L"alignment must be > 0"; return false; }
    return binary([&](double y, double x) {
      const int64_t a = toI(y), m = ToInt(x), r = a % m;
      return fromI(r > 0 ? (int64_t)((uint64_t)a + (uint64_t)(m - r)) : a - r);   // wraps at the top
    });

  case Op::Swap:
    if (!need(2)) return false;

    std::swap(s[s.size() - 1], s[s.size() - 2]);
    return true;

  case Op::Drop:
    if (!need(1)) return false;

    s.pop_back();
    return true;

  case Op::Dup:
    if (!need(1)) return false;

    s.push_back(s.back());
    return true;

  case Op::RollDown:
  case Op::RollUp:
  {
    size_t n = _options.rollAll ? s.size() : std::min(s.size(), (size_t)std::max(2, _rollDepth));
    if (n < 2) { err = L"too few arguments (needs 2)"; return false; }

    auto first = s.end() - n;
    if (op == Op::RollDown) std::rotate(first, s.end() - 1, s.end()); // X goes to top level
    else std::rotate(first, first + 1, s.end());                     // top level comes to X
    return true;
  }

  case Op::Clear:
    s.clear();
    return true;

  case Op::Flip:
    // The whole stack upside down: X goes to the top, the top item comes to X
    if (!need(2)) return false;

    std::reverse(s.begin(), s.end());
    return true;

  case Op::Pi:
    s.push_back(Value::Scalar(kPi));
    return true;

  case Op::LastX:
    if (!_st.hasLastX) { err = L"no last X yet"; return false; }

    s.push_back(_st.lastX);
    return true;

  case Op::Vec2: return build(2);
  case Op::Vec3: return build(3);
  case Op::Vec4: return build(4);
  case Op::Split:
  {
    if (!need(1)) return false;

    Value a = pop();
    if (!needVec(a)) return false;

    for (int i = 0; i < a.n; i++) s.push_back(Value::Scalar(a.v[i]));
    return true;
  }

  case Op::CompX: return component(0);
  case Op::CompY: return component(1);
  case Op::CompZ: return component(2);
  case Op::CompW: return component(3);

  case Op::Dot:
  {
    if (!need(2)) return false;

    Value b = pop(), a = pop();
    if (!needVec(a) || !sameDim(a, b)) return false;
    return finish(Value::Scalar(dot(a, b)));
  }

  case Op::Cross:
  {
    if (!need(2)) return false;

    Value b = pop(), a = pop();
    if (!needVec(a) || !sameDim(a, b)) return false;
    if (a.n == 2) return finish(Value::Scalar(R(a.v[0] * b.v[1]) - R(a.v[1] * b.v[0])));
    if (a.n != 3) { err = L"cross needs vec2 or vec3"; return false; }

    Value r; r.n = 3;
    r.v[0] = R(a.v[1] * b.v[2]) - R(a.v[2] * b.v[1]);
    r.v[1] = R(a.v[2] * b.v[0]) - R(a.v[0] * b.v[2]);
    r.v[2] = R(a.v[0] * b.v[1]) - R(a.v[1] * b.v[0]);
    return finish(r);
  }

  case Op::Length:
  case Op::LengthSq:
  {
    if (!need(1)) return false;

    Value a = pop();
    return finish(Value::Scalar(op == Op::Length ? length(a) : dot(a, a)));
  }

  case Op::Normalize:
  {
    if (!need(1)) return false;

    Value a = pop();
    const double len = length(a);
    if (len == 0) { err = L"zero-length vector"; return false; }

    for (int i = 0; i < a.n; i++) a.v[i] /= len;
    return finish(a);
  }

  case Op::Distance:
  {
    if (!need(2)) return false;

    Value b = pop(), a = pop();
    if (!sameDim(a, b)) return false;

    for (int i = 0; i < a.n; i++) a.v[i] = R(a.v[i] - b.v[i]);
    return finish(Value::Scalar(length(a)));
  }

  case Op::Lerp:
  {
    // Z = a, Y = b, X = t  ->  a + (b - a) * t. GPU style it's just that formula; otherwise
    // as C++20 std::lerp: exact at t = 0 and 1, and monotonic.
    if (!need(3)) return false;

    Value t = pop(), b = pop(), a = pop();
    int n = std::max(a.n, std::max(b.n, t.n));
    for (const Value* p : { &a, &b, &t })
      if (!p->IsScalar() && p->n != n) { err = L"dimension mismatch"; return false; }
    Value r; r.n = n;
    for (int i = 0; i < n; i++)
    {
      double av = a.v[a.IsScalar() ? 0 : i], bv = b.v[b.IsScalar() ? 0 : i], tv = t.v[t.IsScalar() ? 0 : i];
      if (steps) r.v[i] = av + R(R(bv - av) * tv);
      else if ((av <= 0 && bv >= 0) || (av >= 0 && bv <= 0)) r.v[i] = tv * bv + (1 - tv) * av;
      else if (tv == 1) r.v[i] = bv;
      else
      {
        const double x = av + tv * (bv - av);
        r.v[i] = (tv > 1) == (bv > av) ? std::max(bv, x) : std::min(bv, x);
      }
    }

    return finish(r);
  }

  case Op::Smoothstep:
  {
    // Z = edge0, Y = edge1, X = x  ->  t = saturate((x - edge0) / (edge1 - edge0)), t * t * (3 - 2 * t)
    // (as HLSL smoothstep, component-wise; scalars broadcast)
    if (!need(3)) return false;

    Value x = pop(), e1 = pop(), e0 = pop();
    int n = std::max(e0.n, std::max(e1.n, x.n));
    for (const Value* p : { &e0, &e1, &x })
      if (!p->IsScalar() && p->n != n) { err = L"dimension mismatch"; return false; }
    Value r; r.n = n;
    for (int i = 0; i < n; i++)
    {
      const double a = e0.v[e0.IsScalar() ? 0 : i], b = e1.v[e1.IsScalar() ? 0 : i], xv = x.v[x.IsScalar() ? 0 : i];
      const double d = R(b - a);
      if (d == 0) { err = L"edges are equal"; return false; }
      const double t = std::clamp(R(R(xv - a) / d), 0.0, 1.0);
      r.v[i] = R(R(t * t) * R(3 - R(2 * t)));
    }

    return finish(r);
  }

  case Op::Reflect:
  {
    // Y = incident, X = normal  ->  I - 2 * dot(N, I) * N
    if (!need(2)) return false;

    Value nrm = pop(), inc = pop();
    if (!needVec(inc) || !sameDim(inc, nrm)) return false;

    double d = R(2.0 * dot(nrm, inc));
    for (int i = 0; i < inc.n; i++) inc.v[i] -= R(d * nrm.v[i]);
    return finish(inc);
  }

  case Op::Angle:
  {
    if (!need(2)) return false;

    Value b = pop(), a = pop();
    if (!needVec(a) || !sameDim(a, b)) return false;

    const double la = length(a), lb = length(b);
    if (la == 0 || lb == 0) { err = L"zero-length vector"; return false; }

    // Kahan: 2·atan2(|â − b̂|, |â + b̂|). Accurate also near 0° and 180°, where acos(dot) isn't.
    Value d = a, sum = a;
    for (int i = 0; i < a.n; i++)
    {
      d.v[i] = a.v[i] / la - b.v[i] / lb;
      sum.v[i] = a.v[i] / la + b.v[i] / lb;
    }

    return finish(Value::Scalar(2 * std::atan2(length(d), length(sum)) / toRad));
  }

  case Op::Project:
  {
    // Project Y onto X
    if (!need(2)) return false;

    Value b = pop(), a = pop();
    if (!needVec(a) || !sameDim(a, b)) return false;

    double bb = dot(b, b);
    if (bb == 0) { err = L"zero-length vector"; return false; }

    double k = R(dot(a, b) / bb);
    for (int i = 0; i < b.n; i++) b.v[i] *= k;
    return finish(b);
  }
  }

  err = L"unknown operation";
  return false;
}

// ---------------------------------------------------------------------------
// Formatting / parsing
// ---------------------------------------------------------------------------

// One number as shown in the current view: decimal, integer, hex / bin (raw bits in float modes)
std::wstring Calculator::FormatScalar(double x, bool grouped, int prec) const
{
  if (BitsView())
  {
    // Raw float bits, zero padded to the format width
    const int bits = FloatBits();
    uint64_t u = ToBits(x);
    std::wstring r;
    if (_base == 2)
    {
      // Binary: sign | exponent | mantissa
      const int ebits = FormatOf(_floatMode).ebits;
      for (int i = bits - 1; i >= 0; i--)
      {
        r += ((u >> i) & 1) ? L'1' : L'0';
        if (grouped && (i == bits - 1 || i == bits - 1 - ebits)) r += L' ';
      }

      return r;
    }

    if (_base == kIntBase) return GroupDigits(std::to_wstring(u), grouped);  // unsigned

    for (int i = (bits + 3) / 4 - 1; i >= 0; i--)
    {
      r += L"0123456789ABCDEF"[(u >> (i * 4)) & 15];
      if (grouped && i && i % 4 == 0) r += L' ';
    }

    return r;
  }

  if (std::isnan(x)) return L"NaN";
  if (std::isinf(x)) return x < 0 ? L"-inf" : L"inf";

  if (_base == kIntBase) return GroupDigits(std::to_wstring(ToInt(x)), grouped);    // signed

  if (_base != 10)
  {
    uint64_t u = (uint64_t)ToInt(x);
    if (u == 0) return L"0";

    std::wstring r;
    int count = 0;
    while (u)
    {
      if (grouped && count && count % 4 == 0) r += L' ';
      r += L"0123456789ABCDEF"[u % (uint64_t)_base];
      u /= (uint64_t)_base;
      count++;
    }

    std::reverse(r.begin(), r.end());
    return r;
  }

  if (x == 0) return std::signbit(x) && FloatOn() ? L"-0" : L"0";

  wchar_t buf[64];
  swprintf(buf, sizeof(buf) / sizeof(buf[0]), L"%.*g", prec > 0 ? prec : _options.precision, x);
  std::wstring r = buf;

  // Tidy the exponent: "1e+020" -> "1e20", "1e-07" -> "1e-7"
  size_t e = r.find(L'e');
  if (e != std::wstring::npos)
  {
    std::wstring mant = r.substr(0, e);
    std::wstring ex = r.substr(e + 1);
    bool neg = !ex.empty() && ex[0] == L'-';
    if (!ex.empty() && (ex[0] == L'+' || ex[0] == L'-')) ex.erase(0, 1);
    while (ex.size() > 1 && ex[0] == L'0') ex.erase(0, 1);
    r = mant + L"e" + (neg ? L"-" : L"") + ex;
  }

  return r;
}

// A stack value as shown: scalar, or "(x, y, z)"
std::wstring Calculator::Format(const Value& v, int prec) const
{
  if (v.IsScalar()) return FormatScalar(v.v[0], true, prec);

  std::wstring r = L"(";
  for (int i = 0; i < v.n; i++)
  {
    if (i) r += L",  ";
    r += FormatScalar(v.v[i], true, prec);
  }

  return r + L")";
}

// Shortest text that parses back to exactly v (copy, edit X)
std::wstring Calculator::FormatForCopy(const Value& v, bool decimal) const
{
  auto one = [&](double x) -> std::wstring
  {
    if (_base != 10 && !decimal) return FormatScalar(x, false);
    if (!std::isfinite(x)) return std::isnan(x) ? L"nan" : x < 0 ? L"-inf" : L"inf";

    // Shortest text that gives back x in the current format (f32 0.1 copies as "0.1").
    // An exponent only for very large or small values ("90", not "9e+01").
    const bool expOk = std::fabs(x) >= 1e17 || std::fabs(x) < 1e-4;
    wchar_t buf[64];
    for (int p = 1; p <= 17; p++)
    {
      swprintf(buf, sizeof(buf) / sizeof(buf[0]), L"%.*g", p, x);
      if (Quantize(wcstod(buf, nullptr)) == x && (expOk || !wcschr(buf, L'e'))) break;
    }

    return buf;
  };

  std::wstring r;
  for (int i = 0; i < v.n; i++)
  {
    if (i) r += L", ";
    r += one(v.v[i]);
  }

  return r;
}

// For the clipboard: hex as 0x.., binary as 0b.. and vectors in parentheses, so the text says
// what it is and pastes back the same (ParseText reads all of these)
std::wstring Calculator::FormatForClipboard(const Value& v) const
{
  const wchar_t* prefix = _base == 16 ? L"0x" : _base == 2 ? L"0b" : L"";
  std::wstring r;
  for (int i = 0; i < v.n; i++)
  {
    if (i) r += L", ";
    std::wstring t = FormatForCopy(Value::Scalar(v.v[i]));
    if (*prefix && !t.empty() && t[0] == L'-') r += L"-" + std::wstring(prefix) + t.substr(1);
    else r += prefix + t;
  }

  return v.IsScalar() ? r : L"(" + r + L")";
}

// Pasted text: one item per line; a line's numbers make one value (a vector if 2..4), 0x / 0b prefixes
std::vector<Value> Calculator::ParseText(const std::wstring& textIn) const
{
  // Several lines (a copied stack): each line is one item
  if (textIn.find(L'\n') != std::wstring::npos)
  {
    std::vector<Value> all;
    size_t start = 0;
    while (start <= textIn.size())
    {
      size_t end = textIn.find(L'\n', start);
      if (end == std::wstring::npos) end = textIn.size();
      const std::wstring line = textIn.substr(start, end - start);
      if (line.find_first_not_of(L" \t\r") != std::wstring::npos)
      {
        std::vector<Value> part = ParseText(line);
        all.insert(all.end(), part.begin(), part.end());
      }

      start = end + 1;
    }

    return all;
  }

  // Integers in int/hex/bin are 64-bit two's complement, or raw bit patterns in float modes
  auto fromInt = [&](uint64_t u) { return BitsView() ? FromBits(u) : IntToDouble((int64_t)u); };
  _intNote = nullptr;

  // Accepts things like "1.5", "1, 2, 3", "(1 2 3)", "float3(1, 2, 3)", "0xFF"
  std::wstring text = textIn;
  size_t paren = text.find(L'(');
  if (paren != std::wstring::npos) text = text.substr(paren + 1);

  std::vector<double> nums;
  const wchar_t* p = text.c_str();
  while (*p)
  {
    bool startsNum = iswdigit(*p) || ((*p == L'-' || *p == L'+' || *p == L'.') && (iswdigit(p[1]) || (p[1] == L'.' && iswdigit(p[2]))));
    bool hexDigit = _base == 16 && DigitValue(*p) >= 0;
    if (!startsNum && !hexDigit) { p++; continue; }

    wchar_t* end = nullptr;
    double x;
    const bool neg = *p == L'-';
    const wchar_t* q = p + ((neg || *p == L'+') ? 1 : 0);
    const bool hexPrefix = q[0] == L'0' && (q[1] == L'x' || q[1] == L'X');

    // 0b.. is binary, except in hex where it reads as the hex digits 0B..
    const bool binPrefix = _base != 16 && q[0] == L'0' && (q[1] == L'b' || q[1] == L'B') && (q[2] == L'0' || q[2] == L'1');
    if (hexPrefix || binPrefix)
    {
      x = fromInt(wcstoull(q + 2, &end, hexPrefix ? 16 : 2));
      if (end == q + 2) end = (wchar_t*)p;   // no digits after the prefix
      if (neg) x = -x;
    }
    else if (_base == 10)
      x = wcstod(p, &end);
    else
    {
      x = fromInt(wcstoull(q, &end, Radix()));
      if (neg) x = -x;
    }

    if (end == p) { p++; continue; }

    nums.push_back(x);
    p = end;

    // Skip a float suffix such as "1.0f"
    if (*p == L'f' || *p == L'F') p++;
  }

  std::vector<Value> out;
  if (nums.size() >= 2 && nums.size() <= 4)
  {
    Value v; v.n = (int)nums.size();
    for (int i = 0; i < v.n; i++) v.v[i] = nums[i];
    out.push_back(v);
  }
  else
  {
    for (double x : nums) out.push_back(Value::Scalar(x));
  }

  return out;
}

// Value as exact ini text ("<n> <v>…", round-trip doubles)
std::wstring Calculator::Serialize(const Value& v)
{
  std::wstring r = std::to_wstring(v.n);
  wchar_t buf[64];
  for (int i = 0; i < v.n; i++)
  {
    double x = v.v[i];
    if (std::isnan(x)) r += L" nan";
    else if (std::isinf(x)) r += x < 0 ? L" -inf" : L" inf";
    else { swprintf(buf, sizeof(buf) / sizeof(buf[0]), L" %.17g", x); r += buf; }
  }

  return r;
}

// ... and back
bool Calculator::Deserialize(const std::wstring& s, Value& v)
{
  const wchar_t* p = s.c_str();
  wchar_t* end = nullptr;
  long n = wcstol(p, &end, 10);
  if (end == p || n < 1 || n > 4) return false;

  v = Value();
  v.n = (int)n;
  p = end;
  for (int i = 0; i < v.n; i++)
  {
    v.v[i] = wcstod(p, &end);
    if (end == p) return false;
    p = end;
  }

  return true;
}
