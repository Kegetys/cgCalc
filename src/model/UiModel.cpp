#include "UiModel.h"
#include "../version.h"

using Op = Calculator::Op;
using FloatMode = Calculator::FloatMode;

// ---------------------------------------------------------------------------
// Keypad definition
// ---------------------------------------------------------------------------

// A key: its label, command, color style, width (in columns) and on / off state
static KeyDef K(const wchar_t* label, int cmd, int style = S_Fn, float weight = 1.f, bool active = false)
{
  return KeyDef{ label, cmd, style, weight, active };
}

// The keypad for the current modes and pages, top row first (the platforms lay it out)
void UiModel::BuildRows(std::vector<std::vector<KeyDef>>& rows) const
{
  const bool sh = Shifted();
  const int base = calc.Base();

  rows.push_back({
    K(L"cgCalc", C_Logo, S_Logo, 1.7f),
    K(L"2nd", C_Second, S_Fn, 1, sh),
    K(L"vec", C_VecPage, S_Fn, 1, set.vecPage),
    K(calc.Degrees() ? L"DEG" : L"RAD", C_Angle),
    K(L"⚙", C_Settings),
  });

  if (!sh)
  {
    rows.push_back({
      K(L"dec", C_BaseDec, S_Fn, 1, base == 10),
      K(L"int", C_BaseInt, S_Fn, 1, base == Calculator::kIntBase),
      K(L"hex", C_BaseHex, S_Fn, 1, base == 16),
      K(L"bin", C_BaseBin, S_Fn, 1, base == 2),
    });
  }
  else
  {
    const FloatMode fm = calc.GetFloatMode();
    std::vector<KeyDef> row = {
      K(L"f8", C_F8, S_Fn, 1, fm == FloatMode::F8),
      K(L"f16", C_F16, S_Fn, 1, fm == FloatMode::F16),
      K(L"f32", C_F32, S_Fn, 1, fm == FloatMode::F32),
      K(L"f64", C_F64, S_Fn, 1, fm == FloatMode::F64),
    };

    if (set.showBF16) row.insert(row.begin() + 2, K(L"bf16", C_BF16, S_Fn, 1, fm == FloatMode::BF16));
    rows.push_back(row);
  }

  // Two function rows whose content depends on the active page
  if (set.vecPage)
  {
    if (!sh)
    {
      rows.push_back({ K(L"vec2", OPC(Vec2), S_Op), K(L"vec3", OPC(Vec3), S_Op), K(L"vec4", OPC(Vec4), S_Op),
                       K(L"split", OPC(Split)), K(L"dot", OPC(Dot)), K(L"cross", OPC(Cross)) });
      rows.push_back({ K(L"|v|", OPC(Length)), K(L"norm", OPC(Normalize)), K(L"dist", OPC(Distance)),
                       K(L"lerp", OPC(Lerp)), K(L"refl", OPC(Reflect)), K(L"∠", OPC(Angle)) });
    }
    else
    {
      rows.push_back({ K(L".x", OPC(CompX)), K(L".y", OPC(CompY)), K(L".z", OPC(CompZ)),
                       K(L".w", OPC(CompW)), K(L"min", OPC(Min)), K(L"max", OPC(Max)) });
      rows.push_back({ K(L"|v|²", OPC(LengthSq)), K(L"proj", OPC(Project)), K(L"sat", OPC(Saturate)),
                       K(L"smstep", OPC(Smoothstep)), K(L"floor", OPC(Floor)), K(L"frac", OPC(Frac)) });
    }
  }
  else if (base != 10)
  {
    // int, hex and bin: bit functions, the same with and without 2nd
    // (hex digits have their own row over the digit keys)
    rows.push_back({ K(L"mod", OPC(Mod)), K(L"trunc", OPC(Trunc)), K(L"bswap", OPC(ByteSwap)),
                     K(L"popc", OPC(PopCount)), K(L"clz", OPC(Clz)), K(L"align", OPC(AlignUp)) });
    rows.push_back({ K(L"AND", OPC(And)), K(L"OR", OPC(Or)), K(L"XOR", OPC(Xor)),
                     K(L"NOT", OPC(Not)), K(L"«", OPC(Shl)), K(L"»", OPC(Shr)) });
  }
  else
  {
    if (!sh)
    {
      rows.push_back({ K(L"mod", OPC(Mod)), K(L"floor", OPC(Floor)), K(L"eˣ", OPC(Exp)),
                       K(L"10ˣ", OPC(Exp10)), K(L"yˣ", OPC(Pow)), K(L"1/x", OPC(Inv)) });
      rows.push_back({ K(L"√x", OPC(Sqrt)), K(L"x²", OPC(Sq)), K(L"2ˣ", OPC(Exp2)),
                       K(L"sin", OPC(Sin)), K(L"cos", OPC(Cos)), K(L"tan", OPC(Tan)) });
    }
    else
    {
      rows.push_back({ K(L"round", OPC(Round)), K(L"ceil", OPC(Ceil)), K(L"ln", OPC(Ln)),
                       K(L"log", OPC(Log10)), K(L"log₂", OPC(Log2)), K(L"ˣ√y", OPC(Root)) });
      rows.push_back({ K(L"∛x", OPC(Cbrt)), K(L"x³", OPC(Cube)), K(L"atan2", OPC(Atan2)),
                       K(L"asin", OPC(ASin)), K(L"acos", OPC(ACos)), K(L"atan", OPC(ATan)) });
    }
  }

  const float lw = 1.2f;  // left column and digit width relative to operator column

  // With nothing typed, Enter duplicates X: say so on the key
  const bool dup = !calc.HasEntry() && !calc.GetState().stack.empty();
  rows.push_back({ K(dup ? L"duplicate" : L"enter", C_Enter, S_Accent, 2.f), K(L"EE", C_Eex), K(L"±", C_Neg),
                   calc.CanRedo() ? K(L"TAKEx", OPC(LastX), S_Accent) : K(L"LASTx", OPC(LastX)), K(L"⌫", C_Back, S_Danger) });
  KeyDef roll = K(L"↑", OPC(RollUp), S_Fn, lw);
  roll.cmd2 = OPC(RollDown);
  roll.label2 = L"↓";
  KeyDef undo = K(L"↶", C_Undo, S_Accent, lw);
  undo.cmd2 = C_Redo;
  undo.label2 = L"↷";
  static const wchar_t* const kDigits[] = { L"0", L"1", L"2", L"3", L"4", L"5", L"6", L"7", L"8", L"9" };
  auto digit = [&](int d) { return K(kDigits[d], C_Digit + d, S_Num, lw); };
  if (base == 16)
  {
    // Hex: four rows like the other modes. The . and π row gives way to split A|B C|D E|F keys
    // on top, and 0 takes the place of C (Shift+Backspace still clears).
    auto hexPair = [&](int d, const wchar_t* a, const wchar_t* b)
    {
      KeyDef k = K(a, C_Digit + d, S_Num, lw);
      k.cmd2 = C_Digit + d + 1;
      k.label2 = b;
      return k;
    };

    rows.push_back({ roll, hexPair(10, L"A", L"B"), hexPair(12, L"C", L"D"), hexPair(14, L"E", L"F"), K(L"÷", OPC(Div), S_Op) });
    rows.push_back({ K(L"x⇄y", OPC(Swap), S_Fn, lw), digit(7), digit(8), digit(9), K(L"×", OPC(Mul), S_Op) });
    rows.push_back({ undo, digit(4), digit(5), digit(6), K(L"−", OPC(Sub), S_Op) });
    rows.push_back({ digit(0), digit(1), digit(2), digit(3), K(L"+", OPC(Add), S_Op) });
  }
  else
  {
    rows.push_back({ roll, digit(7), digit(8), digit(9), K(L"÷", OPC(Div), S_Op) });
    rows.push_back({ K(L"x⇄y", OPC(Swap), S_Fn, lw), digit(4), digit(5), digit(6), K(L"×", OPC(Mul), S_Op) });
    rows.push_back({ undo, digit(1), digit(2), digit(3), K(L"−", OPC(Sub), S_Op) });
    rows.push_back({ K(L"C", OPC(Clear), S_Danger, lw), digit(0), K(L".", C_Dot, S_Num, lw),
                     K(L"π", OPC(Pi), S_Num, lw), K(L"+", OPC(Add), S_Op) });
  }

  // Rows 1..3 change with 2nd: their (non-toggled) function buttons get the 2nd color
  // (not the bit rows of int / hex / bin, which are the same with and without 2nd)
  const bool bitRowsFixed = !set.vecPage && base != 10;
  if (sh)
    for (size_t r = 1; r <= 3; r++)
      for (KeyDef& k : rows[r])
        if (k.style == S_Fn && !k.active && !(r >= 2 && bitRowsFixed)) k.shifted = true;

  // The vector page replaces the two function rows: their function keys get the 2nd color too
  if (set.vecPage)
    for (size_t r = 2; r <= 3; r++)
      for (KeyDef& k : rows[r])
        if (k.style == S_Fn) k.shifted = true;
}

// Whether a key can be used now (digits past the base, . EE π outside decimal: greyed out)
bool UiModel::CmdEnabled(int cmd) const
{
  if (cmd >= C_Digit && cmd < C_Digit + 16) return cmd - C_Digit < calc.Radix();
  if (cmd == C_Dot || cmd == C_Eex || cmd == OPC(Pi)) return calc.Base() == 10;
  return cmd != C_Logo && cmd != C_None;
}

// ---------------------------------------------------------------------------
// Tooltips and names
// ---------------------------------------------------------------------------

// Tooltip text of an operation's key (some depend on the modes and settings)
std::wstring UiModel::DescribeOp(Op op) const
{
  const wchar_t* perComp = L"\nVectors: per component, a scalar is broadcast.";
  const std::wstring angle = calc.Degrees() ? L"degrees" : L"radians";
  switch (op)
  {
  case Op::Add: return std::wstring(L"Add\nY + X") + perComp;
  case Op::Sub: return std::wstring(L"Subtract\nY − X") + perComp;
  case Op::Mul: return std::wstring(L"Multiply\nY × X") + perComp;
  case Op::Div:
    if (calc.Base() != 10 && !calc.FloatOn())
      return std::wstring(L"Integer divide (truncates)\nY ÷ X; a remainder other than 0 is shown above the stack\n(it has the sign of Y, unlike mod)") + perComp;
    return std::wstring(L"Divide\nY ÷ X") + perComp;

  case Op::Pow: return std::wstring(L"Power\nY ^ X  (keyboard: ^)") + perComp;
  case Op::Root: return std::wstring(L"X-th root of Y\nY ^ (1/X)") + perComp;
  case Op::Mod: return std::wstring(L"Modulo\nY mod X (result has the sign of X)  (keyboard: %)") + perComp;
  case Op::Min: return std::wstring(L"Minimum\nmin(Y, X)  (keyboard: < in decimal)") + perComp;
  case Op::Max: return std::wstring(L"Maximum\nmax(Y, X)  (keyboard: > in decimal)") + perComp;
  case Op::Neg: return L"Change sign\nX → −X";
  case Op::Inv: return L"Reciprocal\nX → 1/X  (keyboard: r)";
  case Op::Sq: return L"Square\nX → X²  (keyboard: Shift+Q)";
  case Op::Cube: return L"Cube\nX → X³";
  case Op::Sqrt: return L"Square root\nX → √X  (keyboard: q)";
  case Op::Cbrt: return L"Cube root\nX → ∛X";
  case Op::Exp: return L"Natural exponential\nX → e^X";
  case Op::Ln: return L"Natural logarithm\nX → ln X  (keyboard: l)";
  case Op::Exp10: return L"Power of ten\nX → 10^X";
  case Op::Log10: return L"Base-10 logarithm\nX → log₁₀ X  (keyboard: 2nd + l)";
  case Op::Exp2: return L"Power of two\nX → 2^X";
  case Op::Log2: return L"Base-2 logarithm\nX → log₂ X";
  case Op::Sin: return L"Sine, X in " + angle + L"\nX → sin X  (keyboard: s)";
  case Op::Cos: return L"Cosine, X in " + angle + L"\nX → cos X  (keyboard: c)";
  case Op::Tan: return L"Tangent, X in " + angle + L"\nX → tan X  (keyboard: t)";
  case Op::ASin: return L"Arc sine, result in " + angle + L"\nX → asin X  (keyboard: 2nd + s)";
  case Op::ACos: return L"Arc cosine, result in " + angle + L"\nX → acos X  (keyboard: 2nd + c)";
  case Op::ATan: return L"Arc tangent, result in " + angle + L"\nX → atan X  (keyboard: 2nd + t)";
  case Op::Atan2: return L"Two-argument arc tangent, result in " + angle + L"\nY, X → atan2(Y, X)  (angle of the point (X, Y))" + perComp;
  case Op::Floor: return L"Floor (round down)\nX → floor(X)  (keyboard: f)";
  case Op::Trunc: return L"Truncate (round toward zero)\nX → trunc(X): drops the fraction, so X is the integer shown";
  case Op::Ceil: return L"Ceiling (round up)\nX → ceil(X)";
  case Op::Round: return L"Round to nearest, halves to even (like HLSL round)\n2.5 → 2, 3.5 → 4";
  case Op::Frac: return L"Fractional part\nX → X − floor(X)";
  case Op::Saturate: return L"Saturate (clamp to 0..1)\nX → saturate(X)  (keyboard: Shift+U)";
  case Op::And: return L"Bitwise AND\nY & X  (keyboard: &)";
  case Op::Or: return L"Bitwise OR\nY | X  (keyboard: |)";
  case Op::Xor: return L"Bitwise XOR\nY ^ X";
  case Op::Not: return L"Bitwise NOT\nX → ~X  (keyboard: ~)";
  case Op::Shl: return L"Shift left by one bit\nX → X << 1  (keyboard: < in int / hex / bin)";
  case Op::Shr: return L"Logical shift right by one bit\nX → X >> 1  (keyboard: > in int / hex / bin)";
  case Op::Rol: return L"Rotate left by one bit\nThe top bit wraps around to bit 0 (64 bits, or the float format's width)";
  case Op::Ror: return L"Rotate right by one bit\nBit 0 wraps around to the top bit (64 bits, or the float format's width)";
  case Op::ShlN: return L"Shift left by X bits\nY, X → Y << X";
  case Op::ShrN: return L"Shift right by X bits (logical)\nY, X → Y >> X";
  case Op::ByteSwap: return L"Byte swap (change endianness)\nX → X with its bytes reversed (64 bits, or the float format's width)";
  case Op::PopCount: return L"Population count\nX → number of 1 bits in X";
  case Op::Clz: return L"Count leading zeros\nX → number of 0 bits above the highest 1 bit (64 bits, or the float format's width)";
  case Op::AlignUp: return L"Align up\nY, X → Y rounded up to a multiple of X";
  case Op::Swap: return L"Swap X and Y  (keyboard: Tab)";
  case Op::Drop: return L"Drop X  (keyboard: Del)";
  case Op::Dup: return L"Duplicate X";
  case Op::RollDown:
  case Op::RollUp:
  {
    // Inverted rolling: the ↓ key (and Down) rolls up, the ↑ key rolls down
    const bool down = RollKeyOp(op) == Op::RollDown;
    std::wstring t = down ? L"Roll down (R↓) " : L"Roll up (R↑) ";
    t += set.rollAll ? L"the whole stack\n" : L"the visible stack lines\n";
    t += down ? (set.rollAll ? L"X moves to the top of the stack, the rest move down" : L"X moves to the top line, the rest move down")
              : (set.rollAll ? L"The top of the stack moves to X, the rest move up" : L"The top line moves to X, the rest move up");

    // (the Down key does what the ↓ key does)
    return t + ((op == Op::RollDown) ? L"  (keyboard: Down)" : L"  (keyboard: Up)");
  }

  case Op::LastX:
    if (calc.CanRedo())
      return L"Take X: take X from this point of the undo history back to the newest stack\n(redoes everything, then pushes X; undo takes it away)\nKeyboard: Shift+Tab";
    return L"Last X: push the X argument of the last function again\nE.g. after 5 √x, LASTx gives 5 back.\nKeyboard: Shift+Tab";

  case Op::Clear: return L"Clear the whole stack  (keyboard: Shift+Backspace)\nHold (or Ctrl+Backspace) to also reset the modes: dec, no float mode, vec and 2nd off";
  case Op::Flip: return L"Turn the whole stack upside down";
  case Op::Pi: return L"Push π  (keyboard: p)";
  case Op::Vec2: return L"Build a vec2\nY, X → (Y, X)\nItems can also be smaller vectors.\nKeyboard: Shift+2";
  case Op::Vec3: return L"Build a vec3\nZ, Y, X → (Z, Y, X)\nItems can also be smaller vectors: vec2 + scalar works.\nKeyboard: Shift+3";
  case Op::Vec4: return L"Build a vec4\nW, Z, Y, X → (W, Z, Y, X)\nItems can also be smaller vectors: vec3 + scalar = float4(v, w).\nKeyboard: Shift+4";
  case Op::Split: return L"Split a vector into its components\n(x, y, z) → x, y, z  (keyboard: Shift+1)";
  case Op::CompX: return L"Take the x component\nvector → v.x  (keyboard: Alt+X / Alt+1)";
  case Op::CompY: return L"Take the y component\nvector → v.y  (keyboard: Alt+Y / Alt+2)";
  case Op::CompZ: return L"Take the z component\nvector → v.z  (keyboard: Alt+Z / Alt+3)";
  case Op::CompW: return L"Take the w component\nvector → v.w  (keyboard: Alt+W / Alt+4)";
  case Op::Dot: return L"Dot product\nY · X  (two vectors of the same size)\nKeyboard: Shift+D, or Shift + numpad *";
  case Op::Cross: return L"Cross product\nY × X  (vec3, or vec2 giving a scalar)\nKeyboard: Shift+X, or Shift + numpad /";
  case Op::Length: return L"Vector length\nX → |X|  (keyboard: Shift+L)";
  case Op::LengthSq: return L"Squared vector length\nX → dot(X, X)";
  case Op::Normalize: return L"Normalize\nX → X / |X|  (keyboard: Shift+N)";
  case Op::Distance: return L"Distance between two points\nY, X → |Y − X|  (keyboard: Shift+M)";
  case Op::Lerp: return L"Linear interpolation\nZ = a, Y = b, X = t → a + (b − a)·t\nt can be a scalar or a vector.\nKeyboard: Shift+I";
  case Op::Reflect: return L"Reflect\nY = incident, X = normal → Y − 2·dot(X, Y)·X\nThe normal should be normalized.\nKeyboard: Shift+R";
  case Op::Angle: return L"Angle between two vectors, in " + angle + L"\nY, X → angle  (keyboard: Shift+A)";
  case Op::Project: return L"Project Y onto X\nY, X → X·dot(Y, X)/dot(X, X)  (keyboard: Shift+P)";
  case Op::Smoothstep: return L"Smoothstep (as in HLSL)\nZ = edge0, Y = edge1, X = x → t²·(3 − 2t),\nt = saturate((x − edge0)/(edge1 − edge0))\nComponent-wise; scalars broadcast.";
  }

  return L"";
}

// Tooltip text of any key
std::wstring UiModel::Describe(int cmd) const
{
  if (cmd >= C_Op) return DescribeOp((Op)(cmd - C_Op));

  if (cmd >= C_Digit + 10 && cmd < C_Digit + 16)
    return std::wstring(L"Hex digit ") + L"ABCDEF"[cmd - C_Digit - 10] + L" (" + std::to_wstring(cmd - C_Digit) + L")";

  if (cmd >= C_Digit && cmd < C_Digit + 10) return L"";

  switch (cmd)
  {
  case C_Dot: return L"";
  case C_Enter: return L"Push the typed number onto the stack\nWith nothing typed: duplicate X";
  case C_Neg: return L"Change sign of the typed number (or its exponent), or of X\nKeyboard: n";
  case C_Eex: return L"Type an exponent: 1.5 EE 3 = 1.5e3\nKeyboard: e";
  case C_Back: return L"Delete the last typed digit\nWith nothing typed: drop X";
  case C_Undo: return L"Undo (Ctrl+Z), unlimited";
  case C_Redo: return L"Redo (Ctrl+Y)";
  case C_Second:
    if (set.modKey == MK_Off) return L"Alternate functions for the next key\nKeyboard: F2";
    return std::wstring(L"Alternate functions for the next key\nKeyboard: F2, or hold ") + kModKeyNames[set.modKey] + L" for the same effect.";

  case C_VecPage: return L"Vector functions page\nKeyboard: v or F3";
  case C_Angle: return L"Angle unit for trigonometry: degrees or radians\nKeyboard: F4";
  case C_Settings: return L"Settings and theme editor";
  case C_Logo: return L"Keys and help (F1)";
  case C_BaseDec: return L"Show numbers in decimal\nKeyboard: d (not in hex) or F5";
  case C_BaseHex: return L"Show numbers in hexadecimal (64-bit two's complement)\nIn IEEE float modes: shows the raw bits\nPress again for decimal\nKeyboard: x or F7";
  case C_BaseInt: return L"Show numbers as decimal integers (64-bit, signed)\n÷ truncates, + − × wrap around\nIn IEEE float modes: shows the raw bits as an unsigned integer\nPress again for decimal\nKeyboard: i or F6";
  case C_BaseBin: return L"Show numbers in binary\nIn IEEE float modes: shows sign | exponent | mantissa bits\nPress again for decimal\nKeyboard: b (not in hex) or F8";
  }

  std::wstring tail = L"\nEvery result is rounded to this format, with inf and NaN as on hardware.\n"
            L"Use hex/bin to see the bits. Click again to go back to normal math.";
  switch (cmd)
  {
  case C_F8:   return L"FP8 E4M3: 1 sign, 4 exponent, 3 mantissa bits\nNo infinity, max 448" + tail + L"\nKeyboard: F9";
  case C_F16:  return L"IEEE half: 1 sign, 5 exponent, 10 mantissa bits" + tail + L"\nKeyboard: F10";
  case C_BF16: return L"bfloat16: 1 sign, 8 exponent, 7 mantissa bits" + tail + L"\nKeyboard: Shift+F10";
  case C_F32:  return L"IEEE single (float): 1 sign, 8 exponent, 23 mantissa bits" + tail + L"\nKeyboard: F11";
  case C_F64:  return L"IEEE double: 1 sign, 11 exponent, 52 mantissa bits" + tail + L"\nKeyboard: F12";
  }

  return L"";
}

// Short name of an operation, for the status line after a keyboard shortcut
const wchar_t* UiModel::OpName(Op op)
{
  switch (op)
  {
  case Op::Add: return L"+"; case Op::Sub: return L"−"; case Op::Mul: return L"×"; case Op::Div: return L"÷";
  case Op::Pow: return L"yˣ"; case Op::Root: return L"ˣ√y"; case Op::Mod: return L"mod";
  case Op::Min: return L"min"; case Op::Max: return L"max"; case Op::Atan2: return L"atan2";
  case Op::Neg: return L"±"; case Op::Inv: return L"1/x"; case Op::Sq: return L"x²"; case Op::Cube: return L"x³";
  case Op::Sqrt: return L"√x"; case Op::Cbrt: return L"∛x"; case Op::Exp: return L"eˣ"; case Op::Ln: return L"ln";
  case Op::Exp10: return L"10ˣ"; case Op::Log10: return L"log"; case Op::Exp2: return L"2ˣ"; case Op::Log2: return L"log₂";
  case Op::Sin: return L"sin"; case Op::Cos: return L"cos"; case Op::Tan: return L"tan";
  case Op::ASin: return L"asin"; case Op::ACos: return L"acos"; case Op::ATan: return L"atan";
  case Op::Floor: return L"floor"; case Op::Ceil: return L"ceil"; case Op::Round: return L"round";
  case Op::Trunc: return L"trunc"; case Op::Frac: return L"frac"; case Op::Saturate: return L"saturate";
  case Op::And: return L"AND"; case Op::Or: return L"OR"; case Op::Xor: return L"XOR"; case Op::Not: return L"NOT";
  case Op::Shl: return L"«"; case Op::Shr: return L"»"; case Op::Rol: return L"ROL"; case Op::Ror: return L"ROR";
  case Op::ShlN: return L"y«x"; case Op::ShrN: return L"y»x"; case Op::ByteSwap: return L"bswap";
  case Op::PopCount: return L"popc"; case Op::Clz: return L"clz"; case Op::AlignUp: return L"align";
  case Op::Swap: return L"x⇄y"; case Op::Drop: return L"drop"; case Op::Dup: return L"duplicate";
  case Op::RollDown: return L"R↓"; case Op::RollUp: return L"R↑"; case Op::Clear: return L"clear";
  case Op::Pi: return L"π"; case Op::LastX: return L"LASTx";
  case Op::Vec2: return L"vec2"; case Op::Vec3: return L"vec3"; case Op::Vec4: return L"vec4"; case Op::Split: return L"split";
  case Op::CompX: return L".x"; case Op::CompY: return L".y"; case Op::CompZ: return L".z"; case Op::CompW: return L".w";
  case Op::Dot: return L"dot"; case Op::Cross: return L"cross"; case Op::Length: return L"|v|"; case Op::LengthSq: return L"|v|²";
  case Op::Normalize: return L"normalize"; case Op::Distance: return L"distance"; case Op::Lerp: return L"lerp";
  case Op::Reflect: return L"reflect"; case Op::Angle: return L"angle"; case Op::Project: return L"project";
  case Op::Smoothstep: return L"smoothstep";
  case Op::Flip: return L"flip stack";
  }

  return L"";
}

// The keyboard reference and notes (F1, logo click)
const wchar_t* UiModel::HelpText()
{
  return
    CGCALC_BYLINE_W L"\n\n"
    L"Keyboard\n"
    L"  0-9 .            digits (A-F in hex mode)\n"
    L"  Enter            push number / duplicate X\n"
    L"  Backspace        delete digit left of the cursor / drop X\n"
    L"  Left / Right     move the cursor (Left with nothing typed: edit X)\n"
    L"  Home / End       cursor to the start / end\n"
    L"  Shift+Backspace  clear the stack\n"
    L"  Ctrl+Backspace   clear and reset the modes (also: hold C)\n"
    L"  Del              delete digit right of the cursor / drop X\n"
    L"  Esc              cancel entry\n"
    L"  + - * / ^        arithmetic, power\n"
    L"  n                change sign\n"
    L"  e                exponent (EE)\n"
    L"  Tab / Shift+Tab  swap X and Y / LASTx\n"
    L"  Up / Down        roll the stack up / down\n"
    L"  s c t            sin cos tan (with 2nd: asin acos atan)\n"
    L"  q r l p          sqrt  1/x  ln (with 2nd: log)  pi\n"
    L"  Shift+Q          x²\n"
    L"  % f              mod floor\n"
    L"  & | ~            and or not\n"
    L"  < >              min max (int / hex / bin: shl shr)\n"
    L"  v                vector page\n"
    L"  Shift+1          split a vector\n"
    L"  Shift+2 / 3 / 4  vec2 / vec3 / vec4\n"
    L"  Alt+X Y Z W      .x .y .z .w (or Alt+1 / 2 / 3 / 4)\n"
    L"  Shift+D / X      dot / cross (or Shift + numpad * / )\n"
    L"  Shift+L / N      length / normalize\n"
    L"  Shift+M / A      distance / angle\n"
    L"  Shift+I R P U    lerp / reflect / project / saturate\n"
    L"  F2 F3 F4         2nd / vec / deg-rad\n"
    L"  F5 F6 F7 F8      dec int hex bin\n"
    L"  F9 F10 F11 F12   f8 f16 f32 f64 (Shift+F10: bf16)\n"
    L"  d i x b          dec / int / hex / bin (in hex, b and d are digits)\n"
    L"  Ctrl+Z / Ctrl+Y  undo / redo (unlimited)\n"
    L"  Ctrl+C / Ctrl+V  copy X / paste (\"1, 2, 3\" pastes a vec3)\n"
    L"  Ctrl+X           copy X and drop it\n"
    L"  Ctrl+Shift+C     copy the whole stack\n"
    L"  A function done from the keyboard is named in the status line.\n\n"
    L"Memory\n"
    L"  1.5=width Enter  store the number as width (Left first: X itself)\n"
    L"  =width Enter     push the stored value (or click its line)\n"
    L"  hold m           show only the memory\n"
    L"  Right-click a memory line to delete it; holding C clears the memory.\n\n"
    L"Holding a key\n"
    L"  Hold a function key (+, √x, sin, normalize, vec3, ...) for half a second,\n"
    L"  with the mouse or on the keyboard: its arguments go back under the result,\n"
    L"  e.g. Y X + held gives Y X Y+X. Undo takes back both at once.\n"
    L"  Hold C: clear and also reset the modes (dec, no float mode, vec and 2nd off)\n"
    L"  and clear the memory.\n\n"
    L"Vectors\n"
    L"  vec2/3/4 build a vector from the stack. Items can be scalars or\n"
    L"  smaller vectors, like float4(v.xyz, 1) in HLSL.\n"
    L"  Arithmetic and functions work per component; scalars broadcast.\n"
    L"  lerp: Z=a Y=b X=t    refl: Y=incident X=normal\n"
    L"  smstep (2nd): Z=edge0 Y=edge1 X=x, as HLSL smoothstep\n"
    L"  proj: Y projected onto X    ∠: angle between Y and X\n"
    L"  2nd page: .x .y .z .w extract a component.\n\n"
    L"Right-click for the menu.";
}
