// Commands and keypad rows shared by every front end (no pixels, no platform)
#pragma once
#include <string>
#include "../Calc.h"

// ---------------------------------------------------------------------------
// Commands
// ---------------------------------------------------------------------------

enum : int
{
  C_None = 0,
  C_Digit = 1,            // C_Digit + 0..15
  C_Dot = 20, C_Enter, C_Neg, C_Eex, C_Back, C_Undo, C_Redo,
  C_Second, C_VecPage, C_Angle, C_Settings,
  C_BaseDec, C_BaseInt, C_BaseHex, C_BaseBin,
  C_Logo,
  C_F8, C_F16, C_BF16, C_F32, C_F64,      // IEEE float modes, same order as FloatMode
  C_Op = 100,             // C_Op + Op
};
#define OPC(o) (C_Op + (int)Calculator::Op::o)

enum ButtonStyle { S_Fn, S_Num, S_Op, S_Accent, S_Danger, S_Logo, S_Gap };  // S_Gap: empty space, no button

// One key of a keypad row: what it does and how it looks, but not where it is
struct KeyDef
{
  std::wstring label;
  int cmd;
  int style;
  float weight;
  bool active;
  bool shifted = false;   // function changed by 2nd: drawn in the 2nd color

  // Optional second command: the key is split in two, cmd on the left, cmd2 on the right
  int cmd2 = 0;
  const wchar_t* label2 = nullptr;
};
