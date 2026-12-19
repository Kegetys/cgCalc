// cgCalc - RPN calculator engine
#pragma once
#include <cstdint>
#include <string>
#include <vector>

class Calculator
{
public:
  // A stack value: a scalar (n == 1) or a 2..4 component vector.
  struct Value
  {
    int n = 1;
    double v[4] = { 0, 0, 0, 0 };

    static Value Scalar(double x) { Value r; r.n = 1; r.v[0] = x; return r; }
    bool IsScalar() const { return n == 1; }
  };

  enum class Op
  {
    // Arithmetic (component-wise, scalars broadcast to vectors)
    Add, Sub, Mul, Div, Pow, Root, Mod, Min, Max, Atan2,
    // Unary (component-wise)
    Neg, Inv, Sq, Cube, Sqrt, Cbrt, Exp, Ln, Exp10, Log10, Exp2, Log2,
    Sin, Cos, Tan, ASin, ACos, ATan, Floor, Ceil, Round, Trunc, Frac, Saturate,
    // Integer / bitwise
    And, Or, Xor, Not, Shl, Shr, Rol, Ror,
    ShlN, ShrN, ByteSwap, PopCount, Clz, AlignUp,
    // Stack
    Swap, Drop, Dup, RollDown, RollUp, Clear, Pi, LastX,
    // Vector
    Vec2, Vec3, Vec4, Split, CompX, CompY, CompZ, CompW,
    Dot, Cross, Length, LengthSq, Normalize, Distance, Lerp, Reflect, Angle, Project, Smoothstep,
    // Stack (menu only)
    Flip,
  };

  // IEEE float emulation. Off = plain double math with error checking.
  enum class FloatMode { Off, F8, F16, BF16, F32, F64 };

  // Everything that undo/redo restores.
  struct State
  {
    std::vector<Value> stack;   // back() is X
    std::wstring entry;         // number being typed, empty when not typing
    size_t cursorFromEnd = 0;   // entry characters right of the cursor (0: the cursor is at the end)
    Value lastX;                // X before the last function (LASTx)
    bool hasLastX = false;
    bool cleared = false;       // made by clearing a non-empty stack (undo history is trimmed at these)
    bool editedX = false;       // the entry is X moved in for editing (storing it to memory puts it back)
    unsigned memClear = 0;      // the memory clear this state comes after (see ClearVariables)
  };

  // The calculator's modes (saved with the state)
  struct Modes
  {
    bool degrees = true;
    int base = 10;              // see Calculator::Base()
    FloatMode fmode = FloatMode::Off;
  };

  // Settings the engine itself uses
  struct Options
  {
    int precision = 10;         // significant digits shown
    bool rollAll = true;        // R↓ / R↑ rotate the whole stack (else RollDepth() levels)
    bool roundSteps = false;    // float modes: round each intermediate step of multi-step ops, like a GPU
  };

  // State (stack, entry, LASTx): changed only through the functions below
  const State& GetState() const { return _st; }
  // Loading saved state: the stack replaced, no undo step
  void SetStack(std::vector<Value> stack) { _st.stack = std::move(stack); }

  // Modes
  // View: 10 = decimal, kIntBase = decimal integers, 16 or 2. Everything but 10 shows 64-bit
  // two's complement integers (raw bits in float modes).
  static constexpr int kIntBase = 1;
  int Base() const { return _base; }
  void SetBase(int base) { _base = base; }
  int Radix() const { return _base == kIntBase ? 10 : _base; }   // digit base of the view
  bool Degrees() const { return _degrees; }
  void SetDegrees(bool degrees) { _degrees = degrees; }
  FloatMode GetFloatMode() const { return _floatMode; }
  Modes GetModes() const { return { _degrees, _base, _floatMode }; }
  // Modes set as they are: no rounding, no undo step (loading state, resetting after a clear)
  void SetModes(const Modes& m) { _degrees = m.degrees; _base = m.base; _floatMode = m.fmode; }

  // Settings
  const Options& GetOptions() const { return _options; }
  void SetOptions(const Options& o) { _options = o; }
  int RollDepth() const { return _rollDepth; }
  void SetRollDepth(int depth) { _rollDepth = depth; }   // follows the layout's stack lines

  // Status line message: the last error or note
  const std::wstring& Message() const { return _message; }
  bool MessageIsError() const { return _messageIsError; }
  void SetMessage(const std::wstring& text, bool isError = false) { _message = text; _messageIsError = isError; }
  void ClearMessage() { _message.clear(); }

  // Entry editing
  bool TypeChar(wchar_t c);   // digit in current base or '.'
  bool TypeVectorChar(wchar_t c);   // '(' starts a typed vector, ',' next component, ')' closes it
  void Eex();
  void ChangeSign();
  void Backspace();           // character left of the cursor (nothing typed: drop X)
  bool DeleteRight();         // character right of the cursor; false if the cursor is at the end
  void CancelEntry();         // throw away the whole entry (Esc)
  void MoveCursor(int dir);   // -1 / +1 one character, skipping the ", " between vector components
  void CursorHome() { _st.cursorFromEnd = _st.entry.size(); }
  void CursorEnd() { _st.cursorFromEnd = 0; }
  size_t CursorPos() const { return _st.entry.size() - (std::min)(_st.cursorFromEnd, _st.entry.size()); }
  void Enter();               // push the entry (nothing typed: duplicate X)
  bool HasEntry() const { return !_st.entry.empty(); }
  bool CanRollEntryDigit(size_t i) const;
  bool RollEntryDigit(size_t i, int dir);  // +1 / -1 one digit of the entry, no carry

  bool Execute(Op op);        // run an operation (commits the entry first); false + message on error
  // The last Execute was a function that took arguments from the stack (cleared by a command that
  // doesn't execute one)
  bool CanKeepArgs() const { return _canKeepArgs; }
  void ClearCanKeepArgs() { _canKeepArgs = false; }

  // After such a function: its arguments go back under the result(s), as they were (one
  // argument: = LASTx, x⇄y), in the same undo step
  bool KeepArguments();
  bool PushValues(std::vector<Value> vals);   // push pasted values (quantized), one undo step
  bool ParseEntry(Value& out) const;          // the entry line as a value; false if it doesn't parse
  bool ParseNumber(const std::wstring& text, Value& out) const;  // number in the current base / float view

  // Move X into the entry line for editing. 'shown' is X as displayed; that text is used
  // (minus spaces) when it gives back exactly X.
  bool EditX(const std::wstring& shown);

  // Memory: named values. Typing '=' at the end of the entry starts a name ("1.5=width"); Enter then
  // stores the number under that name instead of pushing it. With no number ("=width"), Enter pushes
  // the stored value. Names are compared without case. The memory is not part of the undo history,
  // except for clearing it: that only hides it, and undo brings it back, until something is stored
  // or deleted (then it is cleared for good). It is saved as cleared.
  struct Variable { std::wstring name; Value v; };
  const std::vector<Variable>& Variables() const;     // oldest first (empty while cleared)
  void SetVariables(std::vector<Variable> vars) { _vars = std::move(vars); _pendingClear = 0; }
  int FindVariable(const std::wstring& name) const;   // -1 if there is none
  bool RecallVariable(size_t i);      // push its value (one undo step; a name being typed is dropped)
  void DeleteVariable(size_t i);
  bool StoreX(const std::wstring& name);   // X under the name (a number being typed is pushed first); 0 deletes it
  void ClearVariables(bool undoStep = false);   // hidden until undone (undoStep: an undo step of its own)
  bool InName() const { return _st.entry.find(L'=') != std::wstring::npos; }   // a name is being typed
  static bool IsStoreZero(const Value& v);   // storing this deletes the name instead
  bool TypeNameChar(wchar_t c);       // '=' (at the end of the entry) or a character of the name
  void CancelName();                  // the name typed so far goes away (the number stays)
  static bool IsNameChar(wchar_t c);
  static constexpr size_t kMaxNameLen = 16;

  // IEEE float mode. Changing it rounds the whole stack (undoable).
  void SetFloatMode(FloatMode m);
  bool FloatOn() const { return _floatMode != FloatMode::Off; }
  bool BitsView() const { return FloatOn() && _base != 10; }   // int/hex/bin show raw float bits
  int FloatBits() const;              // bit width of the float format (8..64)
  double Quantize(double x) const;    // x rounded to the float format (round to nearest even)
  uint64_t ToBits(double x) const;    // the format's bit pattern of x (low FloatBits() bits)
  double FromBits(uint64_t u) const;  // ... and back
  static const wchar_t* FloatModeName(FloatMode m);

  void Undo();
  void Redo();
  bool CanUndo() const { return !_undo.empty(); }
  bool CanRedo() const { return !_redo.empty(); }
  size_t RedoCount() const { return _redo.size(); }    // how many steps back in the undo history

  // LASTx back in the undo history (redo available) is TAKEx: X is taken from here, everything is
  // redone, and X is pushed on the newest stack. One undo step (undo removes the pushed X).
  bool TakeX();

  // Formatting / parsing
  // prec: significant digits for decimal numbers, 0 = precision
  std::wstring Format(const Value& v, int prec = 0) const;
  std::wstring FormatScalar(double x, bool grouped = true, int prec = 0) const;
  std::wstring FormatForCopy(const Value& v, bool decimal = false) const;   // decimal: as in dec, whatever the view
  std::wstring FormatForClipboard(const Value& v) const;          // 0x / 0b prefixes, vectors in ( )
  std::vector<Value> ParseText(const std::wstring& text) const;   // pasted text, in the current base

  // Persistence helpers
  static std::wstring Serialize(const Value& v);
  static bool Deserialize(const std::wstring& s, Value& v);

private:
  State _st;
  std::vector<Variable> _vars;
  unsigned _pendingClear = 0, _clearCount = 0;    // the memory clear that undo can still take back (0: none)
  bool MemoryHidden() const { return _pendingClear && _st.memClear == _pendingClear; }
  void MemoryChanging();              // before a store or delete: a hidden (cleared) memory is cleared for good
  void StoreOrRecall();               // Enter with a name typed
  bool _degrees = true;
  int _base = 10;
  FloatMode _floatMode = FloatMode::Off;
  Options _options;
  int _rollDepth = 4;
  std::wstring _message;
  bool _messageIsError = false;
  bool _canKeepArgs = false;

  // Undo steps also keep the float mode (switching it rounds the stack) and the base an entry was typed in
  struct UndoStep { State st; FloatMode fmode; int base; };
  void Restore(UndoStep&& u);
  std::vector<UndoStep> _undo, _redo;

  void EntryErased();
  void Checkpoint();          // undo step for a change that can't fail
  bool Begin();               // undo step + commit the entry; false (nothing changed) if the entry is invalid
  void Rollback();            // undo a failed change since Begin(), keeping the redo history
  void TrimUndoAtClear();     // after a clear: forget the history before the second-to-last earlier clear
  bool CommitEntry();
  size_t QuantizeStack(size_t from = 0);  // items from..top; returns how many changed
  bool Apply(Op op, std::wstring& err);
  void SetError(const std::wstring& e) { SetMessage(e, true); }

  // Why an operation gave inf / NaN (or failed with a domain error outside float modes)
  std::wstring ExplainNonFinite(Op op, const Value& x, const Value* y) const;

  // Why rounding a value to the float format changed it to inf / NaN / zero; empty if it didn't
  std::wstring NoChangeNote(const Value& x, const Value* y) const;
  std::wstring QuantizeNote(double raw, double q) const;
  std::wstring _entryNote;     // QuantizeNote of the last committed entry
  bool _entryRounded = false;  // the last committed entry wasn't exact in the float format
  std::wstring RoundedEntryNote() const;

  // int / hex / bin values are doubles: integers past 2^53 lose low bits. Set when that (or a
  // 64-bit overflow) happens, shown as a warning.
  mutable const wchar_t* _intNote = nullptr;
  size_t _argsTaken = 0;           // stack items the last Apply consumed
  size_t _lastSizeBefore = 0;      // stack size before it
  std::vector<Value> _lastArgs;    // ...and their values, bottom first (for KeepArguments)
  std::wstring _remainderNote;     // integer ÷ that didn't divide evenly: "remainder: …"
  double IntToDouble(int64_t i) const;
};
