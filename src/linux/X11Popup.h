// Small windows of the Linux platform, drawn with the Painter: a tooltip, the context menu and a
// text window (help). No toolkit: each is a plain X window.
#pragma once
#include <string>
#include <vector>
#include "CairoPainter.h"
#include <X11/Xlib.h>

class X11Popup
{
public:
  enum Kind { Tip, Menu, Text };

  // A menu item; one with an empty text is a separator
  struct Item
  {
    std::wstring text, shortcut;
    int id = 0;
    bool enabled = true, checked = false;
  };

  struct Colors { Color bg, fg, dim, hlBg, hlFg, border; };

  // (dpy: a reference, the display may be opened after this is made)
  X11Popup(Display*& dpy, CairoPainter& painter, Kind kind) : _dpy(dpy), _painter(painter), _kind(kind) {}
  ~X11Popup() { Hide(); }
  X11Popup(const X11Popup&) = delete;
  X11Popup& operator=(const X11Popup&) = delete;

  // Pixels per 96 dpi pixel, and the colors
  void SetStyle(float scale, const Colors& c) { _scale = scale; _colors = c; }

  // Tooltip: below the pointer at (rootX, rootY), kept on the screen
  void ShowTip(const std::wstring& text, int rootX, int rootY);

  // Menu at (rootX, rootY), the pointer and keyboard grabbed: Result() tells when it is done. A menu
  // taller than most of the screen scrolls (wheel, arrow keys), starting at its checked item.
  void ShowMenu(const std::vector<Item>& items, int rootX, int rootY);

  // Text window with a title (lines separated by '\n'), centered over the window 'over'
  void ShowText(const std::wstring& title, const std::wstring& text, Window over);

  void Hide();
  bool Shown() const { return _win != 0; }
  Window Win() const { return _win; }
  const std::wstring& TipText() const { return _text; }

  // An event of this window (or, for a menu, any pointer / key event while it has the grab).
  // Returns true if it was handled here.
  bool HandleEvent(const XEvent& ev);

  // Menu: -1 while open, 0 cancelled, else the chosen item's id
  int Result() const { return _result; }

private:
  Display*& _dpy;
  CairoPainter& _painter;
  Kind _kind;
  Window _win = 0;
  float _scale = 1;
  Colors _colors;
  int _w = 0, _h = 0;

  std::wstring _text;                 // tooltip / text window
  std::vector<std::wstring> _lines;   // text window
  std::vector<Item> _items;           // menu
  int _hot = -1;                      // menu item under the pointer / selected with the keys
  int _result = -1;
  float _scroll = 0, _contentH = 0;   // menu: scrolled this far down its items, their total height
  bool _armed = false;                // menu: a button release picks an item (not the one that opened it)
  Atom _wmDelete = 0;

  float S(float v) const { return v * _scale; }
  TextFont Font(bool mono = false) const;
  float ItemH(const Item& it) const;
  int ItemAt(int y) const;
  void Create(int x, int y, int w, int h, bool overrideRedirect);
  void Draw();
  void StepHot(int dir);
  float ItemTop(int i) const;
  void ScrollTo(float y);
};
