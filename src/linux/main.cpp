// cgCalc - a lightweight RPN calculator for 3D graphics programmers
// Main window (Linux): Xlib window, Cairo drawing, input, tooltips, menu, clipboard (X11 selections).
// The same structure as src/win32/main.cpp; works on Wayland through XWayland.
#include <poll.h>
#include <signal.h>
#include <unistd.h>
#include <clocale>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>
#include <map>
#include <set>
#include <algorithm>
#include <cmath>
#include "../Calc.h"
#include "../Settings.h"
#include "../model/UiModel.h"
#include "../desktop/DesktopView.h"
#include "../version.h"
#include "CairoPainter.h"
#include "X11Popup.h"
#include "SettingsWindow.h"
#include "AppIcon.h"
#include <X11/Xutil.h>
#include <X11/Xatom.h>
#include <X11/Xresource.h>
#include <X11/XKBlib.h>
#include <X11/keysym.h>
#include <X11/cursorfont.h>
#include <X11/extensions/sync.h>
#include <X11/extensions/XShm.h>
#include <sys/ipc.h>
#include <sys/shm.h>
#include <cairo-xlib.h>

// Xlib's event types are macros named like the model's UiModel::KeyPress
static const int XEvKeyPress = KeyPress, XEvKeyRelease = KeyRelease;
#undef KeyPress
#undef KeyRelease

using KeyMods = UiModel::KeyMods;
using KeyPress = UiModel::KeyPress;
using KeyResult = UiModel::KeyResult;
using Button = DesktopView::Button;
using ValueTip = DesktopView::ValueTip;

// ---------------------------------------------------------------------------
// Ids, timers
// ---------------------------------------------------------------------------

enum MenuId
{
  IDM_COPY = 1, IDM_COPY_Y, IDM_COPY_Z, IDM_COPY_STACK, IDM_PASTE, IDM_FLIP, IDM_UNDO, IDM_REDO, IDM_TOPMOST, IDM_SETTINGS, IDM_HELP,
  IDM_MEM_RECALL, IDM_MEM_DELETE, IDM_MEM_CLEAR,
};

enum TimerId { TIMER_FLASH, TIMER_SAVE, TIMER_BLINK, TIMER_HOLD, TIMER_TIP, TIMER_TIP_HIDE, TIMER_SIZE_END, TIMER_SYNC, TIMER_SETTINGS_TIP };

// The window is being resized while size changes come closer together than this; after it, the full
// look (antialiasing, effects) is drawn again (X11 has no "resize started / ended" like WM_ENTERSIZEMOVE)
static const int kSizingEndMs = 250;

// A sync request from the window manager waits this long at most for the size change it announces
static const int kSyncWaitMs = 50;

// The back buffer grows in steps of this many pixels while resizing (fewer new pixmaps)
static const int kBufferStep = 128;

static const int kTipDelayMs = 1000, kValueTipDelayMs = 600, kTipShowMs = 20000;
static const int kDragPx = 4;     // pointer movement that starts a drag (Windows: SM_CYDRAG)

static volatile sig_atomic_t g_quitSignal = 0;
static void OnQuitSignal(int) { g_quitSignal = 1; }

// Milliseconds from a monotonic clock
static double NowMs()
{
  timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return t.tv_sec * 1000.0 + t.tv_nsec / 1e6;
}

// 2nd = 1, vec = 2 (the page keys' bits in PageState())
static int PageBitOf(int cmd) { return cmd == C_Second ? 1 : cmd == C_VecPage ? 2 : 0; }

// Pressing 2nd / vec, the mouse can slide to a key of the page it opened: on release that key runs and
// both page toggles go back to how they were. Sliding over the other page key opens that page too.
struct PageSlide
{
  int pageBit = 0;        // 0 = not pressing a page key
  int pagesBefore = 0;    // PageState() at the press
  int slidPages = 0;      // pages opened by sliding over their key
  int index = -1;         // the page key pressed
  int target = -1;        // the key under the mouse, -1 = none
  bool slid = false;
};

static Color ToColor(Rgb c, float a = 1.f) { return Color(RgbR(c) / 255.f, RgbG(c) / 255.f, RgbB(c) / 255.f, a); }

// ---------------------------------------------------------------------------
// The main window: its state, Cairo drawing, input, and the platform side of the model (UiHost)
// ---------------------------------------------------------------------------

class MainWindow : public UiHost
{
public:
  int Run();

  // UiHost: what the model gets from the platform
  void Redraw() override;
  void ScheduleSave() override;
  void StartTimer(UiModel::Timer, unsigned ms) override;
  void StopTimer(UiModel::Timer) override;
  void Flash(int cmd) override;
  void OpenSettings() override;
  void ShowHelp() override;
  void SetClipboardText(const std::wstring& text) override;
  bool GetClipboardText(std::wstring& text) override;

private:
  // Window and events
  bool CreateMainWindow();
  void SetWindowIcon();
  void HandleEvent(XEvent& ev);
  void OnKey(XKeyEvent& ev, bool down);
  void OnButtonDown(const XButtonEvent& ev);
  void OnButtonUp(const XButtonEvent& ev);
  void OnMotion(int x, int y, int rootY);
  void OnLeave();
  void EndCapture();
  void UpdateCursor(int x, int y);
  void Close();

  // Timers (one shot, by deadline)
  void SetTimer(int id, double ms) { _timers[id] = NowMs() + ms; }
  void KillTimer(int id) { _timers.erase(id); }
  void OnTimer(int id);
  int PollTimeout() const;

  // Drawing
  void Render();
  void RedrawKeys();
  bool MatchBuffer();
  void ReleaseBuffer();
  bool CreateImageBuffer(int w, int h);
  void PutArea(int x, int y, int w, int h);

  // Tooltips
  void UpdateTips(int x, int y);
  void HideTip();

  // Settings
  void ApplySettings();
  void SaveNow();
  void SetTopmost(bool on, bool mapped);
  void SetThemeVariant();
  void SetBackgroundColor();
  void AckSync();
  X11Popup::Colors PopupColors(bool tip) const;

  // Mouse
  int PageState() const { return _model.PageState(); }
  void ShowContextMenu(int rootX, int rootY, int mem = -1);   // mem: the memory line clicked, or -1
  int RunMenu(const std::vector<X11Popup::Item>& items, int rootX, int rootY);
  void ClickDigit(int i, int dir);
  void StartDrag(int rootY);
  void ToggleDisplayOnly();
  void DragHandle(int rootY);
  bool Maximized();
  bool ClientRootRect(int& x, int& y, int& w, int& h);

  // Clipboard
  void OnSelectionRequest(const XSelectionRequestEvent& req);
  bool WaitForEvent(int type, XEvent& out, int ms);
  bool ReadSelection(Atom selection, Atom target, std::string& out);
  void HandClipboardOver();

  Display* _dpy = nullptr;
  int _screen = 0;
  Window _win = 0;
  Visual* _visual = nullptr;
  int _depth = 24;
  float _scale = 1;                    // Xft.dpi / 96
  bool _mapped = false, _quit = false;
  int _W = 0, _H = 0;                  // client size
  Time _lastTime = CurrentTime;        // time of the last input event (for selections)

  Atom _aWmDelete = 0, _aWmProtocols = 0, _aClipboard = 0, _aUtf8 = 0, _aTargets = 0, _aText = 0, _aTextPlain = 0,
       _aTextPlainUtf8 = 0, _aIncr = 0, _aSelProp = 0, _aNetState = 0, _aNetAbove = 0, _aNetMaxV = 0,
       _aClipManager = 0, _aSaveTargets = 0;

  // Keyboard: input method for composed characters (dead keys), keys down (for auto-repeat)
  XIM _xim = nullptr;
  XIC _xic = nullptr;
  std::set<unsigned> _keysDown;

  Cursor _curArrow = 0, _curHand = 0, _curSizeNS = 0, _curShown = 0;

  // The shared UI model (calculator, settings, commands, keys, display content)
  UiModel _model;

  // The desktop view: layout and drawing
  DesktopView _view{ _model };
  CairoPainter _painter;
  bool _painterFast = false;

  // The back buffer: a pixmap that keeps its contents, so a frame draws only what changed and an
  // expose just copies from it
  // The back buffer: an image in this process (Cairo draws it on the CPU, without XRender round trips),
  // sent to the window through shared memory (MIT-SHM) when the server is local, else with XPutImage.
  // For a visual that isn't 32-bit BGRX: a server pixmap drawn through cairo-xlib instead.
  bool _imageOk = false;               // the visual takes Cairo's RGB24 pixels as they are
  bool _shmOk = false;                 // MIT-SHM works (checked at the first buffer)
  XImage* _image = nullptr;
  XShmSegmentInfo _shm = {};
  bool _shmAttached = false;
  Pixmap _back = 0;
  cairo_surface_t* _backSurf = nullptr;
  int _backW = 0, _backH = 0;
  bool _fullFrame = true;              // draw everything at the next frame
  bool _dirtyDisplay = false;          // Redraw(): the display and the keys that changed
  bool _dirtyKeys = false;             // RedrawKeys(): the keys that changed (hover, press)
  std::vector<XRectangle> _exposed;    // areas to copy from the buffer again

  std::map<int, double> _timers;

  // Tooltips
  X11Popup _tip{ _dpy, _painter, X11Popup::Tip };
  X11Popup _menu{ _dpy, _painter, X11Popup::Menu };
  X11Popup _help{ _dpy, _painter, X11Popup::Text };
  SettingsWindow _settings{ _dpy, _painter };
  std::wstring _tipPending;            // the text the tooltip timer shows
  int _tipKey = -2;                    // the key (or -3 - value tip index) the tooltip is for
  bool _tipSuppressed = false;         // tooltip hidden after a click until the mouse leaves the button
  int _lastRootX = 0, _lastRootY = 0;

  // Mouse
  int _mouseX = -1, _mouseY = -1;      // last pointer position in the window
  bool _capture = false;               // the left button is down on something in the window
  bool _rightHandled = false;          // right click consumed by the entry line (no context menu)
  PageSlide _slide;

  // Left button down on the display: a click (a digit of the bottom line) or, once it moves far
  // enough vertically, a drag that scrolls the stack
  bool _dispPress = false, _dispScrolling = false;
  int _dispDigit = -1, _dispPressY = 0;
  int _dispMem = -1;          // the memory line pressed (recalled on release, unless dragged)
  float _dispPressScroll = 0;

  // Dragging the handle above the display (changes the number of stack lines)
  int _dragStartY = 0, _dragStartDepth = 0;
  float _dragLinePx = 0;
  int _dragX = 0, _dragY = 0, _dragW = 0, _dragH = 0;   // client rect on the root window at the start

  // _NET_WM_SYNC_REQUEST: the window manager shows a new size only after the app has drawn it, so
  // the window never shows unpainted (or stale) contents while it is resized
  XSyncCounter _syncCounter = 0;
  XSyncValue _syncValue = {};
  bool _syncPending = false;           // a request came: draw, then set the counter to _syncValue
  bool _syncReady = false;             // ... its size change has arrived (or waited long enough)
  Atom _aSyncRequest = 0;

  // Clipboard: the text this window owns (UTF-8)
  std::string _clipText;
  bool _ownClipboard = false;
  bool _pastePrimary = false;          // GetClipboardText reads PRIMARY (a middle click pastes)

  // Display only (handle double-click, see ToggleDisplayOnly): the size to bring the keys back to
  bool _hasRestore = false;
  IntRect _restore;                    // client rect on the root window
  bool _sizeStartFull = false;         // the keys were shown when the current resize started
  IntRect _sizeStart;
  Time _lastHandleClick = 0;
};

// ---------------------------------------------------------------------------
// Drawing
// ---------------------------------------------------------------------------

void MainWindow::ReleaseBuffer()
{
  if (_backSurf) { cairo_surface_destroy(_backSurf); _backSurf = nullptr; }
  if (_back) { XFreePixmap(_dpy, _back); _back = 0; }
  if (_image)
  {
    if (_shmAttached) { XShmDetach(_dpy, &_shm); XSync(_dpy, False); _shmAttached = false; }
    if (_shm.shmaddr) { shmdt(_shm.shmaddr); _shm = {}; _image->data = nullptr; }
    XDestroyImage(_image);     // (frees malloc'd pixels, not shared memory: data was cleared above)
    _image = nullptr;
  }

  _backW = _backH = 0;
}

static bool g_xError = false;
static int CatchXError(Display*, XErrorEvent*) { g_xError = true; return 0; }

// An image back buffer of w × h: in shared memory if the server can attach it, else in this process
bool MainWindow::CreateImageBuffer(int w, int h)
{
  if (_shmOk)
  {
    _image = XShmCreateImage(_dpy, _visual, (unsigned)_depth, ZPixmap, nullptr, &_shm, (unsigned)w, (unsigned)h);
    if (_image)
    {
      _shm.shmid = shmget(IPC_PRIVATE, (size_t)_image->bytes_per_line * (size_t)h, IPC_CREAT | 0600);
      if (_shm.shmid >= 0)
      {
        _shm.shmaddr = _image->data = (char*)shmat(_shm.shmid, nullptr, 0);
        if (_shm.shmaddr == (char*)-1) _shm.shmaddr = _image->data = nullptr;
        _shm.readOnly = False;

        // Attaching fails on a remote server: then never again
        XErrorHandler old = XSetErrorHandler(CatchXError);
        g_xError = false;
        if (_shm.shmaddr && XShmAttach(_dpy, &_shm)) XSync(_dpy, False); else g_xError = true;
        XSetErrorHandler(old);
        shmctl(_shm.shmid, IPC_RMID, nullptr);     // (freed when both sides have detached)
        _shmAttached = !g_xError;
      }

      if (!_shmAttached)
      {
        if (_shm.shmaddr) shmdt(_shm.shmaddr);
        _shm = {};
        _image->data = nullptr;
        XDestroyImage(_image);
        _image = nullptr;
        _shmOk = false;
      }
    }
    else _shmOk = false;
  }

  if (!_image)
  {
    char* pixels = (char*)malloc((size_t)w * (size_t)h * 4);
    if (!pixels) return false;
    _image = XCreateImage(_dpy, _visual, (unsigned)_depth, ZPixmap, 0, pixels, (unsigned)w, (unsigned)h, 32, w * 4);
    if (!_image) { free(pixels); return false; }
  }

  _backSurf = cairo_image_surface_create_for_data((unsigned char*)_image->data, CAIRO_FORMAT_RGB24, w, h, _image->bytes_per_line);
  return cairo_surface_status(_backSurf) == CAIRO_STATUS_SUCCESS;
}

// A part of the back buffer to the window
void MainWindow::PutArea(int x, int y, int w, int h)
{
  if (w <= 0 || h <= 0) return;
  GC gc = DefaultGC(_dpy, _screen);
  if (!_image) XCopyArea(_dpy, _back, _win, gc, x, y, (unsigned)w, (unsigned)h, x, y);
  else if (_shmAttached) XShmPutImage(_dpy, _win, gc, _image, x, y, x, y, (unsigned)w, (unsigned)h, False);
  else XPutImage(_dpy, _win, gc, _image, x, y, x, y, (unsigned)w, (unsigned)h);
}

// The back buffer covers the window. While resizing it grows in steps and doesn't shrink, so not every
// size makes a new pixmap; afterwards it is made the window's size again.
bool MainWindow::MatchBuffer()
{
  int w = std::max(1, _W), h = std::max(1, _H);
  const bool sizing = _view.GetInput().sizing;
  if (_backSurf && _backW >= w && _backH >= h && (sizing || (_backW == w && _backH == h))) return true;

  if (sizing)
  {
    w = std::max(_backW, (w + kBufferStep - 1) / kBufferStep * kBufferStep);
    h = std::max(_backH, (h + kBufferStep - 1) / kBufferStep * kBufferStep);
  }

  ReleaseBuffer();
  if (_imageOk)
  {
    if (!CreateImageBuffer(w, h)) { ReleaseBuffer(); return false; }
  }
  else
  {
    _back = XCreatePixmap(_dpy, _win, (unsigned)w, (unsigned)h, (unsigned)_depth);
    if (!_back) return false;
    _backSurf = cairo_xlib_surface_create(_dpy, _back, _visual, w, h);
  }

  _backW = w;
  _backH = h;
  _fullFrame = true;
  return true;
}

// One frame: layout, then the whole window or only the areas that changed, copied to the window
void MainWindow::Render()
{
  static const bool timing = getenv("CGCALC_TIMING") != nullptr;   // frame times to stderr
  const double t0 = timing ? NowMs() : 0;
  if (!_mapped || _W < 1 || _H < 1 || !MatchBuffer()) return;

  const float W = (float)_W, H = (float)_H;
  _view.BuildLayout(W, H);
  _model.set.wideActive = _view.GetLayout().wide;          // each layout has its own number of stack lines
  _model.calc.SetRollDepth(_model.set.ActiveDepth());

  if (_view.NeedsFullDraw(W, H)) _fullFrame = true;
  const bool full = _fullFrame;
  std::vector<RectF> areas;
  if (!full)
  {
    std::vector<RectF> changed;
    _view.ChangedKeyAreas(changed);
    if (_dirtyDisplay) changed.push_back(_view.DisplayArea());
    for (const RectF& a : changed)
    {
      RectF r((std::max)(0.f, std::floor(a.left)), (std::max)(0.f, std::floor(a.top)),
              (std::min)(W, std::ceil(a.right)), (std::min)(H, std::ceil(a.bottom)));
      if (r.left < r.right && r.top < r.bottom) areas.push_back(r);
    }

    // Overlapping areas merged (drawn once)
    for (bool merged = true; merged; )
    {
      merged = false;
      for (size_t i = 0; i < areas.size() && !merged; i++)
        for (size_t j = i + 1; j < areas.size() && !merged; j++)
        {
          RectF& a = areas[i];
          const RectF& b = areas[j];
          if (a.left < b.right && b.left < a.right && a.top < b.bottom && b.top < a.bottom)
          {
            a = RectF((std::min)(a.left, b.left), (std::min)(a.top, b.top), (std::max)(a.right, b.right), (std::max)(a.bottom, b.bottom));
            areas.erase(areas.begin() + (long)j);
            merged = true;
          }
        }
    }
  }

  _dirtyDisplay = _dirtyKeys = false;
  _fullFrame = false;

  if (full || !areas.empty())
  {
    cairo_t* cr = cairo_create(_backSurf);
    const bool fast = _view.FastDraw();
    if (fast != _painterFast) { _painter.SetFast(fast); _painterFast = fast; }
    cairo_set_antialias(cr, fast ? CAIRO_ANTIALIAS_NONE : CAIRO_ANTIALIAS_DEFAULT);
    _painter.SetContext(cr);

    const unsigned long long frameMs = (unsigned long long)NowMs();
    if (full) _view.Draw(_painter, W, H, frameMs);
    else _view.Draw(_painter, W, H, frameMs, &areas);

    _painter.SetContext(nullptr);
    cairo_destroy(cr);
    cairo_surface_flush(_backSurf);

    // Redraw when the change cue ends
    if (_view.RedrawAfterMs() >= 0) SetTimer(TIMER_BLINK, (double)std::max<long long>(1, _view.RedrawAfterMs()));
  }

  // To the window: what was drawn, and what was exposed
  if (full) PutArea(0, 0, _W, _H);
  else
  {
    for (const RectF& a : areas) PutArea((int)a.left, (int)a.top, (int)(a.right - a.left), (int)(a.bottom - a.top));
    for (const XRectangle& r : _exposed)
      PutArea(r.x, r.y, std::min((int)r.width, _backW - r.x), std::min((int)r.height, _backH - r.y));
  }

  _exposed.clear();

  // Shared memory: the server has read the pixels before the next frame draws over them
  if (_shmAttached) XSync(_dpy, False);
  else XFlush(_dpy);
  if (timing)
  {
    const double t1 = NowMs();
    XSync(_dpy, False);
    fprintf(stderr, "frame %dx%d %s: %.1f ms (+%.1f ms server)%s\n", _W, _H, full ? "full" : "part", t1 - t0, NowMs() - t1,
            _view.FastDraw() ? " fast" : "");
  }
}

// The display and the keys whose look changed
void MainWindow::Redraw() { _dirtyDisplay = true; }

// Only the keys whose look changed (hover, press)
void MainWindow::RedrawKeys() { _dirtyKeys = true; }

// ---------------------------------------------------------------------------
// Settings / persistence glue
// ---------------------------------------------------------------------------

// Settings changed (context menu): everything that depends on them updated
void MainWindow::ApplySettings()
{
  ApplyCalcSettings(_model.set, _model.calc);
  _painter.ClearCaches();
  SetTopmost(_model.set.topmost, true);
  SetThemeVariant();
  SetBackgroundColor();
  _fullFrame = true;
  Redraw();
  if (_settings.Shown()) _settings.SetColors(PopupColors(false));
}

// The window's own background: the keypad background, so an area the server clears (a bigger window
// before it is drawn) has the theme's color instead of whatever was on the screen
void MainWindow::SetBackgroundColor()
{
  const Rgb c = ActiveTheme(_model.set).c[TC_Background];
  unsigned long pixel = 0;
  if (_visual->c_class == TrueColor || _visual->c_class == DirectColor)
  {
    auto channel = [](int v, unsigned long mask)
    {
      if (!mask) return 0ul;
      int shift = 0, bits = 0;
      while (!((mask >> shift) & 1)) shift++;
      while ((mask >> (shift + bits)) & 1) bits++;
      return ((unsigned long)(v * ((1 << bits) - 1) / 255) << shift) & mask;
    };
    pixel = channel(RgbR(c), _visual->red_mask) | channel(RgbG(c), _visual->green_mask) | channel(RgbB(c), _visual->blue_mask);
  }
  else
  {
    XColor xc = {};
    xc.red = (unsigned short)(RgbR(c) * 257); xc.green = (unsigned short)(RgbG(c) * 257); xc.blue = (unsigned short)(RgbB(c) * 257);
    xc.flags = DoRed | DoGreen | DoBlue;
    if (XAllocColor(_dpy, DefaultColormap(_dpy, _screen), &xc)) pixel = xc.pixel;
  }

  XSetWindowBackground(_dpy, _win, pixel);
}

// The frame for the size the window manager asked about is drawn (and copied to the window): tell it
// so, it shows the window at that size now
void MainWindow::AckSync()
{
  if (!_syncPending) return;
  _syncPending = _syncReady = false;
  KillTimer(TIMER_SYNC);
  if (_syncCounter) XSyncSetCounter(_dpy, _syncCounter, _syncValue);
  XFlush(_dpy);
}

// The client area on the root window
bool MainWindow::ClientRootRect(int& x, int& y, int& w, int& h)
{
  Window child;
  if (!XTranslateCoordinates(_dpy, _win, RootWindow(_dpy, _screen), 0, 0, &x, &y, &child)) return false;
  w = _W;
  h = _H;
  return true;
}

// Window position and everything else to the ini (ScheduleSave does this 1.5 s after the last change).
// On Linux the saved window rect is the client area on the screen.
void MainWindow::SaveNow()
{
  int x, y, w, h;
  if (_win && _mapped && ClientRootRect(x, y, w, h) && w > 0 && h > 0) _model.set.window = { x, y, x + w, y + h };
  SaveAll(_model.set, _model.calc);
}

void MainWindow::ScheduleSave() { SetTimer(TIMER_SAVE, 1500); }

// Always on top: _NET_WM_STATE_ABOVE (a property before the window is mapped, a request to the window manager after)
void MainWindow::SetTopmost(bool on, bool mapped)
{
  if (!mapped)
  {
    if (on) XChangeProperty(_dpy, _win, _aNetState, XA_ATOM, 32, PropModeReplace, (const unsigned char*)&_aNetAbove, 1);
    return;
  }

  XEvent e = {};
  e.xclient.type = ClientMessage;
  e.xclient.window = _win;
  e.xclient.message_type = _aNetState;
  e.xclient.format = 32;
  e.xclient.data.l[0] = on ? 1 : 0;      // _NET_WM_STATE_ADD / _REMOVE
  e.xclient.data.l[1] = (long)_aNetAbove;
  e.xclient.data.l[3] = 1;
  XSendEvent(_dpy, RootWindow(_dpy, _screen), False, SubstructureRedirectMask | SubstructureNotifyMask, &e);
}

// A dark window frame for dark themes, where the window manager follows GTK's hint
void MainWindow::SetThemeVariant()
{
  const Rgb bg = ActiveTheme(_model.set).c[TC_TopBackground];
  const bool dark = (RgbR(bg) * 299 + RgbG(bg) * 587 + RgbB(bg) * 114) / 1000 < 128;
  const char* v = dark ? "dark" : "light";
  XChangeProperty(_dpy, _win, XInternAtom(_dpy, "_GTK_THEME_VARIANT", False), _aUtf8, 8, PropModeReplace,
                  (const unsigned char*)v, (int)strlen(v));
}

// Popup colors from the theme: the display's colors for the menu, tooltips a bit lighter / darker
X11Popup::Colors MainWindow::PopupColors(bool tip) const
{
  const Theme& t = ActiveTheme(_model.set);
  const Rgb bg = t.c[TC_FnButton];
  const bool dark = (RgbR(bg) * 299 + RgbG(bg) * 587 + RgbB(bg) * 114) / 1000 < 128;
  X11Popup::Colors c;
  c.bg = dark ? Color(0.17f, 0.17f, 0.18f) : Color(0.98f, 0.98f, 0.98f);
  if (tip) c.bg = dark ? Color(0.22f, 0.22f, 0.23f) : Color(1, 1, 0.96f);
  c.fg = dark ? Color(0.93f, 0.93f, 0.93f) : Color(0.1f, 0.1f, 0.1f);
  c.dim = dark ? Color(0.45f, 0.45f, 0.45f) : Color(0.6f, 0.6f, 0.6f);
  c.hlBg = ToColor(t.c[TC_Accent]);
  c.hlFg = ToColor(t.c[TC_AccentText]);

  // An accent that hardly shows on the background (the System theme's grey one): a blue instead
  auto luma = [](Color x) { return x.r * 0.299f + x.g * 0.587f + x.b * 0.114f; };
  const float sat = std::max(c.hlBg.r, std::max(c.hlBg.g, c.hlBg.b)) - std::min(c.hlBg.r, std::min(c.hlBg.g, c.hlBg.b));
  if (std::fabs(luma(c.hlBg) - luma(c.bg)) < 0.25f && sat < 0.25f)
  {
    c.hlBg = dark ? Color(0.30f, 0.56f, 0.90f) : Color(0.21f, 0.52f, 0.89f);
    c.hlFg = Color(1, 1, 1);
  }
  c.border = dark ? Color(0.35f, 0.35f, 0.36f) : Color(0.7f, 0.7f, 0.7f);
  return c;
}

// ---------------------------------------------------------------------------
// Clipboard (the CLIPBOARD selection)
// ---------------------------------------------------------------------------

// Copy: this window owns the CLIPBOARD selection and hands the text out when asked
void MainWindow::SetClipboardText(const std::wstring& text)
{
  _clipText = CairoPainter::Utf8(text);
  XSetSelectionOwner(_dpy, _aClipboard, _win, _lastTime);
  _ownClipboard = XGetSelectionOwner(_dpy, _aClipboard) == _win;
  XFlush(_dpy);
}

// Another client asks for the selection's text (or the list of formats)
void MainWindow::OnSelectionRequest(const XSelectionRequestEvent& req)
{
  XSelectionEvent ev = {};
  ev.type = SelectionNotify;
  ev.requestor = req.requestor;
  ev.selection = req.selection;
  ev.target = req.target;
  ev.time = req.time;
  ev.property = None;
  const Atom prop = req.property != None ? req.property : req.target;    // (obsolete clients: no property)

  if (_ownClipboard && req.selection == _aClipboard)
  {
    if (req.target == _aTargets)
    {
      const Atom targets[] = { _aTargets, _aUtf8, _aTextPlainUtf8, _aText, _aTextPlain, XA_STRING };
      XChangeProperty(_dpy, req.requestor, prop, XA_ATOM, 32, PropModeReplace, (const unsigned char*)targets,
                      (int)(sizeof(targets) / sizeof(targets[0])));
      ev.property = prop;
    }
    else if (req.target == _aUtf8 || req.target == _aTextPlainUtf8 || req.target == _aText || req.target == _aTextPlain)
    {
      XChangeProperty(_dpy, req.requestor, prop, req.target == _aText ? _aUtf8 : req.target, 8, PropModeReplace,
                      (const unsigned char*)_clipText.data(), (int)_clipText.size());
      ev.property = prop;
    }
    else if (req.target == XA_STRING)
    {
      // Latin-1
      std::string latin;
      for (wchar_t c : CairoPainter::Wide(_clipText)) latin += c < 256 ? (char)c : '?';
      XChangeProperty(_dpy, req.requestor, prop, XA_STRING, 8, PropModeReplace, (const unsigned char*)latin.data(), (int)latin.size());
      ev.property = prop;
    }
  }

  XSendEvent(_dpy, req.requestor, False, 0, (XEvent*)&ev);
  XFlush(_dpy);
}

// Waits up to ms for an event of a type to this window; other events stay queued
bool MainWindow::WaitForEvent(int type, XEvent& out, int ms)
{
  const double end = NowMs() + ms;
  for (;;)
  {
    if (XCheckTypedWindowEvent(_dpy, _win, type, &out)) return true;

    // Someone may ask this window for its own selection meanwhile (a clipboard manager)
    XEvent req;
    if (XCheckTypedWindowEvent(_dpy, _win, SelectionRequest, &req)) { OnSelectionRequest(req.xselectionrequest); continue; }

    const double left = end - NowMs();
    if (left <= 0) return false;
    pollfd pfd = { ConnectionNumber(_dpy), POLLIN, 0 };
    XFlush(_dpy);
    poll(&pfd, 1, (int)std::ceil(std::min(left, 50.0)));
  }
}

// The CLIPBOARD selection's text in a format (UTF8_STRING, STRING); large ones come in INCR parts
bool MainWindow::ReadSelection(Atom selection, Atom target, std::string& out)
{
  XDeleteProperty(_dpy, _win, _aSelProp);
  XConvertSelection(_dpy, selection, target, _aSelProp, _win, _lastTime);
  XEvent ev;
  if (!WaitForEvent(SelectionNotify, ev, 1000) || ev.xselection.property == None) return false;

  Atom type;
  int format;
  unsigned long n, after;
  unsigned char* data = nullptr;
  if (XGetWindowProperty(_dpy, _win, _aSelProp, 0, 0x1000000, True, AnyPropertyType, &type, &format, &n, &after, &data) != Success)
    return false;

  if (type == _aIncr)
  {
    // Incremental: each part is a new value of the property, until an empty one
    if (data) XFree(data);
    out.clear();
    for (;;)
    {
      XEvent pe;
      do
      {
        if (!WaitForEvent(PropertyNotify, pe, 1000)) return !out.empty();
      } while (pe.xproperty.atom != _aSelProp || pe.xproperty.state != PropertyNewValue);

      data = nullptr;
      if (XGetWindowProperty(_dpy, _win, _aSelProp, 0, 0x1000000, True, AnyPropertyType, &type, &format, &n, &after, &data) != Success)
        return false;
      if (!data || n == 0) { if (data) XFree(data); return true; }
      out.append((const char*)data, n * (size_t)(format / 8));
      XFree(data);
    }
  }

  out.assign(data ? (const char*)data : "", data ? n * (size_t)(format / 8) : 0);
  if (data) XFree(data);
  if (type == XA_STRING)
  {
    // Latin-1 to UTF-8
    std::wstring w;
    for (unsigned char c : out) w += (wchar_t)c;
    out = CairoPainter::Utf8(w);
  }

  return true;
}

// Paste: the text of the CLIPBOARD selection (this window's own without asking), or of PRIMARY
// (the text selected anywhere) for a middle click
bool MainWindow::GetClipboardText(std::wstring& text)
{
  const Atom sel = _pastePrimary ? XA_PRIMARY : _aClipboard;
  if (!_pastePrimary && _ownClipboard && XGetSelectionOwner(_dpy, sel) == _win) { text = CairoPainter::Wide(_clipText); return true; }
  if (XGetSelectionOwner(_dpy, sel) == None) { text.clear(); return true; }

  std::string s;
  if (!ReadSelection(sel, _aUtf8, s) && !ReadSelection(sel, XA_STRING, s)) return false;
  text = CairoPainter::Wide(s);
  return true;
}

// On exit: a clipboard manager (if there is one) takes a copy of the text, so a copy outlives the app
void MainWindow::HandClipboardOver()
{
  if (!_ownClipboard || XGetSelectionOwner(_dpy, _aClipboard) != _win) return;
  if (XGetSelectionOwner(_dpy, _aClipManager) == None) return;

  XConvertSelection(_dpy, _aClipManager, _aSaveTargets, None, _win, _lastTime);
  XEvent ev;
  WaitForEvent(SelectionNotify, ev, 1000);   // (serves the manager's requests while waiting)
}

// ---------------------------------------------------------------------------
// Help, settings
// ---------------------------------------------------------------------------

// F1 / logo click: keyboard reference
void MainWindow::ShowHelp()
{
  HideTip();
  _help.SetStyle(_scale, PopupColors(false));
  _help.ShowText(L"cgCalc " CGCALC_VERSION_W, UiModel::HelpText(), _win);
}

// The settings window beside the calculator; changes apply at once, saved when it closes
void MainWindow::OpenSettings()
{
  HideTip();
  SettingsWindow::Host host;
  host.changed = [this] { ApplySettings(); };
  host.menu = [this](const std::vector<X11Popup::Item>& items, int x, int y) { return RunMenu(items, x, y); };
  host.startTipTimer = [this](unsigned ms) { SetTimer(TIMER_SETTINGS_TIP, ms); };
  host.closed = [this](bool) { ScheduleSave(); };
  _settings.Show(_model.set, _win, _scale, PopupColors(false), host);
}

// ---------------------------------------------------------------------------
// Commands
// ---------------------------------------------------------------------------

// A key pressed from the keyboard shows pressed for a moment
void MainWindow::Flash(int cmd)
{
  _view.SetFlashCmd(cmd);
  SetTimer(TIMER_FLASH, 110);
}

void MainWindow::StartTimer(UiModel::Timer, unsigned ms) { SetTimer(TIMER_HOLD, ms); }
void MainWindow::StopTimer(UiModel::Timer) { KillTimer(TIMER_HOLD); }

// Right-click menu: memory (on a memory line: recall / delete it), copy / paste, flip, undo / redo,
// always on top, settings, help
void MainWindow::ShowContextMenu(int rootX, int rootY, int mem)
{
  HideTip();
  const auto& vars = _model.calc.Variables();
  if (mem >= (int)vars.size()) mem = -1;
  std::vector<X11Popup::Item> memItems;
  if (mem >= 0)
  {
    memItems.push_back({ L"Recall " + vars[(size_t)mem].name, L"", IDM_MEM_RECALL });
    memItems.push_back({ L"Delete " + vars[(size_t)mem].name, L"", IDM_MEM_DELETE });
  }

  if (!vars.empty())
  {
    memItems.push_back({ L"Clear memory", L"", IDM_MEM_CLEAR });
    memItems.push_back({});
  }

  const size_t n = _model.ShownStack().size();
  std::vector<X11Popup::Item> items = {
    { L"Copy stack", L"Ctrl+Shift+C", IDM_COPY_STACK, n >= 1 },
    { L"Copy Z", L"", IDM_COPY_Z, n >= 3 },
    { L"Copy Y", L"", IDM_COPY_Y, n >= 2 },
    { L"Copy X", L"Ctrl+C", IDM_COPY, n >= 1 },
    { L"Paste", L"Ctrl+V", IDM_PASTE },
    {},
    { L"Flip stack", L"", IDM_FLIP, n >= 2 },
    {},
    { L"Undo", L"Ctrl+Z", IDM_UNDO, _model.calc.CanUndo() },
    { L"Redo", L"Ctrl+Y", IDM_REDO, _model.calc.CanRedo() },
    {},
    { L"Always on top", L"", IDM_TOPMOST, true, _model.set.topmost },
    { L"Settings...", L"", IDM_SETTINGS },
    { L"Keys & help", L"F1", IDM_HELP },
  };
  items.insert(items.begin(), memItems.begin(), memItems.end());

  switch (RunMenu(items, rootX, rootY))
  {
  case IDM_MEM_RECALL: _model.RecallMemory((size_t)mem); break;
  case IDM_MEM_DELETE: _model.DeleteMemory((size_t)mem); break;
  case IDM_MEM_CLEAR: _model.ClearMemory(); break;
  case IDM_COPY: _model.CopyX(); Redraw(); break;
  case IDM_COPY_Y: _model.CopyLevel(1); Redraw(); break;
  case IDM_COPY_Z: _model.CopyLevel(2); Redraw(); break;
  case IDM_COPY_STACK: _model.CopyStack(); Redraw(); break;
  case IDM_PASTE: _model.Paste(); ScheduleSave(); Redraw(); break;
  case IDM_FLIP: _model.DoCommand(OPC(Flip)); break;
  case IDM_UNDO: _model.DoCommand(C_Undo); break;
  case IDM_REDO: _model.DoCommand(C_Redo); break;
  case IDM_TOPMOST:
    _model.set.topmost = !_model.set.topmost;
    ApplySettings();
    if (_settings.Shown()) _settings.Refresh();
    ScheduleSave();
    break;
  case IDM_SETTINGS: _model.DoCommand(C_Settings); break;
  case IDM_HELP: ShowHelp(); break;
  }
}

// A menu at (rootX, rootY), modal like a Windows popup menu: the windows still draw meanwhile.
// Returns the chosen item's id, 0 if none.
int MainWindow::RunMenu(const std::vector<X11Popup::Item>& items, int rootX, int rootY)
{
  _menu.SetStyle(_scale, PopupColors(false));
  _menu.ShowMenu(items, rootX, rootY);
  while (_menu.Shown() && !_quit && !g_quitSignal)
  {
    while (XPending(_dpy) && _menu.Shown())
    {
      XEvent ev;
      XNextEvent(_dpy, &ev);
      if (_menu.HandleEvent(ev)) continue;
      if (ev.type == Expose || ev.type == ConfigureNotify || ev.type == SelectionRequest || ev.type == SelectionClear ||
          ev.type == ClientMessage)
        HandleEvent(ev);
    }

    if (!_menu.Shown()) break;
    Render();
    pollfd pfd = { ConnectionNumber(_dpy), POLLIN, 0 };
    poll(&pfd, 1, 100);
  }

  _menu.Hide();
  return std::max(0, _menu.Result());
}

// ---------------------------------------------------------------------------
// Stack line drag handle, digits
// ---------------------------------------------------------------------------

// Roll a clicked digit of the entry. Clicking X only moves it into the entry line for editing.
void MainWindow::ClickDigit(int i, int dir)
{
  if (!_model.calc.HasEntry())
  {
    _model.calc.EditX(_model.ShownX());
    ScheduleSave();
    Redraw();
    return;
  }

  _model.calc.RollEntryDigit((size_t)i, dir);
  ScheduleSave();
  Redraw();
}

// The window is maximized (vertically): dragging the handle then doesn't resize it
bool MainWindow::Maximized()
{
  Atom type;
  int format;
  unsigned long n, after;
  unsigned char* data = nullptr;
  bool max = false;
  if (XGetWindowProperty(_dpy, _win, _aNetState, 0, 64, False, XA_ATOM, &type, &format, &n, &after, &data) == Success && data)
  {
    const Atom* a = (const Atom*)data;
    for (unsigned long i = 0; i < n; i++) if (a[i] == _aNetMaxV) max = true;
  }

  if (data) XFree(data);
  return max;
}

// Shrink the window to just the display (its lines at their current size), or bring the keys back
// at the size from before (this session's, or the saved one)
void MainWindow::ToggleDisplayOnly()
{
  int x, y, w, h;
  if (Maximized() || !ClientRootRect(x, y, w, h)) return;

  if (_view.GetLayout().collapsed)
  {
    int nw = w, nh = std::max(h, w * 16 / 9);    // (no earlier size known)
    if (_hasRestore) { nw = _restore.right - _restore.left; nh = _restore.bottom - _restore.top; }
    else if (_model.set.fullWindow.right > _model.set.fullWindow.left + 100)
    {
      nw = _model.set.fullWindow.right - _model.set.fullWindow.left;
      nh = _model.set.fullWindow.bottom - _model.set.fullWindow.top;
    }

    const int sw = DisplayWidth(_dpy, _screen), sh = DisplayHeight(_dpy, _screen);
    x = std::max(0, std::min(x, sw - nw));
    y = std::max(0, std::min(y, sh - nh));
    XMoveResizeWindow(_dpy, _win, x, y, (unsigned)nw, (unsigned)nh);
    _hasRestore = false;
  }
  else
  {
    _restore = { x, y, x + w, y + h };
    _hasRestore = true;
    _model.set.fullWindow = _restore;
    _model.set.displayOnly = true;
    _view.ResetDisplayOnlyHeight();
    XResizeWindow(_dpy, _win, (unsigned)w, (unsigned)std::max(1L, std::lround(_view.DisplayOnlyHeight())));
  }

  ScheduleSave();
}

// Drag handle pressed: dragging changes the number of stack lines
void MainWindow::StartDrag(int rootY)
{
  _view.SetDragging(true);
  _capture = true;
  _dragStartY = rootY;
  _dragStartDepth = _model.set.ActiveDepth();
  _dragLinePx = _view.GetLayout().unit * _view.DisplayLineRows();
  ClientRootRect(_dragX, _dragY, _dragW, _dragH);
  Redraw();
}

// Dragging up adds stack lines (the window grows in the portrait layout, see below)
void MainWindow::DragHandle(int rootY)
{
  int steps = (int)std::lround((_dragStartY - rootY) / std::max(1.f, _dragLinePx));
  int depth = std::max(1, std::min(16, _dragStartDepth + steps));
  if (_view.GetLayout().wide) depth = std::max(3, depth);     // the wide layout shows at least 3 lines
  if (depth == _model.set.ActiveDepth()) return;

  _model.set.ActiveDepth() = depth;

  // Portrait: the window grows upwards, so the keypad keeps its size. Wide layout (or maximized):
  // the window stays as it is and the display fits more lines.
  if (!Maximized() && !_view.GetLayout().wide)
  {
    const int dh = (int)std::lround((depth - _dragStartDepth) * _dragLinePx);
    XMoveResizeWindow(_dpy, _win, _dragX, _dragY - dh, (unsigned)_dragW, (unsigned)std::max(1, _dragH + dh));
  }

  Redraw();
}

// ---------------------------------------------------------------------------
// Tooltips
// ---------------------------------------------------------------------------

void MainWindow::HideTip()
{
  KillTimer(TIMER_TIP);
  KillTimer(TIMER_TIP_HIDE);
  _tip.Hide();
  _tipPending.clear();
}

// The tooltip for what is under the pointer: a key's description (after a second, if tooltips
// are on) or the exact value of a truncated stack line (sooner, always)
void MainWindow::UpdateTips(int x, int y)
{
  int key = -2;
  std::wstring text;
  int delay = kTipDelayMs;
  const auto& tips = _view.ValueTips();
  for (size_t i = 0; i < tips.size(); i++)
    if (tips[i].rc.Contains((float)x, (float)y)) { key = -3 - (int)i; text = tips[i].text; delay = kValueTipDelayMs; break; }

  if (key == -2 && _model.set.showTooltips && !_tipSuppressed && !_capture)
  {
    const int h = _view.HitTest(x, y);
    if (h >= 0)
    {
      key = h;
      text = _model.Describe(_view.GetLayout().buttons[(size_t)h].cmd);
    }
  }

  if (text.empty()) key = -2;
  if (key == _tipKey && (_tip.Shown() ? _tip.TipText() == text : _tipPending == text)) return;

  // Another key: a shown tooltip moves on to it at once, else after the delay
  const bool wasShown = _tip.Shown();
  HideTip();
  _tipKey = key;
  if (key == -2) return;
  _tipPending = text;
  SetTimer(TIMER_TIP, wasShown ? 1 : delay);
}

// ---------------------------------------------------------------------------
// Input
// ---------------------------------------------------------------------------

// X key symbol → model key code. Letters and digits go by the key (the symbol without Shift or
// AltGr), everything else by what the key gives now (the keypad follows Num Lock).
static int SymToKey(KeySym base, KeySym sym)
{
  if (base >= XK_a && base <= XK_z) return (int)('A' + (base - XK_a));
  if (base >= XK_A && base <= XK_Z) return (int)base;
  if (base >= XK_0 && base <= XK_9) return (int)base;
  if (sym >= XK_F1 && sym <= XK_F12) return UiModel::KeyF((int)(sym - XK_F1) + 1);

  switch (sym)
  {
  case XK_BackSpace: return UiModel::Key_Back;
  case XK_Tab: case XK_ISO_Left_Tab: case XK_KP_Tab: return UiModel::Key_Tab;
  case XK_Return: case XK_KP_Enter: return UiModel::Key_Enter;
  case XK_Escape: return UiModel::Key_Escape;
  case XK_Left: case XK_KP_Left: return UiModel::Key_Left;
  case XK_Right: case XK_KP_Right: return UiModel::Key_Right;
  case XK_Up: case XK_KP_Up: return UiModel::Key_Up;
  case XK_Down: case XK_KP_Down: return UiModel::Key_Down;
  case XK_Home: case XK_KP_Home: return UiModel::Key_Home;
  case XK_End: case XK_KP_End: return UiModel::Key_End;
  case XK_Delete: case XK_KP_Delete: return UiModel::Key_Delete;
  case XK_KP_Multiply: return UiModel::Key_NumMul;
  case XK_KP_Divide: return UiModel::Key_NumDiv;
  case XK_Shift_L: case XK_Shift_R: return UiModel::Key_Shift;
  case XK_Control_L: case XK_Control_R: return UiModel::Key_Ctrl;
  case XK_Alt_L: case XK_Alt_R: case XK_Meta_L: case XK_Meta_R: return UiModel::Key_Alt;
  }

  return UiModel::Key_None;
}

// A key down / up: the model gets the key, then (unless it swallowed it) the characters it typed
void MainWindow::OnKey(XKeyEvent& ev, bool down)
{
  _lastTime = ev.time;
  const KeySym base = XkbKeycodeToKeysym(_dpy, (KeyCode)ev.keycode, 0, 0);
  const unsigned id = ev.keycode;

  if (!down)
  {
    KeySym sym = NoSymbol;
    char buf[8];
    XLookupString(&ev, buf, sizeof(buf), &sym, nullptr);
    _keysDown.erase(id);
    if (_model.OnKeyUp(SymToKey(base, sym), { id, false }) != KeyResult::NotHandled) return;
    return;
  }

  // The characters (through the input method: composed with dead keys) and the key's symbol
  char buf[64];
  KeySym sym = NoSymbol;
  int n;
  if (_xic)
  {
    Status st;
    n = Xutf8LookupString(_xic, &ev, buf, sizeof(buf) - 1, &sym, &st);
    if (st == XBufferOverflow) n = 0;
    if (st != XLookupChars && st != XLookupBoth) n = 0;
    if (st != XLookupKeySym && st != XLookupBoth) sym = NoSymbol;
  }
  else
  {
    n = XLookupString(&ev, buf, sizeof(buf) - 1, &sym, nullptr);
    std::wstring w;     // Latin-1 → UTF-8
    for (int i = 0; i < n; i++) w += (wchar_t)(unsigned char)buf[i];
    const std::string u = CairoPainter::Utf8(w);
    n = (int)std::min(u.size(), sizeof(buf) - 1);
    memcpy(buf, u.data(), (size_t)n);
  }

  buf[std::max(0, n)] = 0;
  const bool repeat = id && _keysDown.count(id) > 0;
  if (id) _keysDown.insert(id);

  const int key = id ? SymToKey(base, sym) : UiModel::Key_None;
  KeyMods m;
  m.shift = (ev.state & ShiftMask) != 0 || key == UiModel::Key_Shift;
  m.ctrl = (ev.state & ControlMask) != 0 || key == UiModel::Key_Ctrl;
  m.alt = (ev.state & Mod1Mask) != 0 || key == UiModel::Key_Alt;
  const KeyPress kp = { id, repeat };

  KeyResult r = KeyResult::NotHandled;
  if (key != UiModel::Key_None) r = _model.OnKeyDown(key, m, kp);
  if (r == KeyResult::Swallow || n <= 0) return;

  // (Delete gives DEL as a character; Windows gives none)
  for (wchar_t ch : CairoPainter::Wide(std::string(buf, (size_t)n)))
    if (ch != 0x7F) _model.OnChar(ch, m, kp);
}

// The left button is no longer held for a press, slide, drag or display click (Windows: WM_CAPTURECHANGED)
void MainWindow::EndCapture()
{
  _capture = false;
  if (_dispPress)
  {
    _dispPress = _dispScrolling = false;
    return;
  }

  _model.PressEnded();
  _slide = PageSlide();
  if (_view.GetInput().pressed != -1 || _view.GetInput().dragging)
  {
    if (_view.GetInput().dragging) ScheduleSave();
    _view.SetPressed(-1);
    _view.SetDragging(false);
    Redraw();
  }
}

// The pointer shape for what is under it
void MainWindow::UpdateCursor(int x, int y)
{
  Cursor c = _curArrow;
  if (_view.GetInput().dragging || _dispScrolling || _view.InHandle(x, y)) c = _curSizeNS;
  else if (_view.EntryDigitAt(x, y) >= 0 || _view.LogoAt(x, y) || _view.MemoryAt(x, y) >= 0) c = _curHand;
  if (c != _curShown) { XDefineCursor(_dpy, _win, c); _curShown = c; }
}

void MainWindow::OnMotion(int x, int y, int rootY)
{
  _mouseX = x;
  _mouseY = y;
  if (_view.GetInput().dragging)
  {
    DragHandle(rootY);
    return;
  }

  if (_slide.pageBit && _view.GetInput().pressed != -1)
  {
    const int hit = _view.HitTest(x, y);
    int t = hit;
    if (t == _slide.index || (t >= 0 && _view.GetLayout().buttons[(size_t)t].cmd == C_Logo)) t = -1;

    // Drawn pressed: the key under the mouse; between keys none (-2: still pressing)
    const int shown = t >= 0 ? t : hit == _slide.index ? _slide.index : -2;
    if (shown != _view.GetInput().pressed) { _view.SetPressed(shown); RedrawKeys(); }
    if (t != _slide.target)
    {
      _slide.target = t;
      if (t >= 0)
      {
        _slide.slid = true;

        // The other page key: its page opens now, to slide on to its keys
        const int bit = PageBitOf(_view.GetLayout().buttons[(size_t)t].cmd);
        if (bit && !(_slide.slidPages & bit))
        {
          _slide.slidPages |= bit;
          if (!(PageState() & bit)) _model.DoCommand(_view.GetLayout().buttons[(size_t)t].cmd);
        }
      }

      Redraw();
    }
  }

  if (_dispPress)
  {
    const int dy = y - _dispPressY;
    if (!_dispScrolling && std::abs(dy) >= kDragPx) _dispScrolling = true;
    if (_dispScrolling)
    {
      _view.SetStackScroll(_dispPressScroll + (float)dy, false);
      UpdateCursor(x, y);
      Redraw();
    }

    return;
  }

  UpdateCursor(x, y);
  const bool onHandle = _view.InHandle(x, y);
  const int h = onHandle ? -1 : _view.HitTest(x, y);
  if (h != _view.GetInput().hover || onHandle != _view.GetInput().handleHover)
  {
    if (h != _view.GetInput().hover) _tipSuppressed = false;
    const bool handle = onHandle != _view.GetInput().handleHover;
    _view.SetHover(h);
    _view.SetHandleHover(onHandle);

    // (without hover effects nothing changes on screen; the handle is drawn with the display)
    if (_model.set.hoverEffects) { if (handle) Redraw(); else RedrawKeys(); }
  }

  UpdateTips(x, y);
}

void MainWindow::OnLeave()
{
  _mouseX = _mouseY = -1;
  _tipSuppressed = false;
  HideTip();
  _tipKey = -2;
  if (_view.GetInput().hover != -1 || _view.GetInput().handleHover)
  {
    const bool handle = _view.GetInput().handleHover;
    _view.SetHover(-1);
    _view.SetHandleHover(false);
    if (_model.set.hoverEffects) { if (handle) Redraw(); else RedrawKeys(); }
  }
}

void MainWindow::OnButtonDown(const XButtonEvent& ev)
{
  _lastTime = ev.time;
  const int x = ev.x, y = ev.y;
  _mouseX = x;
  _mouseY = y;
  HideTip();

  // The wheel over the display scrolls the stack a line per notch (up: the levels above)
  if (ev.button == Button4 || ev.button == Button5)
  {
    if (!_view.InDisplay(x, y) || _dispPress) return;
    const float lines = ev.button == Button4 ? 1.f : -1.f;
    _view.SetStackScroll(_view.StackScrollTarget() + lines * _view.StackLineHeight(), true);
    Redraw();
    return;
  }

  // Middle click: paste the selected text (PRIMARY), the Linux way
  if (ev.button == Button2)
  {
    if (_capture) return;
    _pastePrimary = true;
    _model.Paste();
    _pastePrimary = false;
    ScheduleSave();
    Redraw();
    return;
  }

  if (ev.button == Button3)
  {
    const int ch = _view.EntryDigitAt(x, y);
    if (ch >= 0) { ClickDigit(ch, -1); _rightHandled = true; }
    return;
  }

  if (ev.button != Button1 || _capture) return;

  if (_view.InHandle(x, y))
  {
    // A double-click shrinks the window to the display or brings the keys back (Windows: also the title bar)
    if (_lastHandleClick && ev.time - _lastHandleClick < 400) { _lastHandleClick = 0; ToggleDisplayOnly(); }
    else { _lastHandleClick = ev.time; StartDrag(ev.y_root); }
    return;
  }

  // On the display: a digit click happens on release, unless the mouse was dragged to scroll
  if (_view.InDisplay(x, y))
  {
    _dispPress = true;
    _dispScrolling = false;
    _dispDigit = _view.EntryDigitAt(x, y);
    _dispMem = _view.MemoryAt(x, y);
    _dispPressY = y;
    _dispPressScroll = _view.StackScroll();
    _capture = true;
    return;
  }

  if (_view.LogoAt(x, y)) { ShowHelp(); return; }

  const int h = _view.HitTest(x, y);
  if (h < 0) return;

  // No tooltip popping up again for the clicked button until the mouse leaves it
  _tipSuppressed = true;
  _view.SetPressed(h);
  _slide = PageSlide();
  _slide.pageBit = PageBitOf(_view.GetLayout().buttons[(size_t)h].cmd);
  _slide.pagesBefore = PageState();
  _slide.index = h;
  _capture = true;
  _model.PressKey(_view.GetLayout().buttons[(size_t)h].cmd);
}

void MainWindow::OnButtonUp(const XButtonEvent& ev)
{
  _lastTime = ev.time;
  if (ev.button == Button3)
  {
    if (_rightHandled) { _rightHandled = false; return; }   // skip the context menu
    if (!_capture) ShowContextMenu(ev.x_root, ev.y_root, _view.MemoryAt(ev.x, ev.y));
    return;
  }

  if (ev.button != Button1 || !_capture) return;

  if (_dispPress)
  {
    const bool click = !_dispScrolling && _dispDigit >= 0;
    const int ch = _dispDigit, mem = _dispScrolling ? -1 : _dispMem;
    EndCapture();
    if (click) ClickDigit(ch, +1);
    else if (mem >= 0) _model.RecallMemory((size_t)mem);
    UpdateCursor(ev.x, ev.y);
    return;
  }

  if (_slide.slid)
  {
    // The end of a slide from 2nd / vec: the key under the mouse runs (a page key: nothing)
    const PageSlide sl = _slide;
    _slide = PageSlide();
    const auto& buttons = _view.GetLayout().buttons;
    const Button* b = sl.target >= 0 && sl.target < (int)buttons.size() ? &buttons[(size_t)sl.target] : nullptr;
    if (b && b->enabled && !PageBitOf(b->cmd)) _model.PressKey(b->cmd);
    _model.SecondOffAfterClick();
    for (int bit : { 1, 2 })
      if ((PageState() & bit) != (sl.pagesBefore & bit)) _model.DoCommand(bit == 1 ? C_Second : C_VecPage);

    EndCapture();
    return;
  }

  _slide = PageSlide();
  EndCapture();
  _model.SecondOffAfterClick();
  UpdateCursor(ev.x, ev.y);
}

void MainWindow::OnTimer(int id)
{
  switch (id)
  {
  case TIMER_FLASH: _view.SetFlashCmd(0); Redraw(); break;
  case TIMER_SAVE: SaveNow(); break;
  case TIMER_BLINK: Redraw(); break;
  case TIMER_HOLD:
    _model.OnHoldTimer(_view.GetInput().pressed >= 0,
                       _view.GetInput().pressed >= 0 && _view.HitTest(_mouseX, _mouseY) == _view.GetInput().pressed);
    break;
  case TIMER_TIP:
    if (!_tipPending.empty() && _mouseX >= 0)
    {
      _tip.SetStyle(_scale, PopupColors(true));
      _tip.ShowTip(_tipPending, _lastRootX, _lastRootY);
      SetTimer(TIMER_TIP_HIDE, kTipShowMs);
    }
    break;
  case TIMER_TIP_HIDE: _tip.Hide(); _tipPending.clear(); break;
  case TIMER_SIZE_END:
    // Drawn again with the full look. Resized until the keys went: they come back (handle double-click)
    // at the size from before the resize.
    _view.SetSizing(false);
    _fullFrame = true;
    if (!_view.GetLayout().collapsed) _hasRestore = false;
    else if (_sizeStartFull) { _restore = _sizeStart; _hasRestore = true; }
    break;
  case TIMER_SYNC: if (_syncPending) _syncReady = true; break;
  case TIMER_SETTINGS_TIP: _settings.OnTipTimer(); break;
  }
}

// Milliseconds to the next timer (-1: none)
int MainWindow::PollTimeout() const
{
  if (_timers.empty()) return -1;
  double first = 1e300;
  for (const auto& t : _timers) first = std::min(first, t.second);
  return (int)std::max(0.0, std::ceil(first - NowMs()));
}

void MainWindow::Close()
{
  KillTimer(TIMER_SAVE);
  SaveNow();
  HandClipboardOver();
  _quit = true;
}

void MainWindow::HandleEvent(XEvent& ev)
{
  if (_tip.Shown() && ev.xany.window == _tip.Win()) { _tip.HandleEvent(ev); return; }
  if (_help.Shown() && ev.xany.window == _help.Win()) { _help.HandleEvent(ev); return; }
  if (_settings.HandleEvent(ev)) return;
  if (ev.xany.window != _win) return;

  switch (ev.type)
  {
  case Expose:
    if (_backSurf && _backW >= _W && _backH >= _H && !_fullFrame)
      _exposed.push_back({ (short)ev.xexpose.x, (short)ev.xexpose.y, (unsigned short)ev.xexpose.width, (unsigned short)ev.xexpose.height });
    else _fullFrame = true;
    break;

  case ConfigureNotify:
    if (ev.xconfigure.width != _W || ev.xconfigure.height != _H)
    {
      if (!_view.GetInput().sizing)
      {
        int x, y, w, h;
        _sizeStartFull = !_view.GetLayout().collapsed && ClientRootRect(x, y, w, h);
        if (_sizeStartFull) _sizeStart = { x, y, x + w, y + h };
      }

      _W = ev.xconfigure.width;
      _H = ev.xconfigure.height;
      _fullFrame = true;
      HideTip();

      // Resizing: the fast look until the size has stayed still for a moment (not while the stack
      // line handle drags: the app sizes the window itself, as on Windows)
      if (_mapped && !_view.GetInput().dragging)
      {
        _view.SetSizing(true);
        SetTimer(TIMER_SIZE_END, kSizingEndMs);
      }
    }

    if (_syncPending) _syncReady = true;
    break;

  case MapNotify: _mapped = true; _fullFrame = true; break;
  case UnmapNotify: _mapped = false; break;

  case XEvKeyPress:
    HideTip();
    OnKey(ev.xkey, true);
    break;

  case XEvKeyRelease:
    OnKey(ev.xkey, false);
    break;

  case FocusIn:
    if (_xic) XSetICFocus(_xic);
    break;

  case FocusOut:
    if (ev.xfocus.mode == NotifyGrab || ev.xfocus.mode == NotifyUngrab) break;   // (a menu's keyboard grab)
    if (_xic) XUnsetICFocus(_xic);
    _keysDown.clear();
    _model.OnFocusLost();
    break;

  case MotionNotify:
  {
    // Only the latest of queued motion events
    while (XCheckTypedWindowEvent(_dpy, _win, MotionNotify, &ev)) {}
    _lastTime = ev.xmotion.time;
    _lastRootX = ev.xmotion.x_root;
    _lastRootY = ev.xmotion.y_root;
    OnMotion(ev.xmotion.x, ev.xmotion.y, ev.xmotion.y_root);
    break;
  }

  case LeaveNotify:
    if (ev.xcrossing.mode == NotifyNormal && !_capture) OnLeave();
    break;

  case ButtonPress: OnButtonDown(ev.xbutton); break;
  case ButtonRelease: OnButtonUp(ev.xbutton); break;

  case SelectionRequest: OnSelectionRequest(ev.xselectionrequest); break;
  case SelectionClear:
    if (ev.xselectionclear.selection == _aClipboard) { _ownClipboard = false; _clipText.clear(); }
    break;

  case ClientMessage:
    if (ev.xclient.message_type != _aWmProtocols) break;
    if ((Atom)ev.xclient.data.l[0] == _aWmDelete) Close();
    else if ((Atom)ev.xclient.data.l[0] == _aSyncRequest && _syncCounter)
    {
      // The value to set once the next size is drawn (the size change comes next, or none at all)
      XSyncIntsToValue(&_syncValue, (unsigned)ev.xclient.data.l[2], (int)ev.xclient.data.l[3]);
      _syncPending = true;
      _syncReady = false;
      SetTimer(TIMER_SYNC, kSyncWaitMs);
    }
    break;
  }
}

// ---------------------------------------------------------------------------
// Entry point
// ---------------------------------------------------------------------------

// The window icon (_NET_WM_ICON): the PNGs in AppIcon.h as 32-bit ARGB, not premultiplied
void MainWindow::SetWindowIcon()
{
  struct Reader { const unsigned char* p; unsigned left; };
  std::vector<unsigned long> data;     // (format 32 properties are longs in Xlib)
  for (const AppIconPng& icon : kAppIcons)
  {
    Reader r = { icon.data, icon.len };
    cairo_surface_t* s = cairo_image_surface_create_from_png_stream(
      [](void* closure, unsigned char* out, unsigned len) -> cairo_status_t
      {
        Reader* rd = (Reader*)closure;
        if (len > rd->left) return CAIRO_STATUS_READ_ERROR;
        memcpy(out, rd->p, len);
        rd->p += len;
        rd->left -= len;
        return CAIRO_STATUS_SUCCESS;
      }, &r);

    if (cairo_surface_status(s) == CAIRO_STATUS_SUCCESS && cairo_image_surface_get_format(s) == CAIRO_FORMAT_ARGB32)
    {
      const int w = cairo_image_surface_get_width(s), h = cairo_image_surface_get_height(s);
      const int stride = cairo_image_surface_get_stride(s);
      const unsigned char* px = cairo_image_surface_get_data(s);
      data.push_back((unsigned long)w);
      data.push_back((unsigned long)h);
      for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
        {
          const uint32_t c = *(const uint32_t*)(px + y * stride + x * 4);
          const uint32_t a = c >> 24;
          uint32_t r8 = (c >> 16) & 255, g8 = (c >> 8) & 255, b8 = c & 255;
          if (a && a < 255) { r8 = r8 * 255 / a; g8 = g8 * 255 / a; b8 = b8 * 255 / a; }
          data.push_back((unsigned long)((a << 24) | (r8 << 16) | (g8 << 8) | b8));
        }
    }

    cairo_surface_destroy(s);
  }

  if (!data.empty())
    XChangeProperty(_dpy, _win, XInternAtom(_dpy, "_NET_WM_ICON", False), XA_CARDINAL, 32, PropModeReplace,
                    (const unsigned char*)data.data(), (int)data.size());
}

// The window at its saved place and size (or the default size), with its properties
bool MainWindow::CreateMainWindow()
{
  _screen = DefaultScreen(_dpy);
  _visual = DefaultVisual(_dpy, _screen);
  _depth = DefaultDepth(_dpy, _screen);

  // Scale by the desktop's font dpi (Xft.dpi), as Windows scales by its dpi
  XrmInitialize();
  if (const char* rm = XResourceManagerString(_dpy))
  {
    XrmDatabase db = XrmGetStringDatabase(rm);
    char* type = nullptr;
    XrmValue v;
    if (db && XrmGetResource(db, "Xft.dpi", "Xft.Dpi", &type, &v) && v.addr)
    {
      const double dpi = atof(v.addr);
      if (dpi >= 48 && dpi <= 480) _scale = (float)(dpi / 96);
    }

    if (db) XrmDestroyDatabase(db);
  }

  const int sw = DisplayWidth(_dpy, _screen), sh = DisplayHeight(_dpy, _screen);
  int w = (int)std::lround(454 * _scale), h = (int)std::lround(768 * _scale);
  int x = (sw - w) / 2, y = std::max(0, (sh - h) / 2);
  bool placed = false;
  const IntRect& r = _model.set.window;
  if (r.right - r.left > 100 && r.bottom - r.top > 100 && r.left < sw - 40 && r.top < sh - 40 && r.right > 40 && r.bottom > 40)
  {
    x = r.left; y = r.top; w = r.right - r.left; h = r.bottom - r.top;
    placed = true;
  }

  XSetWindowAttributes a = {};
  a.background_pixmap = None;     // everything is painted from the back buffer
  a.bit_gravity = NorthWestGravity;
  a.event_mask = ExposureMask | StructureNotifyMask | KeyPressMask | KeyReleaseMask | ButtonPressMask | ButtonReleaseMask |
                 PointerMotionMask | LeaveWindowMask | EnterWindowMask | FocusChangeMask | PropertyChangeMask;
  _win = XCreateWindow(_dpy, RootWindow(_dpy, _screen), x, y, (unsigned)w, (unsigned)h, 0, _depth, InputOutput, _visual,
                       CWBackPixmap | CWBitGravity | CWEventMask, &a);
  if (!_win) return false;
  _W = w;
  _H = h;

  // Cairo's RGB24 is 32-bit pixels 0x00RRGGBB in the machine's byte order: usable as is on a 24-bit
  // TrueColor visual with those masks (practically every desktop); MIT-SHM if the server has it
  _imageOk = (_visual->c_class == TrueColor && (_depth == 24 || _depth == 32) && _visual->red_mask == 0xFF0000 &&
              _visual->green_mask == 0xFF00 && _visual->blue_mask == 0xFF);
  if (_imageOk)
  {
    // (the server's image byte order must match this machine's)
    const int one = 1;
    const bool little = *(const char*)&one == 1;
    if (ImageByteOrder(_dpy) != (little ? LSBFirst : MSBFirst)) _imageOk = false;
  }

  _shmOk = _imageOk && XShmQueryExtension(_dpy);
  if (getenv("CGCALC_NOSHM")) _shmOk = false;
  if (getenv("CGCALC_XRENDER")) _imageOk = _shmOk = false;

  // Atoms
  auto atom = [this](const char* n) { return XInternAtom(_dpy, n, False); };
  _aWmDelete = atom("WM_DELETE_WINDOW");
  _aWmProtocols = atom("WM_PROTOCOLS");
  _aClipboard = atom("CLIPBOARD");
  _aUtf8 = atom("UTF8_STRING");
  _aTargets = atom("TARGETS");
  _aText = atom("TEXT");
  _aTextPlain = atom("text/plain");
  _aTextPlainUtf8 = atom("text/plain;charset=utf-8");
  _aIncr = atom("INCR");
  _aSelProp = atom("CGCALC_SELECTION");
  _aNetState = atom("_NET_WM_STATE");
  _aNetAbove = atom("_NET_WM_STATE_ABOVE");
  _aNetMaxV = atom("_NET_WM_STATE_MAXIMIZED_VERT");
  _aClipManager = atom("CLIPBOARD_MANAGER");
  _aSaveTargets = atom("SAVE_TARGETS");
  _aSyncRequest = atom("_NET_WM_SYNC_REQUEST");

  // Window manager protocols: close, and drawing in step with resizing (if the server has XSync)
  int syncEvent, syncError, syncMajor, syncMinor;
  if (XSyncQueryExtension(_dpy, &syncEvent, &syncError) && XSyncInitialize(_dpy, &syncMajor, &syncMinor))
  {
    XSyncValue zero;
    XSyncIntToValue(&zero, 0);
    _syncCounter = XSyncCreateCounter(_dpy, zero);
  }

  Atom protocols[] = { _aWmDelete, _aSyncRequest };
  XSetWMProtocols(_dpy, _win, protocols, _syncCounter ? 2 : 1);
  if (_syncCounter)
  {
    const long counter = (long)_syncCounter;
    XChangeProperty(_dpy, _win, atom("_NET_WM_SYNC_REQUEST_COUNTER"), XA_CARDINAL, 32, PropModeReplace,
                    (const unsigned char*)&counter, 1);
  }

  // Title, class, pid
  const char* title = "cgCalc";
  XStoreName(_dpy, _win, title);
  XChangeProperty(_dpy, _win, atom("_NET_WM_NAME"), _aUtf8, 8, PropModeReplace, (const unsigned char*)title, (int)strlen(title));
  XClassHint ch = { (char*)"cgCalc", (char*)"cgCalc" };
  XSetClassHint(_dpy, _win, &ch);
  const long pid = (long)getpid();
  XChangeProperty(_dpy, _win, atom("_NET_WM_PID"), XA_CARDINAL, 32, PropModeReplace, (const unsigned char*)&pid, 1);

  // Size hints: the minimum size; the saved position is the client area's (static gravity)
  XSizeHints* sz = XAllocSizeHints();
  sz->flags = PMinSize | PWinGravity | (placed ? (USPosition | USSize) : PSize);
  sz->min_width = (int)std::lround(220 * _scale);
  sz->min_height = (int)std::lround(120 * _scale);
  sz->win_gravity = StaticGravity;
  sz->x = x; sz->y = y; sz->width = w; sz->height = h;
  XSetWMNormalHints(_dpy, _win, sz);
  XFree(sz);

  XWMHints* wm = XAllocWMHints();
  wm->flags = InputHint | StateHint;
  wm->input = True;
  wm->initial_state = NormalState;
  XSetWMHints(_dpy, _win, wm);
  XFree(wm);

  SetTopmost(_model.set.topmost, false);
  SetThemeVariant();
  SetBackgroundColor();
  SetWindowIcon();

  // Input method (dead keys, compose)
  _xim = XOpenIM(_dpy, nullptr, nullptr, nullptr);
  if (_xim)
  {
    _xic = XCreateIC(_xim, XNInputStyle, XIMPreeditNothing | XIMStatusNothing, XNClientWindow, _win, XNFocusWindow, _win, nullptr);
    if (_xic)
    {
      long mask = 0;
      XGetICValues(_xic, XNFilterEvents, &mask, nullptr);
      XSelectInput(_dpy, _win, a.event_mask | mask);
    }
  }

  // Auto-repeat without the key-up events in between (a held key is seen as held)
  Bool supported = False;
  XkbSetDetectableAutoRepeat(_dpy, True, &supported);

  _curArrow = XCreateFontCursor(_dpy, XC_left_ptr);
  _curHand = XCreateFontCursor(_dpy, XC_hand2);
  _curSizeNS = XCreateFontCursor(_dpy, XC_sb_v_double_arrow);
  XDefineCursor(_dpy, _win, _curArrow);
  _curShown = _curArrow;

  XMapWindow(_dpy, _win);
  if (placed) XMoveWindow(_dpy, _win, x, y);     // (some window managers only take it after mapping)
  return true;
}

// Settings, the window at its saved place, the event loop; saved on exit
int MainWindow::Run()
{
  // Characters from the input method are UTF-8 whatever the locale (only LC_CTYPE: numbers stay "C")
  if (!setlocale(LC_CTYPE, "") || !XSupportsLocale()) setlocale(LC_CTYPE, "C.UTF-8");
  XSetLocaleModifiers("");

  _dpy = XOpenDisplay(nullptr);
  if (!_dpy)
  {
    fprintf(stderr, "cgCalc: cannot open the X display (DISPLAY=%s)\n", getenv("DISPLAY") ? getenv("DISPLAY") : "");
    return 1;
  }

  _model.SetHost(this);
  LoadAll(_model.set, _model.calc);
  SetSystemAccent(0, false);
  ApplyCalcSettings(_model.set, _model.calc);
  if (!CreateMainWindow()) { XCloseDisplay(_dpy); return 1; }

  signal(SIGINT, OnQuitSignal);
  signal(SIGTERM, OnQuitSignal);
  signal(SIGHUP, OnQuitSignal);

  const int fd = ConnectionNumber(_dpy);
  while (!_quit)
  {
    if (g_quitSignal) { Close(); break; }

    while (XPending(_dpy) && !_quit)
    {
      XEvent ev;
      XNextEvent(_dpy, &ev);
      if (XFilterEvent(&ev, None)) continue;
      HandleEvent(ev);
    }

    if (_quit) break;

    // Timers that are due
    const double now = NowMs();
    std::vector<int> due;
    for (const auto& t : _timers) if (t.second <= now) due.push_back(t.first);
    for (int id : due) { KillTimer(id); OnTimer(id); }

    if (_fullFrame || _dirtyDisplay || _dirtyKeys || !_exposed.empty()) Render();
    if (_syncPending && _syncReady) AckSync();
    XFlush(_dpy);
    if (XPending(_dpy)) continue;

    pollfd pfd = { fd, POLLIN, 0 };
    poll(&pfd, 1, PollTimeout());
  }

  _tip.Hide();
  _help.Hide();
  _menu.Hide();
  _settings.Destroy();
  ReleaseBuffer();
  if (_syncCounter) XSyncDestroyCounter(_dpy, _syncCounter);
  if (_xic) XDestroyIC(_xic);
  if (_xim) XCloseIM(_xim);
  XDestroyWindow(_dpy, _win);
  XCloseDisplay(_dpy);
  return 0;
}

int main()
{
  static MainWindow app;    // (static: big, and alive until the very end)
  return app.Run();
}
