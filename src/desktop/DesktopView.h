// The desktop view (Windows and Linux): key layout geometry for every window size and the drawing
// of the keys and the display through a Painter. No platform calls: the platform owns the window,
// timers, tooltips and input, and reads the geometry from here.
#pragma once
#include <string>
#include <vector>
#include "Painter.h"
#include "../model/UiModel.h"

class DesktopView
{
public:
  struct Button
  {
    RectF rc;
    std::wstring label;
    int cmd;
    int style;
    bool active;
    bool enabled;
    bool shifted;
    int split = -1;         // half of a split key: 0 = left, 1 = right, 2 = upper, 3 = lower, -1 = normal key
    RectF full = {};        // whole split key, drawn as one button
    std::wstring otherLabel;// upper / lower half: the other half's label (both get one size)
    bool upper = false;     // in the rows above the digit block (2nd … enter): stronger effects
  };

  // A truncated stack line with its exact value, for a tooltip
  struct ValueTip { RectF rc; std::wstring text; };

  // The layout BuildLayout made for the window size
  struct Layout
  {
    std::vector<Button> buttons;
    RectF dispRect;
    float unit = 40;
    RectF handleRect;           // drag handle above the display for changing the number of stack lines

    // Window sized so small that button rows were dropped. Maximize / title double-click then
    // restores the size from before the user started shrinking it.
    bool collapsed = false;

    // Wide layout: display and the upper rows on the left, enter + digit rows on the right
    bool wide = false;
    float colX = 0;             // middle of the gap between the columns
  };

  // Pointer and window state the platform tells the view (drawn on the keys and the handle)
  struct Input
  {
    int hover = -1;             // the key under the mouse
    int pressed = -1;           // the key drawn pressed (-2: a press is on, no key drawn)
    int flashCmd = 0;           // a command used from the keyboard: its key shown pressed for a moment
    bool handleHover = false;
    bool dragging = false;      // the stack line handle is being dragged
    bool sizing = false;        // the window is being resized (or moved) with the mouse
  };

  explicit DesktopView(UiModel& m) : _model(m) {}

  const Layout& GetLayout() const { return _layout; }

  const Input& GetInput() const { return _input; }
  void SetHover(int key) { _input.hover = key; }
  void SetHandleHover(bool on) { _input.handleHover = on; }
  void SetPressed(int key) { _input.pressed = key; }
  void SetFlashCmd(int cmd) { _input.flashCmd = cmd; }
  void SetDragging(bool on) { _input.dragging = on; }
  void SetSizing(bool on) { _input.sizing = on; }

  // The display-only window height is taken again at the next layout (the window was just shrunk to it)
  void ResetDisplayOnlyHeight() { _displayOnlyH = -1; }

  // From the last Draw: tooltips with the exact values of truncated stack lines, and when to draw
  // again (>= 0: after this many ms, when the change cue ends)
  const std::vector<ValueTip>& ValueTips() const { return _valueTips; }
  long long RedrawAfterMs() const { return _redrawAfterMs; }

  // Stack scroll (mouse drag or wheel on the display): the stack lines are moved down this many
  // pixels to show the levels above the display's depth. Draw moves the scroll toward the target
  // (an animation) and scrolls back to X when what the display shows changes.
  float StackScroll() const { return _stackScroll; }
  float StackScrollTarget() const { return _stackScrollTarget; }

  // Sets the scroll (clamped to the stack); animate: move there over the next frames
  void SetStackScroll(float px, bool animate);
  float StackLineHeight() const { return _stackLineH; }
  bool InDisplay(int x, int y) const { return _layout.dispRect.Contains((float)x, (float)y); }

  void BuildLayout(float W, float H);

  // Draws a frame of size W × H (after BuildLayout); nowMs: a millisecond clock (for the change cue).
  // areas: draw only these (each clipped to it; the display and keys outside them are skipped).
  void Draw(Painter& p, float W, float H, unsigned long long nowMs, const std::vector<RectF>* areas = nullptr);

  // Partial redraws (after BuildLayout), compared with what the last Draw drew:
  // the whole frame must be drawn (size, layout, theme or key style settings changed)
  bool NeedsFullDraw(float W, float H) const;

  // Areas of the keys that look different now (label, state, hover, press)
  void ChangedKeyAreas(std::vector<RectF>& out) const;

  // The display with the drag handle above it
  RectF DisplayArea() const;

  // While the window is being resized, edges aren't antialiased and text is grayscale: the (CPU)
  // renderer keeps up better with a big window. The end of the resize draws it all again.
  bool FastDraw() const { return _input.sizing || (_input.dragging && !_layout.wide); }
  float DisplayLineRows() const;

  // Client height that shows just the display, its lines at their current size, with the same margins
  float DisplayOnlyHeight() const;

  bool LogoAt(int x, int y) const;
  int HitTest(int x, int y) const;
  bool InHandle(int x, int y) const { return _layout.handleRect.Contains((float)x, (float)y); }

  // Index of the clickable digit on the bottom display line at (x, y), or -1.
  // The line is the entry when typing, otherwise X as displayed.
  int EntryDigitAt(int x, int y) const;

  // The memory line (index into calc.Variables()) at (x, y) in the last drawn frame, or -1
  int MemoryAt(int x, int y) const;

private:
  UiModel& _model;
  Layout _layout;
  Input _input;
  int _displayOnlyH = -1;     // client height the display-only state belongs to (-1 = take the next one)
  const std::wstring _logoFont = L"Segoe UI";    // the logo is always in this font

  // Filled by Draw: character x ranges of the bottom display line (the entry, or X when not typing),
  // for click-to-roll digits, and the line's y range
  std::vector<std::pair<float, float>> _entryChars;
  float _entryScroll = 0;     // a long entry line: how far it is scrolled left (pixels of text hidden on the left)
  float _entryY0 = 0, _entryY1 = 0;
  std::vector<ValueTip> _valueTips;
  std::vector<std::pair<RectF, int>> _memRects;   // memory lines drawn in the last frame
  long long _redrawAfterMs = -1;
  float _stackScroll = 0, _stackScrollTarget = 0;
  const Settings& set() const { return _model.set; }

  float _stackLineH = 0, _maxStackScroll = 0;   // from the last Draw
  unsigned long long _lastScrollMs = 0;
  bool _scrollAnimating = false;
  std::wstring _shownSig;      // what the display showed (depth lines): a change scrolls back

  // What the last Draw drew, for partial redraws
  struct DrawnKey { Button b; bool pressed, hover, rad; };
  std::vector<DrawnKey> _drawnKeys;
  std::wstring _drawnStyle;    // StyleSig() of the last Draw
  RectF _drawnDisp, _drawnHandle;
  float _drawnW = -1, _drawnH = -1, _drawnColX = 0;
  bool _drawnWide = false;
  std::wstring StyleSig() const;
  bool KeyPressedLook(const Button& b, int idx) const;
  bool KeyHoverLook(const Button& b, int idx) const;
  bool KeyRadLook(const Button& b) const;     // the angle key in radians (other text color)
  RectF KeyArea(const Button& b) const;

  float UpperRowHeight() const;
  float TopRowHeight() const;
  float DisplayLineScale() const;
  float RoundingK() const;
  float KeyRadiusK() const;
  float EffectsK() const;
  Color ThemeColor(int i, float a = 1.f) const;
  void DrawButton(Painter& p, const Button& b, int idx);
  void DrawDisplay(Painter& p, unsigned long long nowMs);
  void DrawBackground(Painter& p, float W, float H);
};
