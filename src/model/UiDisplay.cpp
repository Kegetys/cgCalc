// UiModel: the display content (status line, stack lines) and the change cue
#include "UiModel.h"
#include <algorithm>
#include <cmath>

using Value = Calculator::Value;
using DisplayLine = UiModel::DisplayLine;
using DisplayState = UiModel::DisplayState;

// "Change cue": when the shown text changes, it is faded for a moment.
// The modes on the left blink on their own, only when they change. Editing the entry line
// (typing, clicking digits) gives no cue.
static const unsigned long long kBlinkMs = 20;

// Returns true while the text should be drawn faded (and when the redraw that ends it is due)
bool UiModel::Blinking(BlinkState& b, const std::wstring& sig, unsigned long long now, long long& redrawAfterMs,
                       bool allow, bool force)
{
  if (set.changeCue && (force || (b.valid && sig != b.last && allow))) b.until = now + kBlinkMs;
  b.last = sig;
  b.valid = true;
  if (now >= b.until) return false;

  redrawAfterMs = (long long)(b.until - now);
  return true;
}

// A unit vector as far as the display can tell: normalizing it gives the same text (float modes:
// its length is 1 within the format's precision)
static bool IsUnitVectorOf(const Calculator& calc, const Value& v)
{
  if (v.IsScalar()) return false;

  double sq = 0;
  for (int i = 0; i < v.n; i++)
  {
    if (!std::isfinite(v.v[i])) return false;
    sq += v.v[i] * v.v[i];
  }

  if (sq == 0) return false;

  const double len = std::sqrt(sq);
  if (calc.FloatOn())
  {
    // In a float mode the components are already rounded, so normalizing may move one by an ulp
    // (f16 (0.6, 0.8) has a length of 1.0002): the length may be off by the format's epsilon
    double eps = 1;
    while (eps > 1e-17 && calc.Quantize(1 + eps / 2) != 1) eps /= 2;
    return std::fabs(len - 1) <= eps * 1.5;
  }

  Value u = v;
  for (int i = 0; i < u.n; i++) u.v[i] = v.v[i] / len;
  return calc.Format(u) == calc.Format(v);
}

bool UiModel::IsUnitVector(const Value& v) const { return IsUnitVectorOf(calc, v); }

// Everything the display shows, as text: status line, stack lines (formatted, shortened vectors,
// the entry with its cursor) and which parts are faded by the change cue
DisplayState UiModel::GetDisplay(unsigned long long now, int extraLines)
{
  DisplayState ds;

  // Status line: modes on the left, message or stack size on the right
  std::wstring& left = ds.modes;
  left = calc.Degrees() ? L"DEG" : L"RAD";
  if (calc.FloatOn())
  {
    left += L"   ";

    // Float modes are highlighted so they are not forgotten on
    ds.modesHlStart = left.size();
    left += Calculator::FloatModeName(calc.GetFloatMode());
    ds.modesHlLen = left.size() - ds.modesHlStart;
  }

  if (calc.Base() != 10)
  {
    left += calc.FloatOn() ? L" " : L"   ";  // "f32 as HEX" reads as one item

    // Integer math (no float mode, so not just a view of float bits) is highlighted the same way
    if (!calc.FloatOn()) ds.modesHlStart = left.size();
    else left += L"as ";    // a view of the float's bits: "f32 as HEX"
    left += calc.Base() == 16 ? L"HEX" : calc.Base() == 2 ? L"BIN" : L"INT";
    if (!calc.FloatOn()) ds.modesHlLen = left.size() - ds.modesHlStart;
  }

  if (!calc.Message().empty())
  {
    ds.status = calc.Message();
    ds.statusIsError = calc.MessageIsError();
  }
  else
  {
    // The entry being typed is not on the stack yet. With something in memory: "memory: 2   stack: 3"
    const size_t mem = calc.Variables().size();
    ds.status = mem ? L"memory: " + std::to_wstring(mem) + L"   stack: " + std::to_wstring(calc.GetState().stack.size())
                    : L"stack size: " + std::to_wstring(calc.GetState().stack.size());

    // Back in the undo history (redo available): how far
    if (calc.CanRedo()) ds.status = L"undo depth: " + std::to_wstring(calc.RedoCount()) + L"   " + ds.status;

    // A name being typed after '=': what Enter will do (replacing a stored value: in the warning color)
    if (calc.InName())
    {
      const std::wstring& e = calc.GetState().entry;
      const size_t eq = e.find(L'=');
      const bool exists = calc.FindVariable(e.substr(eq + 1)) >= 0;
      Value v;
      const bool zero = eq > 0 && calc.ParseEntry(v) && Calculator::IsStoreZero(v);
      if (eq == 0) ds.status = L"memory recall";
      else if (zero) { ds.status = exists ? L"memory delete" : L"0 is not stored"; ds.statusIsError = exists; }
      else if (exists) { ds.status = L"memory overwrite"; ds.statusIsError = true; }
      else ds.status = L"memory store";
    }
  }

  // 'm' held: only the memory
  ds.memoryOnly = _memViewKey != 0;
  if (ds.memoryOnly)
  {
    const size_t mem = calc.Variables().size();
    ds.status = mem ? L"memory: " + std::to_wstring(mem) : L"memory is empty";
    ds.statusIsError = false;
  }

  // Stack lines, X first
  const int depth = set.ActiveDepth();
  const auto& stack = calc.GetState().stack;
  const bool hasEntry = calc.HasEntry();
  static const wchar_t* names[4] = { L"X:", L"Y:", L"Z:", L"W:" };
  ds.lines.resize((size_t)(depth + (std::max)(0, extraLines)));
  std::wstring valueSig = ds.status;
  for (int level = 0; level < (int)ds.lines.size(); level++)
  {
    DisplayLine& line = ds.lines[(size_t)level];
    line.label = level < 4 ? names[level] : std::to_wstring(level + 1) + L":";

    // Entry line with its cursor; also shown empty on an empty stack, where enter isn't "duplicate"
    line.isEntry = level == 0 && (hasEntry || stack.empty());
    long long idx = hasEntry ? (long long)stack.size() - level : (long long)stack.size() - 1 - level;
    if (hasEntry && level == 0) line.text = calc.GetState().entry;
    else if (idx >= 0 && idx < (long long)stack.size())
    {
      const Value& v = stack[(size_t)idx];
      line.text = calc.Format(v);

      // Integer views show fractions truncated
      if (calc.Base() != 10 && !calc.BitsView())
        for (int i = 0; i < v.n; i++)
          if (std::isfinite(v.v[i]) && v.v[i] != std::trunc(v.v[i])) line.inexact = true;
      if (line.inexact) line.exact = calc.FormatForCopy(v, true);
      if (!line.isEntry && !v.IsScalar())
      {
        if (calc.Base() == 10 && set.vecPrecision < set.precision) line.shortText = calc.Format(v, set.vecPrecision);
        if (calc.BitsView() && calc.Base() == 2) line.bitsVectorN = v.n;

        // A unit vector gets a small ¹ after it: normalizing it wouldn't change what is shown,
        // so float rounding in the last digits doesn't hide one
        if (calc.Base() == 10 && IsUnitVector(v))
        {
          line.text += L'¹';
          if (!line.shortText.empty()) line.shortText += L'¹';
        }
      }
    }

    if (level >= depth) continue;   // (lines past the depth: not part of the change cue)

    valueSig += L'|';
    valueSig += line.text;
  }

  ds.cursorPos = calc.CursorPos();
  ds.stackRows = ds.memoryOnly ? 0 : (std::max)(1, (int)stack.size() + (hasEntry ? 1 : 0));
  ds.memoryGap = ds.memoryOnly ? 0 : set.memoryGap;

  // Memory lines: the value at the precision, then with fewer digits for long names
  for (const Calculator::Variable& var : calc.Variables())
  {
    MemoryLine m;
    m.name = var.name;
    m.texts.push_back(calc.Format(var.v));
    for (int prec : { 8, 6, 4 })
      if (prec < set.precision)
      {
        std::wstring t = calc.Format(var.v, prec);
        if (t != m.texts.back()) m.texts.push_back(t);
      }

    ds.memory.push_back(m);
    valueSig += L'|' + var.name + L'=' + m.texts[0];
  }

  // No cue while the entry is being edited, nor when it is erased without touching the stack.
  // Committing it (Enter, an operation) changes the stack and gives a cue.
  std::wstring stackSig = calc.Message();
  for (size_t i = stack.size() > (size_t)depth ? stack.size() - depth : 0; i < stack.size(); i++)
  {
    stackSig += L'|';
    stackSig += calc.Format(stack[i]);
  }

  const bool cue = !hasEntry && (!_cueHadEntry || stackSig != _lastStackSig);
  _lastStackSig = stackSig;
  _cueHadEntry = hasEntry;
  ds.cueValues = Blinking(_blinkValues, valueSig, now, ds.redrawAfterMs, cue, _cueRequest);
  _cueRequest = false;
  ds.cueModes = Blinking(_blinkModes, left, now, ds.redrawAfterMs);
  return ds;
}
