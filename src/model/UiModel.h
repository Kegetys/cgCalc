// The shared UI model: what the calculator shows and what a key does, with no pixels, fonts or
// platform calls. Filled in step by step from main.cpp (see docs/DESIGN.md).
#pragma once
#include <string>
#include <vector>
#include "Commands.h"
#include "../Calc.h"
#include "../Settings.h"

class UiHost;

class UiModel
{
public:
  // Platform-neutral key codes. Letters and digits are their ASCII upper case letter / digit: the key,
  // not the character it types (so Shift+2 is Key '2' with Shift whatever the keyboard layout gives).
  enum Key : int
  {
    Key_None = 0,
    Key_Back = 8, Key_Tab = 9, Key_Enter = 13, Key_Escape = 27,
    // '0'..'9', 'A'..'Z'
    Key_Left = 0x100, Key_Right, Key_Up, Key_Down, Key_Home, Key_End, Key_Delete,
    Key_NumMul, Key_NumDiv,         // numpad * and /
    Key_Shift, Key_Ctrl, Key_Alt,
    Key_F1 = 0x120,                 // Key_F1 + 0..11: F1..F12
  };

  static int KeyF(int n) { return Key_F1 + n - 1; }

  struct KeyMods { bool shift = false, ctrl = false, alt = false; };

  // A key event as the platform sees it: id tells the physical key (the scan code; 0 = unknown),
  // repeat is set for the key's auto-repeat
  struct KeyPress { unsigned id = 0; bool repeat = false; };

  // What the platform does with a key after the model has seen it.
  // NotHandled: the platform's default handling (system menu, Alt+F4 ...).
  // Handled: done; a character the key also types still goes to OnChar.
  // Swallow: done, and the character the key types must not go to OnChar.
  enum class KeyResult { NotHandled, Handled, Swallow };

  enum Timer { Timer_Hold };

  // One stack line of the display
  struct DisplayLine
  {
    std::wstring label;     // "X:", "Y:", "Z:", "W:", "5:" ...
    std::wstring text;      // the value as shown, the entry being typed, or "" (nothing on this level)
    bool isEntry = false;   // the entry line, with the cursor (also the empty X line of an empty stack)
    bool inexact = false;   // an integer view shows the value truncated: drawn in the warning color
    std::wstring exact;     // the full value of an inexact one, for a tooltip

    // A vector in decimal: the same with fewer digits ("Vector digits"), for when text is too long to
    // be readable; "" when there is no shorter form
    std::wstring shortText;

    // A vector of float bits in binary: its component count (the view may put them on separate lines), else 0
    int bitsVectorN = 0;
  };

  // One memory line ("name: value") of the display
  struct MemoryLine
  {
    std::wstring name;
    std::vector<std::wstring> texts;   // the value with fewer and fewer digits: the view shows the first that fits
  };

  // What the display shows, without geometry
  struct DisplayState
  {
    std::wstring modes;             // status line, left: "DEG   f16 as HEX"
    size_t modesHlStart = 0, modesHlLen = 0;    // the part of modes in the warning color (float mode, integer math)
    std::wstring status;            // status line, right: the message, or "stack size: n"
    bool statusIsError = false;
    std::vector<DisplayLine> lines; // X first
    size_t cursorPos = 0;           // in the entry

    // Memory, oldest first: drawn above the stack, the newest lowest (rows from MemoryFirstRow)
    std::vector<MemoryLine> memory;
    int stackRows = 1;              // rows the stack uses: its levels and the entry (at least X's)
    int memoryGap = 0;              // empty rows always kept between the stack and the memory (Settings::memoryGap)
    bool memoryOnly = false;        // 'm' held: only the memory shown (no stack lines; stackRows 0)

    // Change cue: the text is drawn faded for a moment when it changes
    bool cueValues = false, cueModes = false;
    long long redrawAfterMs = -1;   // >= 0: a cue is on, draw again after this long (when it ends)
  };

  // The engine and the settings: owned by the model, used directly through their own interfaces
  Calculator calc;
  Settings set;

  void SetHost(UiHost* host) { _host = host; }

  static const unsigned kHoldMs = 500;    // holding a function key this long keeps its arguments

  bool Second() const { return _second; }                 // "2nd" toggled on
  bool Shifted() const { return _second || _modHeld; }    // ... or the 2nd key held
  int PageState() const { return (_second ? 1 : 0) | (set.vecPage ? 2 : 0); }   // 2nd = 1, vec = 2

  // X as the display shows it, when not typing (set by the view while drawing; editing X starts from it)
  const std::wstring& ShownX() const { return _shownX; }
  void SetShownX(const std::wstring& text) { _shownX = text; }

  // Keypad rows for the current state, top to bottom: mode rows, two function rows, the enter
  // row, (in hex) the A|B C|D E|F row, and the four digit rows
  void BuildRows(std::vector<std::vector<KeyDef>>& rows) const;
  bool CmdEnabled(int cmd) const;

  // Tooltip text of a command ("" = none)
  std::wstring Describe(int cmd) const;
  std::wstring DescribeOp(Calculator::Op op) const;

  // Short name of a function, shown in the status line when it was done from the keyboard
  static const wchar_t* OpName(Calculator::Op op);

  // The help text (keyboard reference and notes), lines separated by '\n'
  static const wchar_t* HelpText();

  // --- Commands ---
  void DoCommand(int cmd);

  // Long press on C / Ctrl+Backspace, after the clear: back to the starting modes
  void ResetModes();

  // The stack as shown, X last: the number being typed counts as X (the stack moves up one)
  std::vector<Calculator::Value> ShownStack() const;
  void CopyLevel(int level);  // X (0), Y (1) or Z (2)
  void CopyX() { CopyLevel(0); }
  void CopyStack();
  void Paste();
  void CutX();

  // --- Display ---
  // The display content for a frame drawn at nowMs (a millisecond clock). Updates the change cue
  // state, so call it once per drawn frame. extraLines: that many stack lines more than the depth
  // (above it, for a view that scrolls the stack; they are not part of the change cue).
  DisplayState GetDisplay(unsigned long long nowMs, int extraLines = 0);
  bool IsUnitVector(const Calculator::Value& v) const;    // normalizing it would not change the text shown

  // Display row (0 = X) of the newest memory line: at the top of the display when the memory and the
  // stack fit together, else right above the stack (scrolled to); at least 'gap' empty rows above
  // the stack, but no more than the display's free rows (a big gap keeps the memory right above the
  // display, out of view until scrolled to). Memory line i (oldest first) is on row first + (count - 1 - i).
  static int MemoryFirstRow(int memCount, int stackRows, int depth, int gap)
  {
    gap = (std::min)(gap, (std::max)(0, depth - stackRows));
    return (std::max)(stackRows + memCount <= depth ? depth - memCount : stackRows, stackRows + gap);
  }

  // --- Memory ---
  void RecallMemory(size_t i);    // a click on a memory line: its value pushed
  void DeleteMemory(size_t i);
  void StoreRegister(const std::wstring& name);     // STO: X under the name
  void RecallRegister(const std::wstring& name);    // RCL: the value stored under the name pushed
  void ClearMemory();

  // --- Keyboard ---
  KeyResult OnKeyDown(int key, KeyMods mods, KeyPress kp);
  KeyResult OnKeyUp(int key, KeyPress kp);
  KeyResult OnChar(wchar_t ch, KeyMods mods, KeyPress kp);
  void OnFocusLost();
  int CharToCmd(wchar_t ch, bool shift) const;

  // --- Pointer (mouse, touch) on a key ---
  void PressKey(int cmd);         // pressed down on a key
  void SecondOffAfterClick();     // the pointer was released
  void PressEnded();              // the press is over (released, or taken away)

  // The hold timer fired. pointerDown: a key is still pressed with the pointer; pointerOnKey: the
  // pointer is on that key
  void OnHoldTimer(bool pointerDown, bool pointerOnKey);

private:
  UiHost* _host = nullptr;
  bool _second = false;
  bool _modHeld = false;      // the configured 2nd key (Shift/Alt/Ctrl) is held
  bool _cueRequest = false;   // the display gives the change cue at the next draw
  std::wstring _shownX;

  // A key clicked with the mouse: 2nd (when it doesn't stay on) goes off only when the button is
  // released, so the keys don't change under a held key
  bool _mouseCmd = false, _secondOffOnRelease = false;

  // Keyboard key (KeyPress id) of the function being held: its auto-repeat is ignored, and the hold
  // timer runs until it's released. 0 = none.
  unsigned _heldKey = 0;
  unsigned _memViewKey = 0;       // the key ('m') held to show only the memory, 0 if none
  bool _holdReset = false;     // the pointer is holding C: reset the modes when the hold timer fires

  // Change cue state: the text last shown, and until when it is faded
  struct BlinkState
  {
    std::wstring last;
    unsigned long long until = 0;
    bool valid = false;
  };

  BlinkState _blinkValues, _blinkModes;
  std::wstring _lastStackSig;
  bool _cueHadEntry = false;   // the entry was being typed at the last frame
  bool Blinking(BlinkState& b, const std::wstring& sig, unsigned long long now, long long& redrawAfterMs,
                bool allow = true, bool force = false);

  void KeyCommand(int cmd, KeyPress kp);
  void Changed();               // state changed outside DoCommand: save and draw
  void NameKeyOp(int cmd);

  // R↑ / R↓ swapped when rolling is inverted (as if a cursor moved over the stack)
  Calculator::Op RollKeyOp(Calculator::Op op) const;
  int ModKey() const;
};

// What the model needs from the platform
class UiHost
{
public:
  virtual void Redraw() = 0;
  virtual void ScheduleSave() = 0;                // save the state soon (it changed)
  virtual void StartTimer(UiModel::Timer t, unsigned ms) = 0;   // one shot: calls the model's OnTimer
  virtual void StopTimer(UiModel::Timer t) = 0;
  virtual void Flash(int cmd) = 0;                // a key used from the keyboard: show it pressed for a moment
  virtual void OpenSettings() = 0;
  virtual void ShowHelp() = 0;
  virtual void SetClipboardText(const std::wstring& s) = 0;  // lines end with '\n'
  virtual bool GetClipboardText(std::wstring& s) = 0;        // false: the clipboard could not be read
protected:
  ~UiHost() = default;
};
