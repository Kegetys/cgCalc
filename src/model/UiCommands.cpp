// UiModel: commands, the keyboard mapping, the pointer press / hold logic and the clipboard items
#include "UiModel.h"
#include <cwctype>
#include <cwchar>

using Value = Calculator::Value;
using Op = Calculator::Op;
using FloatMode = Calculator::FloatMode;
using KeyMods = UiModel::KeyMods;
using KeyPress = UiModel::KeyPress;
using KeyResult = UiModel::KeyResult;

// ---------------------------------------------------------------------------
// Commands
// ---------------------------------------------------------------------------

// Run a command (key, menu, keyboard): typing, an operation, or a mode / page toggle
void UiModel::DoCommand(int cmd)
{
  if (cmd == C_None || cmd == C_Logo || !CmdEnabled(cmd)) return;

  const bool hadEntry = calc.HasEntry();
  const std::wstring msgBefore = calc.MessageIsError() ? calc.Message() : L"";

  bool keepShift = false;
  if (cmd >= C_Digit && cmd < C_Digit + 16)
  {
    calc.TypeChar(L"0123456789ABCDEF"[cmd - C_Digit]);
    keepShift = true;
  }
  else if (cmd >= C_Op)
  {
    calc.Execute(RollKeyOp((Op)(cmd - C_Op)));
  }
  else switch (cmd)
  {
  case C_Dot:   calc.TypeChar(L'.'); keepShift = true; break;
  case C_Enter: calc.Enter(); break;
  case C_Neg:   calc.ChangeSign(); keepShift = true; break;
  case C_Eex:   calc.Eex(); keepShift = true; break;
  case C_Back:  calc.Backspace(); keepShift = true; break;
  case C_Undo:  calc.Undo(); break;
  case C_Redo:  calc.Redo(); break;
  case C_Second: _second = !_second; keepShift = true; break;
  case C_VecPage: set.vecPage = !set.vecPage; break;
  case C_Angle: calc.SetDegrees(!calc.Degrees()); break;
  case C_Settings:
    if (!set.stickySecond) _second = false;
    _host->Redraw();
    _host->OpenSettings();
    break;

  case C_BaseDec: case C_BaseInt: case C_BaseHex: case C_BaseBin:
  {
    static const int bases[] = { 10, Calculator::kIntBase, 16, 2 };
    int nb = bases[cmd - C_BaseDec];
    if (nb == calc.Base()) nb = 10;     // int / hex / bin again: back to decimal
    if (nb != calc.Base())
    {
      if (calc.HasEntry()) calc.Enter();
      calc.SetBase(nb);
    }
    break;
  }

  case C_F8: case C_F16: case C_BF16: case C_F32: case C_F64:
  {
    FloatMode m = (FloatMode)((int)FloatMode::F8 + (cmd - C_F8));
    calc.SetFloatMode(calc.GetFloatMode() == m ? FloatMode::Off : m);
    break;
  }
  }

  if (!keepShift && !set.stickySecond)
  {
    if (_mouseCmd) _secondOffOnRelease = _second;
    else _second = false;
  }

  // Change cue: commands that act on the stack, and every error. Typing and editing the entry,
  // and pure UI toggles (2nd, vec, DEG/RAD) give none.
  const bool editsEntry = (cmd >= C_Digit && cmd < C_Digit + 16) || cmd == C_Dot || cmd == C_Eex ||
                          ((cmd == C_Neg || cmd == C_Back) && hadEntry);
  const bool uiOnly = cmd == C_Second || cmd == C_VecPage || cmd == C_Angle || cmd == C_Settings;

  // (an error left on screen while typing on doesn't cue every digit, only a new error does)
  const bool error = calc.MessageIsError() && !calc.Message().empty();
  if ((!editsEntry && !uiOnly) || (error && (!editsEntry || calc.Message() != msgBefore))) _cueRequest = true;
  _host->ScheduleSave();
  _host->Redraw();
}

Op UiModel::RollKeyOp(Op op) const
{
  if (!set.invertRoll || (op != Op::RollUp && op != Op::RollDown)) return op;
  return op == Op::RollUp ? Op::RollDown : Op::RollUp;
}

void UiModel::Changed()
{
  _host->ScheduleSave();
  _host->Redraw();
}

// ---------------------------------------------------------------------------
// Memory
// ---------------------------------------------------------------------------

void UiModel::RecallMemory(size_t i)
{
  calc.ClearCanKeepArgs();
  if (calc.RecallVariable(i)) _cueRequest = true;
  Changed();
}

void UiModel::StoreRegister(const std::wstring& name)
{
  calc.ClearCanKeepArgs();
  calc.StoreX(name);
  Changed();
}

void UiModel::RecallRegister(const std::wstring& name)
{
  calc.ClearCanKeepArgs();
  const int i = calc.FindVariable(name);
  if (i < 0) calc.SetMessage(L"no variable " + name, true);
  else if (calc.RecallVariable((size_t)i)) _cueRequest = true;
  Changed();
}

void UiModel::DeleteMemory(size_t i)
{
  calc.DeleteVariable(i);
  calc.ClearMessage();
  Changed();
}

void UiModel::ClearMemory()
{
  calc.ClearVariables(true);     // (an undo step: undo brings the memory back)
  calc.SetMessage(L"memory cleared");
  Changed();
}

// Hold C / Ctrl+Backspace: back to dec, no float mode, no vec / 2nd page, memory cleared
// (The clear's undo step has the base and float mode, so undo brings them back too.)
void UiModel::ResetModes()
{
  Calculator::Modes modes = calc.GetModes();
  modes.base = 10;
  modes.fmode = FloatMode::Off;
  calc.SetModes(modes);
  calc.ClearVariables();
  set.vecPage = false;
  _second = false;
  _secondOffOnRelease = false;
  calc.SetMessage(L"reset");
  _host->ScheduleSave();
  _host->Redraw();
}

// A function done from the keyboard: name it in the status line (unless the function left a message of its own)
void UiModel::NameKeyOp(int cmd)
{
  if (cmd < C_Op || !calc.Message().empty()) return;

  calc.SetMessage(OpName(RollKeyOp((Op)(cmd - C_Op))));
  _host->Redraw();
}

// ---------------------------------------------------------------------------
// Clipboard items
// ---------------------------------------------------------------------------

// The stack with the entry being typed as X (what the display shows)
std::vector<Value> UiModel::ShownStack() const
{
  std::vector<Value> items = calc.GetState().stack;
  Value v;
  if (calc.HasEntry() && calc.ParseEntry(v)) items.push_back(v);
  return items;
}

// Copy X (0), Y (1) or Z (2)
void UiModel::CopyLevel(int level)
{
  const std::vector<Value> items = ShownStack();
  if ((size_t)level >= items.size()) return;

  _host->SetClipboardText(calc.FormatForClipboard(items[items.size() - 1 - level]));
  calc.SetMessage(level == 0 ? L"copied" : level == 1 ? L"copied Y" : L"copied Z");
}

// The whole stack, one item per line, X last (Paste reads it back the same way)
void UiModel::CopyStack()
{
  const std::vector<Value> items = ShownStack();
  if (items.empty()) return;

  std::wstring s;
  for (const Value& v : items) s += calc.FormatForClipboard(v) + L"\n";
  _host->SetClipboardText(s);
  calc.SetMessage(L"copied " + std::to_wstring(items.size()) + (items.size() == 1 ? L" item" : L" items"));
}

// Clipboard text pushed as values (one undo step)
void UiModel::Paste()
{
  std::wstring text;
  if (!_host->GetClipboardText(text)) return;

  calc.PushValues(calc.ParseText(text));
  _cueRequest = true;
}

// Ctrl+X: copy X, then drop it (one undo step: the drop)
void UiModel::CutX()
{
  if (ShownStack().empty()) return;

  CopyX();
  _host->Flash(OPC(Drop));
  DoCommand(OPC(Drop));
  calc.SetMessage(L"cut");
  _host->Redraw();
}

// ---------------------------------------------------------------------------
// Keyboard
// ---------------------------------------------------------------------------

// The command for a typed character (C_None: not a key of ours)
int UiModel::CharToCmd(wchar_t ch, bool shiftDown) const
{
  if (ch >= L'0' && ch <= L'9') return C_Digit + (ch - L'0');

  if (calc.Base() == 16)
  {
    if (ch >= L'a' && ch <= L'f') return C_Digit + 10 + (ch - L'a');
    if (ch >= L'A' && ch <= L'F') return C_Digit + 10 + (ch - L'A');
  }

  if (iswalpha(ch))
  {
    // Letters go by the Shift key, not by the case of the character, so Caps Lock changes nothing.
    // Shift + letter: vector functions. With 2nd (toggled, or its key held): the 2nd functions,
    // as on the keys (with Shift as the 2nd key, s c t l stay 2nd functions).
    const wchar_t c = (wchar_t)towlower(ch);
    const bool sh2 = Shifted();
    bool shift = shiftDown;
    if (shift && set.modKey == MK_Shift && wcschr(L"sctl", c)) shift = false;
    if (shift)
    {
      switch (c)
      {
      case L'd': return OPC(Dot);
      case L'x': return OPC(Cross);
      case L'l': return OPC(Length);
      case L'n': return OPC(Normalize);
      case L'r': return OPC(Reflect);
      case L'p': return OPC(Project);
      case L'a': return OPC(Angle);
      case L'i': return OPC(Lerp);
      case L'm': return OPC(Distance);
      case L'u': return OPC(Saturate);
      case L'q': return OPC(Sq);
      case L'e': return C_Eex;
      case L'f': return OPC(Floor);
      case L'v': return C_VecPage;
      }

      return C_None;
    }

    switch (c)
    {
    case L'e': return C_Eex;
    case L'n': return C_Neg;
    case L'p': return OPC(Pi);
    case L'q': return OPC(Sqrt);
    case L'r': return OPC(Inv);
    case L'f': return OPC(Floor);
    case L's': return sh2 ? OPC(ASin) : OPC(Sin);
    case L'c': return sh2 ? OPC(ACos) : OPC(Cos);
    case L't': return sh2 ? OPC(ATan) : OPC(Tan);
    case L'l': return sh2 ? OPC(Log10) : OPC(Ln);
    case L'v': return C_VecPage;

    // Number bases (in hex, b and d are digits: x, or x again, gets out of hex)
    case L'd': return C_BaseDec;
    case L'i': return C_BaseInt;
    case L'x': return C_BaseHex;
    case L'b': return C_BaseBin;
    }

    return C_None;
  }

  switch (ch)
  {
  case L'.': case L',': return C_Dot;
  case L'\r': return C_Enter;
  case L'\b': return C_Back;
  case L'\t': return OPC(Swap);
  case L'+': return OPC(Add);
  case L'-': return OPC(Sub);
  case L'*': return OPC(Mul);
  case L'/': return OPC(Div);
  case L'^': return OPC(Pow);
  case L'%': return OPC(Mod);
  case L'&': return OPC(And);
  case L'|': return OPC(Or);
  case L'~': return OPC(Not);

  // < and > as on the keys: min / max in decimal, shifts in int / hex / bin
  case L'<': return calc.Base() == 10 ? OPC(Min) : OPC(Shl);
  case L'>': return calc.Base() == 10 ? OPC(Max) : OPC(Shr);
  }

  return C_None;
}

// The configured "hold for 2nd" key, Key_None if off
int UiModel::ModKey() const
{
  switch (set.modKey)
  {
  case MK_Shift: return Key_Shift;
  case MK_Alt:   return Key_Alt;
  case MK_Ctrl:  return Key_Ctrl;
  }

  return Key_None;
}

// F9 / F10 / F11 / F12: f8 / f16 / f32 / f64, Shift+F10: bf16 (also when its key is hidden)
static int FloatKeyCmd(int key, bool shift)
{
  if (key == UiModel::KeyF(9)) return C_F8;
  if (key == UiModel::KeyF(10)) return shift ? C_BF16 : C_F16;
  if (key == UiModel::KeyF(11)) return C_F32;
  if (key == UiModel::KeyF(12)) return C_F64;
  return C_None;
}

// A command from the keyboard. A function key held down doesn't repeat: holding it keeps its
// arguments instead (as with the mouse). Digits, backspace etc. repeat as usual.
void UiModel::KeyCommand(int cmd, KeyPress kp)
{
  if (kp.repeat && _heldKey && kp.id == _heldKey) return;

  calc.ClearCanKeepArgs();
  _host->Flash(cmd);
  DoCommand(cmd);
  NameKeyOp(cmd);
  _heldKey = calc.CanKeepArgs() ? kp.id : 0;
  if (_heldKey) _host->StartTimer(Timer_Hold, kHoldMs);
}

// Keys that aren't characters (and Ctrl / Alt / Shift combinations); characters come through OnChar
KeyResult UiModel::OnKeyDown(int key, KeyMods mods, KeyPress kp)
{
  // Typing a name ("=width"): keys only type its characters (through OnChar). Esc, F1 and the Ctrl
  // shortcuts work as usual; the 2nd modifier isn't held (Shift gives capitals).
  if (calc.InName() && !mods.ctrl && key != Key_Escape && key != KeyF(1)) return KeyResult::Handled;

  const int modKey = ModKey();
  if (modKey && key == modKey)
  {
    if (!_modHeld) { _modHeld = true; _host->Redraw(); }
    return KeyResult::Handled;
  }

  // F10 (on Windows a system key; Alt+F10 is left to the system)
  if (key == KeyF(10) && !mods.alt)
  {
    _host->Flash(FloatKeyCmd(key, mods.shift));
    DoCommand(FloatKeyCmd(key, mods.shift));
    return KeyResult::Handled;
  }

  if (mods.alt && !mods.ctrl)
  {
    // Alt+X / Y / Z / W or Alt+1 / 2 / 3 / 4: take a vector component
    int comp = -1;
    switch (key)
    {
    case 'X': case '1': comp = 0; break;
    case 'Y': case '2': comp = 1; break;
    case 'Z': case '3': comp = 2; break;
    case 'W': case '4': comp = 3; break;
    }

    if (comp < 0) return KeyResult::NotHandled;     // Alt+F4, Alt+Space ...

    KeyCommand(OPC(CompX) + comp, kp);
    return KeyResult::Swallow;
  }

  if (mods.ctrl)
  {
    // (Ctrl+Alt is AltGr on many layouts: its characters still come through OnChar)
    switch (key)
    {
    case 'Z': DoCommand(mods.shift ? C_Redo : C_Undo); break;
    case 'Y': DoCommand(C_Redo); break;
    case 'C': if (mods.shift) CopyStack(); else CopyX(); _host->Redraw(); break;
    case 'X': CutX(); break;
    case Key_Back:
      // Ctrl+Backspace: clear and reset the modes
      _host->Flash(OPC(Clear));
      DoCommand(OPC(Clear));
      ResetModes();
      break;

    case 'V': Paste(); _host->ScheduleSave(); _host->Redraw(); break;
    }

    return KeyResult::Handled;
  }

  // Shift+1 / 2 / 3 / 4: split / vec2 / vec3 / vec4 (by the key, whatever character the layout gives it)
  if (mods.shift && key >= '1' && key <= '4')
  {
    KeyCommand(key == '1' ? OPC(Split) : OPC(Vec2) + (key - '2'), kp);
    return KeyResult::Swallow;
  }

  switch (key)
  {
  case Key_Delete:
    // In the middle of the entry: the character right of the cursor. At its end: drop X
    if (calc.DeleteRight()) { _host->ScheduleSave(); _host->Redraw(); return KeyResult::Handled; }

    _host->Flash(OPC(Drop)); DoCommand(OPC(Drop)); NameKeyOp(OPC(Drop));
    return KeyResult::Handled;

  case Key_Left: case Key_Right: case Key_Home: case Key_End:
    if (!calc.HasEntry())
    {
      // Nothing typed: Left (or Home) starts editing X, like clicking it
      if (key == Key_Left || key == Key_Home)
      {
        calc.EditX(_shownX);
        if (key == Key_Home) calc.CursorHome();
      }
    }
    else if (key == Key_Left) calc.MoveCursor(-1);
    else if (key == Key_Right) calc.MoveCursor(+1);
    else if (key == Key_Home) calc.CursorHome();
    else calc.CursorEnd();
    _host->ScheduleSave();
    _host->Redraw();
    return KeyResult::Handled;

  case Key_Up: _host->Flash(OPC(RollUp)); DoCommand(OPC(RollUp)); NameKeyOp(OPC(RollUp)); return KeyResult::Handled;
  case Key_Down: _host->Flash(OPC(RollDown)); DoCommand(OPC(RollDown)); NameKeyOp(OPC(RollDown)); return KeyResult::Handled;
  case Key_Back:
    // Shift+Backspace: clear
    if (mods.shift) { KeyCommand(OPC(Clear), kp); return KeyResult::Swallow; }
    break;

  case Key_NumMul: case Key_NumDiv:
    // Shift + numpad * / : dot / cross
    if (mods.shift) { KeyCommand(key == Key_NumMul ? OPC(Dot) : OPC(Cross), kp); return KeyResult::Swallow; }
    break;

  case Key_Tab:
    // Shift+Tab: LASTx (Tab alone is x⇄y, through OnChar)
    if (mods.shift) { KeyCommand(OPC(LastX), kp); return KeyResult::Swallow; }
    break;

  case Key_Escape:
    if (_second) _second = false;
    else calc.CancelEntry();
    calc.ClearMessage();
    _host->Redraw();
    return KeyResult::Handled;
  }

  if (key == KeyF(1)) { _host->ShowHelp(); return KeyResult::Handled; }

  // F2 2nd, F3 vec, F4 deg/rad, F5-F8 dec/int/hex/bin (Alt+F4 still closes: Alt keys are handled above)
  if (key >= KeyF(2) && key <= KeyF(8))
  {
    static const int cmds[] = { C_Second, C_VecPage, C_Angle, C_BaseDec, C_BaseInt, C_BaseHex, C_BaseBin };
    const int cmd = cmds[key - KeyF(2)];
    _host->Flash(cmd);
    DoCommand(cmd);
    return KeyResult::Handled;
  }

  if (key == KeyF(9) || key == KeyF(11) || key == KeyF(12))
  {
    _host->Flash(FloatKeyCmd(key, mods.shift));
    DoCommand(FloatKeyCmd(key, mods.shift));
    return KeyResult::Handled;
  }

  return KeyResult::NotHandled;
}

// A held function key or the 2nd modifier released
KeyResult UiModel::OnKeyUp(int key, KeyPress kp)
{
  if (_heldKey && kp.id == _heldKey) { _heldKey = 0; _host->StopTimer(Timer_Hold); }
  if (_memViewKey && kp.id == _memViewKey) { _memViewKey = 0; _host->Redraw(); }
  const int modKey = ModKey();
  if (modKey && key == modKey)
  {
    if (_modHeld) { _modHeld = false; _host->Redraw(); }
    if (key == Key_Alt) return KeyResult::Handled;  // don't let Alt activate the system menu
  }

  return KeyResult::NotHandled;
}

// A typed character: digits, operators, letter shortcuts
KeyResult UiModel::OnChar(wchar_t ch, KeyMods mods, KeyPress kp)
{
  // '=' at the end of the entry starts a name; then the characters go to it (operators do nothing)
  if (calc.InName() || (ch == L'=' && !mods.ctrl))
  {
    if (ch == L'\r') KeyCommand(C_Enter, kp);
    else if (ch == L'\b') DoCommand(C_Back);
    else if (calc.TypeNameChar(ch)) Changed();
    return KeyResult::Handled;
  }

  if (mods.alt && !mods.ctrl)
  {
    // With Alt as the 2nd key, Alt+key works like the plain key (Alt+Space still opens the system menu)
    if (set.modKey != MK_Alt || ch == L' ') return KeyResult::NotHandled;

    int cmd = CharToCmd(ch, mods.shift);
    if (cmd != C_None) KeyCommand(cmd, kp);
    return KeyResult::Handled;
  }

  if (ch < 32 && ch != L'\r' && ch != L'\b' && ch != L'\t') return KeyResult::Handled;

  // A vector typed in parentheses: "(1, 2, 3)" (in it ',' goes to the next component, not the decimal point)
  const bool parenVector = !calc.GetState().entry.empty() && calc.GetState().entry[0] == L'(';
  if (ch == L'(' || ch == L')' || (ch == L',' && parenVector))
  {
    if (calc.TypeVectorChar(ch)) Changed();
    return KeyResult::Handled;
  }

  if (ch == L'-' && parenVector && calc.TypeVectorChar(ch)) { Changed(); return KeyResult::Handled; }

  // 'm' held down: the display shows only the memory until it is released
  if ((ch == L'm' || ch == L'M') && !mods.shift && kp.id)
  {
    if (!_memViewKey) { _memViewKey = kp.id; _host->Redraw(); }
    return KeyResult::Handled;
  }

  int cmd = CharToCmd(ch, mods.shift);

  // '-' right after the 'e' of an exponent is its sign, not subtraction
  // (in decimal only: in hex 'e' is a digit)
  if (ch == L'-' && calc.Base() == 10 && calc.HasEntry() && calc.GetState().entry.back() == L'e') cmd = C_Neg;

  // '-' with the cursor inside the entry (not at its end): the sign there, as ± (not subtraction)
  if (ch == L'-' && calc.HasEntry() && calc.GetState().cursorFromEnd > 0) cmd = C_Neg;
  if (cmd != C_None) KeyCommand(cmd, kp);
  return KeyResult::Handled;
}

// Window lost focus: no key is held any more
void UiModel::OnFocusLost()
{
  if (_heldKey) { _heldKey = 0; _host->StopTimer(Timer_Hold); }
  if (_modHeld) { _modHeld = false; _host->Redraw(); }
  if (_memViewKey) { _memViewKey = 0; _host->Redraw(); }
}

// ---------------------------------------------------------------------------
// Pointer press and hold
// ---------------------------------------------------------------------------

// A key pressed with the mouse or a finger; starts the hold timer when holding it does something
void UiModel::PressKey(int cmd)
{
  // Keys clicked while typing a name: Enter stores / recalls and ← deletes its last character, as
  // on the keyboard; any other key drops the name first (the number stays)
  if (cmd != C_Enter && cmd != C_Back) calc.CancelName();
  calc.ClearCanKeepArgs();
  _heldKey = 0;
  _mouseCmd = true;
  DoCommand(cmd);
  _mouseCmd = false;

  // A function: held down, it also puts its arguments back under the result
  // C held down: also reset the modes
  _holdReset = cmd == OPC(Clear);
  if (calc.CanKeepArgs() || _holdReset) _host->StartTimer(Timer_Hold, kHoldMs);
}

// Non-sticky 2nd: turned off when the click that used it ends
void UiModel::SecondOffAfterClick()
{
  if (!_secondOffOnRelease) return;

  _secondOffOnRelease = false;
  if (_second) { _second = false; _host->Redraw(); }
}

// The pointer left the key or was lifted
void UiModel::PressEnded()
{
  _host->StopTimer(Timer_Hold);
  SecondOffAfterClick();
}

// The hold time passed: keep the arguments, or reset the modes (C)
void UiModel::OnHoldTimer(bool pointerDown, bool pointerOnKey)
{
  // Still held (the keyboard key, or the pointer on the same key): the arguments go back under the result
  const bool held = _heldKey || (pointerDown && pointerOnKey);
  if (_holdReset)
  {
    _holdReset = false;
    if (held && pointerDown) ResetModes();
  }
  else if (held && calc.KeepArguments())
  {
    _cueRequest = true;
    _host->ScheduleSave();
    _host->Redraw();
  }
}
