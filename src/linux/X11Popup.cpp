#include "X11Popup.h"
#include <X11/Xutil.h>
#include <X11/Xatom.h>
#include <X11/keysym.h>
#include <cairo-xlib.h>
#include <algorithm>
#include <cmath>

TextFont X11Popup::Font(bool mono) const
{
  TextFont f;
  f.family = mono ? L"DejaVu Sans Mono" : L"Segoe UI";
  f.size = S(mono ? 13.f : 14.f);
  return f;
}

float X11Popup::ItemH(const Item& it) const { return it.text.empty() ? S(9) : S(26); }

float X11Popup::ItemTop(int i) const
{
  float top = S(4);
  for (int k = 0; k < i && k < (int)_items.size(); k++) top += ItemH(_items[(size_t)k]);
  return top;
}

// Scrolled so that content y is at the top (clamped)
void X11Popup::ScrollTo(float y) { _scroll = std::max(0.f, std::min(y, _contentH - (float)_h)); }

int X11Popup::ItemAt(int yWin) const
{
  const float y = yWin + _scroll;
  float top = S(4);
  for (size_t i = 0; i < _items.size(); i++)
  {
    const float h = ItemH(_items[i]);
    if (y >= top && y < top + h) return _items[i].text.empty() || !_items[i].enabled ? -1 : (int)i;
    top += h;
  }

  return -1;
}

// The window at (x, y) on the root window, w × h; override-redirect for tooltips and menus (no frame, no focus)
void X11Popup::Create(int x, int y, int w, int h, bool overrideRedirect)
{
  const int screen = DefaultScreen(_dpy);
  const int sw = DisplayWidth(_dpy, screen), sh = DisplayHeight(_dpy, screen);
  x = std::max(0, std::min(x, sw - w));
  y = std::max(0, std::min(y, sh - h));
  _w = w;
  _h = h;

  XSetWindowAttributes a = {};
  a.override_redirect = overrideRedirect;
  a.save_under = overrideRedirect;
  a.background_pixmap = None;
  a.event_mask = ExposureMask | ButtonPressMask | ButtonReleaseMask | PointerMotionMask | KeyPressMask | LeaveWindowMask |
                 StructureNotifyMask;
  _win = XCreateWindow(_dpy, RootWindow(_dpy, screen), x, y, (unsigned)w, (unsigned)h, 0, CopyFromParent, InputOutput,
                       CopyFromParent, CWOverrideRedirect | CWSaveUnder | CWBackPixmap | CWEventMask, &a);
}

void X11Popup::ShowTip(const std::wstring& text, int rootX, int rootY)
{
  Hide();
  _text = text;
  const TextMetrics m = _painter.Measure(text, Font());
  const int w = (int)std::ceil(m.width + S(14)), h = (int)std::ceil(m.height + S(8));
  int y = rootY + (int)S(22);
  if (y + h > DisplayHeight(_dpy, DefaultScreen(_dpy))) y = rootY - h - (int)S(4);
  Create(rootX, y, w, h, true);
  XMapRaised(_dpy, _win);
}

void X11Popup::ShowMenu(const std::vector<Item>& items, int rootX, int rootY)
{
  Hide();
  _items = items;
  _hot = -1;
  _result = -1;
  _scroll = 0;
  _armed = false;

  float textW = 0, keyW = 0, h = S(8);
  for (const Item& it : _items)
  {
    h += ItemH(it);
    if (it.text.empty()) continue;
    textW = std::max(textW, _painter.Width(it.text, Font()));
    if (!it.shortcut.empty()) keyW = std::max(keyW, _painter.Width(it.shortcut, Font()));
  }

  const int w = (int)std::ceil(S(30) + textW + (keyW > 0 ? S(30) + keyW : 0) + S(16));
  _contentH = h;
  const float maxH = DisplayHeight(_dpy, DefaultScreen(_dpy)) * 0.7f;
  Create(rootX, rootY, w, (int)std::ceil(std::min(h, maxH)), true);

  // A long list starts at its checked item, in the middle
  for (size_t i = 0; i < _items.size(); i++)
    if (_items[i].checked) { ScrollTo(ItemTop((int)i) - _h / 2.f); break; }
  XMapRaised(_dpy, _win);

  // Clicks and keys anywhere come here until the menu closes
  XGrabPointer(_dpy, _win, False, ButtonPressMask | ButtonReleaseMask | PointerMotionMask, GrabModeAsync, GrabModeAsync,
               None, None, CurrentTime);
  XGrabKeyboard(_dpy, _win, False, GrabModeAsync, GrabModeAsync, CurrentTime);
}

void X11Popup::ShowText(const std::wstring& title, const std::wstring& text, Window over)
{
  Hide();
  _text = text;
  _lines.clear();
  size_t start = 0;
  for (;;)
  {
    const size_t nl = text.find(L'\n', start);
    _lines.push_back(text.substr(start, nl == std::wstring::npos ? std::wstring::npos : nl - start));
    if (nl == std::wstring::npos) break;
    start = nl + 1;
  }

  // The size of the text, shrunk to fit the screen if it is taller
  const int screen = DefaultScreen(_dpy);
  const int sh = DisplayHeight(_dpy, screen), sw = DisplayWidth(_dpy, screen);
  float lineH = _painter.Measure(L"Ag", Font(true)).height, textW = 0;
  for (const std::wstring& l : _lines) textW = std::max(textW, _painter.Width(l, Font(true)));
  const float pad = S(16);
  const float fit = std::min(1.f, std::min((sh * 0.9f - 2 * pad) / (lineH * _lines.size()), (sw * 0.95f - 2 * pad) / textW));
  if (fit < 1) _scale *= fit;
  lineH = _painter.Measure(L"Ag", Font(true)).height;
  textW = 0;
  for (const std::wstring& l : _lines) textW = std::max(textW, _painter.Width(l, Font(true)));
  const int w = (int)std::ceil(textW + 2 * S(16)), h = (int)std::ceil(lineH * _lines.size() + 2 * S(16));

  // Centered over the main window
  int x = (sw - w) / 2, y = (sh - h) / 2;
  Window child;
  XWindowAttributes wa;
  int ox, oy;
  if (over && XGetWindowAttributes(_dpy, over, &wa) && XTranslateCoordinates(_dpy, over, wa.root, 0, 0, &ox, &oy, &child))
  {
    x = ox + (wa.width - w) / 2;
    y = oy + (wa.height - h) / 2;
  }

  Create(x, y, w, h, false);
  XStoreName(_dpy, _win, CairoPainter::Utf8(title).c_str());
  const std::string t8 = CairoPainter::Utf8(title);
  XChangeProperty(_dpy, _win, XInternAtom(_dpy, "_NET_WM_NAME", False), XInternAtom(_dpy, "UTF8_STRING", False), 8,
                  PropModeReplace, (const unsigned char*)t8.c_str(), (int)t8.size());
  XClassHint ch = { (char*)"cgCalc", (char*)"cgCalc" };
  XSetClassHint(_dpy, _win, &ch);
  if (over) XSetTransientForHint(_dpy, _win, over);
  _wmDelete = XInternAtom(_dpy, "WM_DELETE_WINDOW", False);
  XSetWMProtocols(_dpy, _win, &_wmDelete, 1);

  XSizeHints sz = {};
  sz.flags = PPosition | PMinSize | PMaxSize;
  sz.x = x; sz.y = y;
  sz.min_width = sz.max_width = w;
  sz.min_height = sz.max_height = h;
  XSetWMNormalHints(_dpy, _win, &sz);
  XMapRaised(_dpy, _win);
}

void X11Popup::Hide()
{
  if (!_win) return;
  if (_kind == Menu)
  {
    XUngrabPointer(_dpy, CurrentTime);
    XUngrabKeyboard(_dpy, CurrentTime);
  }

  XDestroyWindow(_dpy, _win);
  XFlush(_dpy);
  _win = 0;
  _text.clear();
}

void X11Popup::Draw()
{
  if (!_win) return;
  const int screen = DefaultScreen(_dpy);
  cairo_surface_t* surf = cairo_xlib_surface_create(_dpy, _win, DefaultVisual(_dpy, screen), _w, _h);
  cairo_t* cr = cairo_create(surf);
  _painter.SetContext(cr);

  const RectF all(0, 0, (float)_w, (float)_h);
  _painter.Clear(_colors.bg);
  if (_kind != Text) _painter.StrokeRoundedRect(RectF(0.5f, 0.5f, _w - 0.5f, _h - 0.5f), 0, 0, _colors.border, 1);

  if (_kind == Tip) _painter.DrawString(_text, all, Font(), _colors.fg, TextAlign::Center);
  else if (_kind == Text)
  {
    const float lineH = _painter.Measure(L"Ag", Font(true)).height;
    float y = S(16);
    for (const std::wstring& l : _lines)
    {
      if (!l.empty()) _painter.DrawString(l, RectF(S(16), y, _w - S(8), y + lineH), Font(true), _colors.fg, TextAlign::Leading);
      y += lineH;
    }
  }
  else
  {
    float top = S(4) - _scroll;
    for (size_t i = 0; i < _items.size(); i++)
    {
      const Item& it = _items[i];
      const float h = ItemH(it);
      if (top + h < 0 || top > _h) { top += h; continue; }
      if (it.text.empty())
        _painter.DrawLine(PointF(S(8), std::floor(top + h / 2) + 0.5f), PointF(_w - S(8), std::floor(top + h / 2) + 0.5f), _colors.dim, 1);
      else
      {
        const bool hot = (int)i == _hot;
        if (hot) _painter.FillRoundedRect(RectF(S(4), top, _w - S(4), top + h), S(3), S(3), _colors.hlBg);
        const Color c = !it.enabled ? _colors.dim : hot ? _colors.hlFg : _colors.fg;
        if (it.checked) _painter.DrawString(L"✓", RectF(S(8), top, S(28), top + h), Font(), c, TextAlign::Center);
        _painter.DrawString(it.text, RectF(S(30), top, _w - S(8), top + h), Font(), c, TextAlign::Leading);
        if (!it.shortcut.empty()) _painter.DrawString(it.shortcut, RectF(S(30), top, _w - S(16), top + h), Font(), c, TextAlign::Trailing);
      }

      top += h;
    }

    // More above / below: a fade at that edge
    if (_contentH > _h)
    {
      const float f = S(14);
      Color clear = _colors.bg;
      clear.a = 0;
      if (_scroll > 0) _painter.FillRect(RectF(1, 1, _w - 1.f, f), Paint::VerticalGradient(1, f, _colors.bg, clear));
      if (_scroll < _contentH - _h - 0.5f) _painter.FillRect(RectF(1, _h - f, _w - 1.f, _h - 1.f), Paint::VerticalGradient(_h - f, _h - 1.f, clear, _colors.bg));
    }
  }

  _painter.SetContext(nullptr);
  cairo_destroy(cr);
  cairo_surface_destroy(surf);
}

// Up / down in the menu, over separators and disabled items
void X11Popup::StepHot(int dir)
{
  // (nothing selected yet: from the checked item, as in a list of choices)
  const int n = (int)_items.size();
  int from = _hot;
  if (from < 0)
  {
    from = dir > 0 ? -1 : n;
    for (int i = 0; i < n; i++) if (_items[(size_t)i].checked) { from = i; break; }
  }

  for (int k = 1; k <= n; k++)
  {
    const int i = (from + dir * k + 2 * n) % n;
    if (!_items[(size_t)i].text.empty() && _items[(size_t)i].enabled) { _hot = i; break; }
  }

  // Kept in view
  if (_hot >= 0)
  {
    const float top = ItemTop(_hot), h = ItemH(_items[(size_t)_hot]);
    if (top - _scroll < 0) ScrollTo(top - S(4));
    else if (top + h - _scroll > _h) ScrollTo(top + h + S(4) - _h);
  }

  Draw();
}

bool X11Popup::HandleEvent(const XEvent& ev)
{
  if (!_win) return false;
  const bool mine = ev.xany.window == _win;

  if (_kind == Menu)
  {
    switch (ev.type)
    {
    case Expose: if (!mine) return false; if (ev.xexpose.count == 0) Draw(); return true;
    case MotionNotify:
    {
      const bool inside = mine && ev.xmotion.x >= 0 && ev.xmotion.y >= 0 && ev.xmotion.x < _w && ev.xmotion.y < _h;
      const int hot = inside ? ItemAt(ev.xmotion.y) : -1;
      if (inside) _armed = true;
      if (hot != _hot) { _hot = hot; Draw(); }
      return true;
    }
    case ButtonPress:
    {
      const bool inside = mine && ev.xbutton.x >= 0 && ev.xbutton.y >= 0 && ev.xbutton.x < _w && ev.xbutton.y < _h;
      if (inside && (ev.xbutton.button == Button4 || ev.xbutton.button == Button5))
      {
        // The wheel scrolls a long menu
        ScrollTo(_scroll + (ev.xbutton.button == Button4 ? -1 : 1) * S(26) * 3);
        _hot = ItemAt(ev.xbutton.y);
        Draw();
        return true;
      }

      // Outside the menu: closed
      if (!inside) { _result = 0; Hide(); }
      else _armed = true;
      return true;
    }
    case ButtonRelease:
    {
      if (!mine || !_armed || ev.xbutton.button > 3) return true;
      const int i = ItemAt(ev.xbutton.y);
      if (i >= 0) { _result = _items[(size_t)i].id; Hide(); }
      return true;
    }
    case KeyPress:
    {
      const KeySym k = XLookupKeysym((XKeyEvent*)&ev.xkey, 0);
      if (k == XK_Escape) { _result = 0; Hide(); }
      else if (k == XK_Down) StepHot(+1);
      else if (k == XK_Up) StepHot(-1);
      else if (k == XK_Home || k == XK_End)
      {
        _hot = k == XK_Home ? (int)_items.size() - 1 : 0;   // (wraps around to the first / last)
        StepHot(k == XK_Home ? +1 : -1);
      }
      else if (k == XK_Page_Down || k == XK_Page_Up)
      {
        for (int n = 0; n < 10; n++) StepHot(k == XK_Page_Down ? +1 : -1);
      }
      else if ((k == XK_Return || k == XK_KP_Enter || k == XK_space) && _hot >= 0) { _result = _items[(size_t)_hot].id; Hide(); }
      return true;
    }
    case KeyRelease:
      return true;
    }

    return false;
  }

  if (!mine) return false;
  switch (ev.type)
  {
  case Expose: if (ev.xexpose.count == 0) Draw(); return true;
  case ButtonPress:
    if (_kind == Text && ev.xbutton.button > 3) return true;    // (the wheel)
    Hide();
    return true;
  case KeyPress:
  {
    const KeySym k = XLookupKeysym((XKeyEvent*)&ev.xkey, 0);
    if (k == XK_Escape || k == XK_Return || k == XK_KP_Enter || k == XK_q || k == XK_F1) Hide();
    return true;
  }
  case ClientMessage:
    if ((Atom)ev.xclient.data.l[0] == _wmDelete) Hide();
    return true;
  }

  return true;
}
