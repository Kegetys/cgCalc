// cgCalc - a lightweight RPN calculator for 3D graphics programmers
// Main window (Win32): Direct2D setup, window messages, input, tooltips, menus, clipboard.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <d2d1_1.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <dwrite.h>
#include <string>
#include <vector>
#include <map>
#include <algorithm>
#include <cmath>
#include <cfloat>
#include <clocale>
#include "../Calc.h"
#include "../Settings.h"
#include "../model/UiModel.h"
#include "../desktop/DesktopView.h"
#include "../version.h"
#include "D2DPainter.h"
#include "SettingsDlg.h"
#include "resource.h"

using KeyMods = UiModel::KeyMods;
using KeyPress = UiModel::KeyPress;
using KeyResult = UiModel::KeyResult;
using Button = DesktopView::Button;
using ValueTip = DesktopView::ValueTip;

template <class T> static void SafeRelease(T*& p) { if (p) { p->Release(); p = nullptr; } }

// ---------------------------------------------------------------------------
// Win32 ids, timers, buttons
// ---------------------------------------------------------------------------

enum MenuId
{
  IDM_COPY = 40001, IDM_COPY_Y, IDM_COPY_Z, IDM_COPY_STACK, IDM_PASTE, IDM_FLIP, IDM_UNDO, IDM_REDO, IDM_TOPMOST, IDM_SETTINGS, IDM_HELP,
  IDM_MEM_RECALL, IDM_MEM_DELETE, IDM_MEM_CLEAR,
};

enum TimerId { TIMER_FLASH = 1, TIMER_SAVE = 2, TIMER_BLINK = 3, TIMER_HOLD = 4, TIMER_FRAME = 5 };

// While the window is being resized: at most this many frames a second (DWM stretches the last one between)
static const double kSizingFps = 10;

static const UINT WM_APP_FRAMESTYLE = WM_APP + 1;  // update the maximize box after a layout change

static IntRect ToIntRect(const RECT& r) { return { (int)r.left, (int)r.top, (int)r.right, (int)r.bottom }; }
static RECT ToRECT(const IntRect& r) { return { r.left, r.top, r.right, r.bottom }; }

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

// ---------------------------------------------------------------------------
// The main window: its state, Direct2D drawing, input, and the platform side of the model (UiHost)
// ---------------------------------------------------------------------------

class MainWindow : public UiHost
{
public:
  int Run(HINSTANCE hInst, int nCmdShow);

  // UiHost: what the model gets from Windows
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
  static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
  LRESULT OnMessage(UINT msg, WPARAM wp, LPARAM lp);

  // Drawing
  bool BindTarget();
  void ReleaseTarget();
  void RecreateTarget();
  void RefreshFrame();
  bool CreateTarget();
  bool MatchWindowSize();
  void Render();
  void RedrawKeys();

  // Tooltips
  void SyncTooltips();
  void SyncValueTips();
  void UpdateTooltipActive();

  // Settings
  void UpdateTitleBarTheme();
  void UpdateCaptionColor();
  bool _active = false;   // WM_ACTIVATE
  void ApplySettings();
  void SaveNow();
  COLORREF ThemeCol(int i) const { return ActiveTheme(_model.set).c[i]; }

  // Mouse
  int PageState() const { return _model.PageState(); }
  void ShowContextMenu(int x, int y);
  void ClickDigit(int i, int dir);
  void StartDrag();
  void DragHandle();
  void ToggleDisplayOnly();

  HWND _wnd = nullptr;

  // The shared UI model (calculator, settings, commands, keys, display content)
  UiModel _model;

  // The desktop view: layout and drawing
  DesktopView _view{ _model };
  D2DPainter _painter;

  ID2D1Factory1* _d2d = nullptr;
  IDWriteFactory* _dw = nullptr;

  // Direct2D 1.1 on a WARP (CPU) Direct3D device, into a flip model swap chain: no GPU memory, and
  // while the window is being resized DWM stretches the last frame between the (fewer) new ones.
  // The swap chain keeps the buffers' contents (FLIP_SEQUENTIAL), so a frame can draw just what changed.
  ID2D1DeviceContext* _rt = nullptr;
  ID3D11Device* _d3d = nullptr;
  ID2D1Device* _d2dDevice = nullptr;
  IDXGISwapChain1* _swapChain = nullptr;
  ID2D1Bitmap1* _target = nullptr;     // the swap chain's back buffer
  double _lastFrameMs = 0;             // when the last frame was presented

  // Partial redraws. The back buffer drawn next holds the frame before the last one (two buffers), so
  // a frame draws what changed now and what the last frame drew.
  int _fullFrames = 2;                 // frames still to draw whole (new or resized buffers: both)
  bool _dirtyDisplay = false;          // Redraw(): the display and the keys that changed
  bool _dirtyKeys = false;             // RedrawKeys(): the keys that changed (hover, press)
  std::vector<RECT> _lastAreas;        // the areas the last partial frame drew

  // Tooltips
  HWND _tip = nullptr;                 // tooltip control
  HWND _valueTip = nullptr;            // always-on tooltip with the exact value of a truncated stack line
  std::wstring _tipLayout;             // signature of the buttons the tooltip tools were made for
  std::wstring _valueTipLayout;        // ... and of the value tooltips
  std::wstring _tipText;               // the text a tooltip asked for (TTN_GETDISPINFO)
  bool _tipSuppressed = false;         // tooltip hidden after a click until the mouse leaves the button

  // Mouse
  bool _trackingMouse = false;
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
  RECT _dragStartRect = {};

  // Window size and the layouts (see DesktopView::collapsed): where Maximize / title double-click go back to
  bool _sizeStartFull = false;
  RECT _sizeStartRect = {};
  bool _hasRestoreRect = false;
  RECT _restoreRect = {};
  bool _maxBoxShown = true;

  // The character of a key the model already handled at WM_KEYDOWN (KeyResult::Swallow), not to be typed too
  bool _skipChar = false;
};

// ---------------------------------------------------------------------------
// Tooltips
// ---------------------------------------------------------------------------

// Re-register one tooltip tool per button whenever the button layout changes
void MainWindow::SyncTooltips()
{
  if (!_tip) return;

  std::wstring sig;
  for (const Button& b : _view.GetLayout().buttons)
  {
    wchar_t buf[64];
    swprintf_s(buf, L"%d:%d,%d,%d,%d;", b.cmd, (int)b.rc.left, (int)b.rc.top, (int)b.rc.right, (int)b.rc.bottom);
    sig += buf;
  }

  sig += _model.calc.Degrees() ? L"d" : L"r";
  if (sig == _tipLayout) return;

  _tipLayout = sig;

  TOOLINFOW ti = { sizeof(ti) };
  ti.hwnd = _wnd;
  while (SendMessageW(_tip, TTM_GETTOOLCOUNT, 0, 0) > 0)
  {
    if (!SendMessageW(_tip, TTM_ENUMTOOLSW, 0, (LPARAM)&ti)) break;
    SendMessageW(_tip, TTM_DELTOOLW, 0, (LPARAM)&ti);
  }

  for (size_t i = 0; i < _view.GetLayout().buttons.size(); i++)
  {
    const Button& b = _view.GetLayout().buttons[i];
    if (_model.Describe(b.cmd).empty()) continue;

    TOOLINFOW t = { sizeof(t) };
    t.uFlags = TTF_SUBCLASS;
    t.hwnd = _wnd;
    t.uId = i;
    t.rect = { (LONG)b.rc.left, (LONG)b.rc.top, (LONG)b.rc.right, (LONG)b.rc.bottom };
    t.lpszText = LPSTR_TEXTCALLBACKW;
    SendMessageW(_tip, TTM_ADDTOOLW, 0, (LPARAM)&t);
  }
}

// The exact values of truncated stack lines: shown regardless of the tooltip setting, and sooner
void MainWindow::SyncValueTips()
{
  if (!_valueTip) return;

  std::wstring sig;
  for (const ValueTip& t : _view.ValueTips())
  {
    wchar_t buf[64];
    swprintf_s(buf, L"%d,%d,%d,%d:", (int)t.rc.left, (int)t.rc.top, (int)t.rc.right, (int)t.rc.bottom);
    sig += buf + t.text + L";";
  }

  if (sig == _valueTipLayout) return;

  _valueTipLayout = sig;

  TOOLINFOW ti = { sizeof(ti) };
  ti.hwnd = _wnd;
  while (SendMessageW(_valueTip, TTM_GETTOOLCOUNT, 0, 0) > 0)
  {
    if (!SendMessageW(_valueTip, TTM_ENUMTOOLSW, 0, (LPARAM)&ti)) break;
    SendMessageW(_valueTip, TTM_DELTOOLW, 0, (LPARAM)&ti);
  }

  for (size_t i = 0; i < _view.ValueTips().size(); i++)
  {
    const ValueTip& v = _view.ValueTips()[i];
    TOOLINFOW t = { sizeof(t) };
    t.uFlags = TTF_SUBCLASS;
    t.hwnd = _wnd;
    t.uId = i;
    t.rect = { (LONG)v.rc.left, (LONG)v.rc.top, (LONG)v.rc.right, (LONG)v.rc.bottom };
    t.lpszText = (LPWSTR)v.text.c_str();
    SendMessageW(_valueTip, TTM_ADDTOOLW, 0, (LPARAM)&t);
  }
}

// Points the device context at the swap chain's back buffer
bool MainWindow::BindTarget()
{
  IDXGISurface* surface = nullptr;
  if (FAILED(_swapChain->GetBuffer(0, IID_PPV_ARGS(&surface)))) return false;

  const D2D1_BITMAP_PROPERTIES1 bp = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
      D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE), 96.f, 96.f);
  const HRESULT hr = _rt->CreateBitmapFromDxgiSurface(surface, &bp, &_target);
  surface->Release();
  if (FAILED(hr)) return false;

  _rt->SetTarget(_target);
  return true;
}

// Releases the whole D3D / D2D device chain (recreated on the next frame)
void MainWindow::ReleaseTarget()
{
  _painter.SetContext(nullptr);
  if (_rt) _rt->SetTarget(nullptr);

  SafeRelease(_target);
  SafeRelease(_rt);
  SafeRelease(_swapChain);
  SafeRelease(_d2dDevice);
  SafeRelease(_d3d);
}

// A new device for the next frame: WARP keeps the memory it used for a bigger window or for the
// settings dialog's previews
void MainWindow::RecreateTarget()
{
  ReleaseTarget();
  Redraw();
}

// After sleep or a display change: as a resize (which fixed the offset frame), one pixel taller and
// back, and a new swap chain
void MainWindow::RefreshFrame()
{
  if (IsIconic(_wnd) || IsZoomed(_wnd)) { RecreateTarget(); return; }

  RECT r;
  GetWindowRect(_wnd, &r);
  const UINT f = SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE;
  SetWindowPos(_wnd, nullptr, 0, 0, r.right - r.left, r.bottom - r.top + 1, f);
  SetWindowPos(_wnd, nullptr, 0, 0, r.right - r.left, r.bottom - r.top, f);
  RecreateTarget();
}

// The D3D (WARP) device, D2D context and flip swap chain, if not made yet
bool MainWindow::CreateTarget()
{
  if (_rt) return true;

  RECT rc;
  GetClientRect(_wnd, &rc);

  // WARP: Direct3D on the CPU. A calculator doesn't need a GPU device, which took 40 MB of GPU
  // memory, over 100 MB for a 4K-sized window.
  bool ok = SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                                        nullptr, 0, D3D11_SDK_VERSION, &_d3d, nullptr, nullptr));
  IDXGIDevice* dxgiDevice = nullptr;
  IDXGIAdapter* adapter = nullptr;
  IDXGIFactory2* dxgiFactory = nullptr;
  ok = ok && SUCCEEDED(_d3d->QueryInterface(IID_PPV_ARGS(&dxgiDevice)));
  ok = ok && SUCCEEDED(_d2d->CreateDevice(dxgiDevice, &_d2dDevice));
  ok = ok && SUCCEEDED(_d2dDevice->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &_rt));
  ok = ok && SUCCEEDED(dxgiDevice->GetAdapter(&adapter));
  ok = ok && SUCCEEDED(adapter->GetParent(IID_PPV_ARGS(&dxgiFactory)));
  if (ok)
  {
    DXGI_SWAP_CHAIN_DESC1 sd = {};
    sd.Width = (UINT)std::max<LONG>(1, rc.right);
    sd.Height = (UINT)std::max<LONG>(1, rc.bottom);
    sd.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    sd.SampleDesc.Count = 1;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.BufferCount = 2;
    sd.Scaling = DXGI_SCALING_STRETCH;      // a frame of another size is stretched to the window
    sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
    sd.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
    ok = SUCCEEDED(dxgiFactory->CreateSwapChainForHwnd(_d3d, _wnd, &sd, nullptr, nullptr, &_swapChain));
    if (ok) dxgiFactory->MakeWindowAssociation(_wnd, DXGI_MWA_NO_ALT_ENTER);
  }

  SafeRelease(dxgiFactory);
  SafeRelease(adapter);
  SafeRelease(dxgiDevice);

  if (ok)
  {
    _rt->SetDpi(96.f, 96.f);   // work in pixels; layout scales with the window
    ok = BindTarget();
  }

  if (!ok) { ReleaseTarget(); return false; }

  _painter.SetContext(_rt);
  _fullFrames = 2;
  return true;
}

// The back buffers follow the window size; resized only when a frame is drawn, so in between DWM
// stretches the last one
bool MainWindow::MatchWindowSize()
{
  RECT rc;
  GetClientRect(_wnd, &rc);
  const UINT w = (UINT)std::max<LONG>(1, rc.right), h = (UINT)std::max<LONG>(1, rc.bottom);
  const D2D1_SIZE_U cur = _target->GetPixelSize();
  if (cur.width == w && cur.height == h) return true;

  _rt->SetTarget(nullptr);
  SafeRelease(_target);
  if (FAILED(_swapChain->ResizeBuffers(0, w, h, DXGI_FORMAT_UNKNOWN, 0)) || !BindTarget()) { ReleaseTarget(); return false; }

  _fullFrames = 2;
  return true;
}

// Milliseconds from a monotonic clock
static double NowMs()
{
  static LARGE_INTEGER freq = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return f; }();
  LARGE_INTEGER t;
  QueryPerformanceCounter(&t);
  return t.QuadPart * 1000.0 / freq.QuadPart;
}

// One frame: layout, then the whole window or only the keys that changed, then Present
void MainWindow::Render()
{
  if (IsIconic(_wnd) || !CreateTarget() || !MatchWindowSize()) return;

  D2D1_SIZE_F sz = _rt->GetSize();
  _view.BuildLayout(sz.width, sz.height);
  _model.set.wideActive = _view.GetLayout().wide;          // each layout has its own number of stack lines
  _model.calc.SetRollDepth(_model.set.ActiveDepth());

  SyncTooltips();

  // Maximize is only offered when the keys are hidden (it brings them back) or to restore a
  // maximized window. Style changes can't be made while painting, so it's posted.
  if (_maxBoxShown != (_view.GetLayout().collapsed || IsZoomed(_wnd))) PostMessageW(_wnd, WM_APP_FRAMESTYLE, 0, 0);

  // What to draw: everything, or the areas that changed (whole pixels) and the last frame's areas
  const LONG W = (LONG)sz.width, H = (LONG)sz.height;
  if (!_dirtyDisplay && !_dirtyKeys) _fullFrames = (std::max)(_fullFrames, 2);  // (a paint not asked for here)
  if (_view.NeedsFullDraw(sz.width, sz.height)) _fullFrames = (std::max)(_fullFrames, 2);
  const bool full = _fullFrames > 0;
  std::vector<RECT> areas;
  if (!full)
  {
    std::vector<RectF> changed;
    _view.ChangedKeyAreas(changed);
    if (_dirtyDisplay) changed.push_back(_view.DisplayArea());
    for (const RectF& a : changed)
    {
      RECT r = { (std::max)(0L, (LONG)std::floor(a.left)), (std::max)(0L, (LONG)std::floor(a.top)),
                 (std::min)(W, (LONG)std::ceil(a.right)), (std::min)(H, (LONG)std::ceil(a.bottom)) };
      if (r.left < r.right && r.top < r.bottom) areas.push_back(r);
    }
  }

  _dirtyDisplay = _dirtyKeys = false;
  std::vector<RECT> draw = areas;
  if (!full) draw.insert(draw.end(), _lastAreas.begin(), _lastAreas.end());

  // Overlapping areas merged (drawn once)
  for (bool merged = true; merged; )
  {
    merged = false;
    for (size_t i = 0; i < draw.size() && !merged; i++)
      for (size_t j = i + 1; j < draw.size() && !merged; j++)
      {
        RECT& a = draw[i];
        const RECT& b = draw[j];
        if (a.left < b.right && b.left < a.right && a.top < b.bottom && b.top < a.bottom)
        {
          a = { (std::min)(a.left, b.left), (std::min)(a.top, b.top), (std::max)(a.right, b.right), (std::max)(a.bottom, b.bottom) };
          draw.erase(draw.begin() + j);
          merged = true;
        }
      }
  }

  if (!full && draw.empty()) return;      // nothing changed (the buffers stay as they are)

  // Draw
  _rt->BeginDraw();
  _rt->SetTransform(D2D1::Matrix3x2F::Identity());
  const bool fast = _view.FastDraw();
  _rt->SetAntialiasMode(fast ? D2D1_ANTIALIAS_MODE_ALIASED : D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
  _rt->SetTextAntialiasMode(fast ? D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE : D2D1_TEXT_ANTIALIAS_MODE_DEFAULT);

  // The same precise clock as the frame timing (GetTickCount64 has ~16 ms steps: the scroll
  // animation stalled and the change cue's length varied)
  const unsigned long long frameMs = (unsigned long long)NowMs();
  if (full) _view.Draw(_painter, sz.width, sz.height, frameMs);
  else
  {
    std::vector<RectF> clips;
    for (const RECT& r : draw) clips.push_back(RectF((float)r.left, (float)r.top, (float)r.right, (float)r.bottom));
    _view.Draw(_painter, sz.width, sz.height, frameMs, &clips);
  }

  // Redraw when the change cue ends (the timer is re-armed each frame, so an early tick can't leave it blank)
  if (_view.RedrawAfterMs() >= 0)
    SetTimer(_wnd, TIMER_BLINK, (UINT)std::max<long long>(USER_TIMER_MINIMUM, _view.RedrawAfterMs()), nullptr);

  SyncValueTips();

  // Present: only the drawn areas when not drawing everything
  HRESULT hr = _rt->EndDraw();
  DXGI_PRESENT_PARAMETERS pp = {};
  if (!full) { pp.DirtyRectsCount = (UINT)draw.size(); pp.pDirtyRects = draw.data(); }
  if (SUCCEEDED(hr)) hr = _swapChain->Present1(0, 0, &pp);

  if (full) { _fullFrames--; _lastAreas.clear(); }
  else _lastAreas = areas;
  _lastFrameMs = NowMs();

  if (hr == D2DERR_RECREATE_TARGET || hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET) ReleaseTarget();
}

// The display and the keys whose look changed
void MainWindow::Redraw() { _dirtyDisplay = true; InvalidateRect(_wnd, nullptr, FALSE); }

// Only the keys whose look changed (hover, press)
void MainWindow::RedrawKeys() { _dirtyKeys = true; InvalidateRect(_wnd, nullptr, FALSE); }

// ---------------------------------------------------------------------------
// Settings / persistence glue
// ---------------------------------------------------------------------------

// The Windows accent color (the title bar color in Personalization > Colors), for themes whose
// display follows it
static void ReadSystemAccent()
{
  DWORD v = 0, size = sizeof(v);
  const bool ok = RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\DWM", L"AccentColor", RRF_RT_REG_DWORD,
                               nullptr, &v, &size) == ERROR_SUCCESS;
  SetSystemAccent((Rgb)(v & 0xFFFFFF), ok);   // 0xAABBGGRR: the low bytes are an Rgb
}

// Dark title bar on dark themes
void MainWindow::UpdateTitleBarTheme()
{
  COLORREF bg = ThemeCol(TC_TopBackground);   // the title bar sits on top of it
  BOOL dark = (GetRValue(bg) * 299 + GetGValue(bg) * 587 + GetBValue(bg) * 114) / 1000 < 128;

  // DWMWA_USE_IMMERSIVE_DARK_MODE is 20 on current Windows 10/11, 19 on older builds
  if (FAILED(DwmSetWindowAttribute(_wnd, 20, &dark, sizeof(dark))))
    DwmSetWindowAttribute(_wnd, 19, &dark, sizeof(dark));
  UpdateCaptionColor();
}

// Windows 11: the title bar in the theme's top background color (Theme::titleBarColor), its text
// grayer while the window is inactive. Windows 10 refuses these attributes; then nothing changes.
void MainWindow::UpdateCaptionColor()
{
  const DWORD kBorderColor = 34, kCaptionColor = 35, kTextColor = 36;   // DWMWA_*, Windows 11 SDK
  const COLORREF kDefault = 0xFFFFFFFF;                                  // DWMWA_COLOR_DEFAULT
  const COLORREF bg = ThemeCol(TC_TopBackground);
  const bool on = ActiveTheme(_model.set).titleBarColor;
  const bool dark = (GetRValue(bg) * 299 + GetGValue(bg) * 587 + GetBValue(bg) * 114) / 1000 < 128;
  const int t = dark ? 255 : 0, mix = _active ? 0 : 128;     // inactive: halfway to the background
  auto ch = [&](int b) { return t + (b - t) * mix / 256; };
  const COLORREF caption = on ? bg : kDefault;
  const COLORREF text = on ? RGB(ch(GetRValue(bg)), ch(GetGValue(bg)), ch(GetBValue(bg))) : kDefault;
  DwmSetWindowAttribute(_wnd, kCaptionColor, &caption, sizeof(caption));
  DwmSetWindowAttribute(_wnd, kTextColor, &text, sizeof(text));
  DwmSetWindowAttribute(_wnd, kBorderColor, &caption, sizeof(caption));
}

// Tooltips on / off by the setting (and off after a click until the mouse leaves the key)
void MainWindow::UpdateTooltipActive()
{
  if (_tip) SendMessageW(_tip, TTM_ACTIVATE, _model.set.showTooltips && !_tipSuppressed, 0);
}

// Settings changed (dialog, context menu): everything that depends on them updated
void MainWindow::ApplySettings()
{
  UpdateTooltipActive();
  _tipLayout.clear();    // descriptions may have changed
  ApplyCalcSettings(_model.set, _model.calc);
  _painter.ClearCaches();    // fonts and the theme may have changed: the old ones aren't needed
  SetWindowPos(_wnd, _model.set.topmost ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
  UpdateTitleBarTheme();
  Redraw();
}

// Window position and everything else to the ini (ScheduleSave does this 1.5 s after the last change)
void MainWindow::SaveNow()
{
  WINDOWPLACEMENT wp = { sizeof(wp) };
  if (GetWindowPlacement(_wnd, &wp)) _model.set.window = ToIntRect(wp.rcNormalPosition);
  SaveAll(_model.set, _model.calc);
}

void MainWindow::ScheduleSave() { SetTimer(_wnd, TIMER_SAVE, 1500, nullptr); }

// ---------------------------------------------------------------------------
// Clipboard
// ---------------------------------------------------------------------------

// Lines end with '\n' in the model, "\r\n" on the Windows clipboard
void MainWindow::SetClipboardText(const std::wstring& text)
{
  std::wstring s;
  for (wchar_t c : text) { if (c == L'\n') s += L'\r'; s += c; }
  if (!OpenClipboard(_wnd)) return;

  EmptyClipboard();
  HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, (s.size() + 1) * sizeof(wchar_t));
  if (h)
  {
    memcpy(GlobalLock(h), s.c_str(), (s.size() + 1) * sizeof(wchar_t));
    GlobalUnlock(h);
    if (!SetClipboardData(CF_UNICODETEXT, h)) GlobalFree(h);
  }

  CloseClipboard();
}

// Clipboard text (ParseText skips the "\r" of "\r\n")
bool MainWindow::GetClipboardText(std::wstring& text)
{
  if (!OpenClipboard(_wnd)) return false;

  if (HANDLE h = GetClipboardData(CF_UNICODETEXT))
  {
    if (const wchar_t* p = (const wchar_t*)GlobalLock(h)) { text = p; GlobalUnlock(h); }
  }

  CloseClipboard();
  return true;
}

// F1 / logo click: keyboard reference
void MainWindow::ShowHelp()
{
  MessageBoxW(_wnd, UiModel::HelpText(), L"cgCalc " CGCALC_VERSION_W, MB_OK | MB_ICONINFORMATION);
}

// ---------------------------------------------------------------------------
// Commands
// ---------------------------------------------------------------------------

// A key pressed from the keyboard shows pressed for a moment
void MainWindow::Flash(int cmd)
{
  _view.SetFlashCmd(cmd);
  SetTimer(_wnd, TIMER_FLASH, 110, nullptr);
}

void MainWindow::StartTimer(UiModel::Timer, unsigned ms) { SetTimer(_wnd, TIMER_HOLD, ms, nullptr); }
void MainWindow::StopTimer(UiModel::Timer) { KillTimer(_wnd, TIMER_HOLD); }
void MainWindow::OpenSettings()
{
  ShowSettingsDialog(_wnd, _model.set, [this] { ApplySettings(); });
  RecreateTarget();
}

// Right-click menu: memory (on a memory line: recall / delete it), copy / paste, flip, undo / redo,
// always on top, settings, help
void MainWindow::ShowContextMenu(int x, int y)
{
  HMENU m = CreatePopupMenu();
  POINT cp = { x, y };
  ScreenToClient(_wnd, &cp);
  const int mem = _view.MemoryAt(cp.x, cp.y);
  const auto& vars = _model.calc.Variables();
  if (mem >= 0 && mem < (int)vars.size())
  {
    AppendMenuW(m, MF_STRING, IDM_MEM_RECALL, (L"Recall " + vars[(size_t)mem].name).c_str());
    AppendMenuW(m, MF_STRING, IDM_MEM_DELETE, (L"Delete " + vars[(size_t)mem].name).c_str());
  }

  if (!vars.empty())
  {
    AppendMenuW(m, MF_STRING, IDM_MEM_CLEAR, L"Clear memory");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
  }

  const size_t n = _model.ShownStack().size();
  AppendMenuW(m, MF_STRING | (n >= 1 ? 0 : MF_GRAYED), IDM_COPY_STACK, L"Copy stack\tCtrl+Shift+C");
  AppendMenuW(m, MF_STRING | (n >= 3 ? 0 : MF_GRAYED), IDM_COPY_Z, L"Copy Z");
  AppendMenuW(m, MF_STRING | (n >= 2 ? 0 : MF_GRAYED), IDM_COPY_Y, L"Copy Y");
  AppendMenuW(m, MF_STRING | (n >= 1 ? 0 : MF_GRAYED), IDM_COPY, L"Copy X\tCtrl+C");
  AppendMenuW(m, MF_STRING, IDM_PASTE, L"Paste\tCtrl+V");
  AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(m, MF_STRING | (n >= 2 ? 0 : MF_GRAYED), IDM_FLIP, L"Flip stack");
  AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(m, MF_STRING | (_model.calc.CanUndo() ? 0 : MF_GRAYED), IDM_UNDO, L"Undo\tCtrl+Z");
  AppendMenuW(m, MF_STRING | (_model.calc.CanRedo() ? 0 : MF_GRAYED), IDM_REDO, L"Redo\tCtrl+Y");
  AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(m, MF_STRING | (_model.set.topmost ? MF_CHECKED : 0), IDM_TOPMOST, L"Always on top");
  AppendMenuW(m, MF_STRING, IDM_SETTINGS, L"Settings...");
  AppendMenuW(m, MF_STRING, IDM_HELP, L"Keys && help\tF1");
  int id = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, x, y, 0, _wnd, nullptr);
  DestroyMenu(m);
  switch (id)
  {
  case IDM_COPY: _model.CopyX(); Redraw(); break;
  case IDM_COPY_Y: _model.CopyLevel(1); Redraw(); break;
  case IDM_COPY_Z: _model.CopyLevel(2); Redraw(); break;
  case IDM_COPY_STACK: _model.CopyStack(); Redraw(); break;
  case IDM_PASTE: _model.Paste(); ScheduleSave(); Redraw(); break;
  case IDM_FLIP: _model.DoCommand(OPC(Flip)); break;
  case IDM_UNDO: _model.DoCommand(C_Undo); break;
  case IDM_REDO: _model.DoCommand(C_Redo); break;
  case IDM_TOPMOST: _model.set.topmost = !_model.set.topmost; ApplySettings(); ScheduleSave(); break;
  case IDM_SETTINGS: _model.DoCommand(C_Settings); break;
  case IDM_HELP: ShowHelp(); break;
  case IDM_MEM_RECALL: _model.RecallMemory((size_t)mem); break;
  case IDM_MEM_DELETE: _model.DeleteMemory((size_t)mem); break;
  case IDM_MEM_CLEAR: _model.ClearMemory(); break;
  }
}

// ---------------------------------------------------------------------------
// Stack line drag handle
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

// Title bar or handle double-click: shrink the window to just the display, or bring the keys back
// (same as Maximize when they are hidden)
void MainWindow::ToggleDisplayOnly()
{
  if (_view.GetLayout().collapsed)
  {
    SendMessageW(_wnd, WM_SYSCOMMAND, SC_MAXIMIZE, 0);
    return;
  }

  RECT wr;
  GetWindowRect(_wnd, &wr);
  _restoreRect = wr;
  _hasRestoreRect = true;
  _model.set.fullWindow = ToIntRect(wr);
  _model.set.displayOnly = true;
  _view.ResetDisplayOnlyHeight();

  // Same width; height that shows the display's lines at their current size, with the same margins
  RECT client;
  GetClientRect(_wnd, &client);
  RECT cr = { 0, 0, client.right, (LONG)std::lround(_view.DisplayOnlyHeight()) };
  const UINT dpi = GetDpiForWindow(_wnd);
  AdjustWindowRectExForDpi(&cr, (DWORD)GetWindowLongPtrW(_wnd, GWL_STYLE), FALSE, (DWORD)GetWindowLongPtrW(_wnd, GWL_EXSTYLE), dpi ? dpi : 96);
  SetWindowPos(_wnd, nullptr, 0, 0, cr.right - cr.left, cr.bottom - cr.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
  ScheduleSave();
}

// Drag handle pressed: dragging changes the number of stack lines
void MainWindow::StartDrag()
{
  POINT p;
  GetCursorPos(&p);
  _view.SetDragging(true);
  _dragStartY = p.y;
  _dragStartDepth = _model.set.ActiveDepth();
  _dragLinePx = _view.GetLayout().unit * _view.DisplayLineRows();
  GetWindowRect(_wnd, &_dragStartRect);
  SetCapture(_wnd);
  Redraw();
}

// Dragging up adds stack lines (the window grows in the portrait layout, see below)
void MainWindow::DragHandle()
{
  POINT p;
  GetCursorPos(&p);
  int steps = (int)std::lround((_dragStartY - p.y) / std::max(1.f, _dragLinePx));
  int depth = std::max(1, std::min(16, _dragStartDepth + steps));
  if (_view.GetLayout().wide) depth = std::max(3, depth);     // the wide layout shows at least 3 lines
  if (depth == _model.set.ActiveDepth()) return;

  _model.set.ActiveDepth() = depth;

  // Portrait: the window grows upwards, so the keypad keeps its size. Wide layout (or maximized):
  // the window stays as it is and the display fits more lines.
  if (!IsZoomed(_wnd) && !_view.GetLayout().wide)
  {
    const RECT& r = _dragStartRect;
    int top = r.top - (int)std::lround((depth - _dragStartDepth) * _dragLinePx);
    SetWindowPos(_wnd, nullptr, r.left, top, r.right - r.left, r.bottom - top, SWP_NOZORDER | SWP_NOACTIVATE);
  }

  // Drawn now, with the new window size, not at the next WM_PAINT
  RedrawWindow(_wnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
}

// ---------------------------------------------------------------------------
// Window procedure
// ---------------------------------------------------------------------------

static UINT KeyScan(LPARAM lp) { return (UINT)(lp >> 16) & 0x1FF; }

static KeyPress KeyPressOf(LPARAM lp) { return { KeyScan(lp), (lp & (1 << 30)) != 0 }; }
static KeyMods CurrentMods()
{
  KeyMods m;
  m.shift = GetKeyState(VK_SHIFT) < 0;
  m.ctrl = GetKeyState(VK_CONTROL) < 0;
  m.alt = GetKeyState(VK_MENU) < 0;
  return m;
}

// Windows virtual key → model key code (letters and digits are the same)
static int VkToKey(WPARAM vk)
{
  if ((vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z')) return (int)vk;
  if (vk >= VK_F1 && vk <= VK_F12) return UiModel::KeyF((int)(vk - VK_F1) + 1);

  switch (vk)
  {
  case VK_BACK: return UiModel::Key_Back;
  case VK_TAB: return UiModel::Key_Tab;
  case VK_RETURN: return UiModel::Key_Enter;
  case VK_ESCAPE: return UiModel::Key_Escape;
  case VK_LEFT: return UiModel::Key_Left;
  case VK_RIGHT: return UiModel::Key_Right;
  case VK_UP: return UiModel::Key_Up;
  case VK_DOWN: return UiModel::Key_Down;
  case VK_HOME: return UiModel::Key_Home;
  case VK_END: return UiModel::Key_End;
  case VK_DELETE: return UiModel::Key_Delete;
  case VK_MULTIPLY: return UiModel::Key_NumMul;
  case VK_DIVIDE: return UiModel::Key_NumDiv;
  case VK_SHIFT: return UiModel::Key_Shift;
  case VK_CONTROL: return UiModel::Key_Ctrl;
  case VK_MENU: return UiModel::Key_Alt;
  }

  return UiModel::Key_None;
}

// Messages go to the MainWindow given to CreateWindowEx
LRESULT CALLBACK MainWindow::WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
  if (msg == WM_NCCREATE)
  {
    MainWindow* w = (MainWindow*)((CREATESTRUCTW*)lp)->lpCreateParams;
    w->_wnd = hwnd;
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)w);
  }

  MainWindow* w = (MainWindow*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
  return w ? w->OnMessage(msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
}

// Main window messages
LRESULT MainWindow::OnMessage(UINT msg, WPARAM wp, LPARAM lp)
{
  HWND hwnd = _wnd;
  switch (msg)
  {
  case WM_PAINT:
  {
    PAINTSTRUCT ps;
    BeginPaint(hwnd, &ps);

    // While resizing, at most kSizingFps frames a second: DWM stretches the last one in between.
    // (Not while dragging the stack handle: the app sizes the window itself and draws each step.)
    const double wait = _view.GetInput().sizing ? 1000.0 / kSizingFps - (NowMs() - _lastFrameMs) : 0;
    if (wait > 1) SetTimer(hwnd, TIMER_FRAME, (UINT)wait, nullptr);
    else Render();
    EndPaint(hwnd, &ps);
    return 0;
  }

  case WM_ERASEBKGND:
    return 1;

  case WM_SIZE:
    Redraw();       // (the back buffers are resized when the frame is drawn)
    return 0;

  case WM_ENTERSIZEMOVE:
    _view.SetSizing(true);
    _sizeStartFull = !_view.GetLayout().collapsed;
    GetWindowRect(hwnd, &_sizeStartRect);
    return 0;

  case WM_EXITSIZEMOVE:
    _view.SetSizing(false);
    RecreateTarget();   // drawn again with the effects
    if (!_view.GetLayout().collapsed) _hasRestoreRect = false;
    else if (_sizeStartFull) { _restoreRect = _sizeStartRect; _hasRestoreRect = true; }
    return 0;

  case WM_APP_FRAMESTYLE:
  {
    const bool show = _view.GetLayout().collapsed || IsZoomed(hwnd);
    if (show != _maxBoxShown)
    {
      _maxBoxShown = show;
      LONG_PTR st = GetWindowLongPtrW(hwnd, GWL_STYLE);
      st = show ? (st | WS_MAXIMIZEBOX) : (st & ~(LONG_PTR)WS_MAXIMIZEBOX);
      SetWindowLongPtrW(hwnd, GWL_STYLE, st);
      SetWindowPos(hwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    }

    return 0;
  }

  case WM_NCLBUTTONDBLCLK:
    // Double-clicking the title bar shrinks the window to just the display, or brings the
    // keys back (same as Maximize when they are hidden). A maximized window restores as usual.
    // (Double-clicking the stack line handle does the same.)
    if (wp == HTCAPTION && !IsZoomed(hwnd))
    {
      ToggleDisplayOnly();
      return 0;
    }
    break;

  case WM_SYSCOMMAND:
    // Maximize with the keys hidden brings them back at the earlier size, at the current position
    if ((wp & 0xFFF0) == SC_MAXIMIZE && _view.GetLayout().collapsed)
    {
      RECT cur;
      GetWindowRect(hwnd, &cur);
      int w = cur.right - cur.left, h = std::max((int)(cur.bottom - cur.top), w * 16 / 9);  // no earlier size known
      if (_hasRestoreRect)
      {
        w = _restoreRect.right - _restoreRect.left;
        h = _restoreRect.bottom - _restoreRect.top;
      }
      else if (_model.set.fullWindow.right > 0)
      {
        // Size from before a display-only shrink in an earlier session
        w = _model.set.fullWindow.right - _model.set.fullWindow.left;
        h = _model.set.fullWindow.bottom - _model.set.fullWindow.top;
      }

      MONITORINFO mi = { sizeof(mi) };
      GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &mi);
      const int x = std::max((int)mi.rcWork.left, std::min((int)cur.left, (int)mi.rcWork.right - w));
      const int y = std::max((int)mi.rcWork.top, std::min((int)cur.top, (int)mi.rcWork.bottom - h));
      SetWindowPos(hwnd, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
      _hasRestoreRect = false;
      return 0;
    }
    break;

  case WM_GETMINMAXINFO:
  {
    UINT dpi = GetDpiForWindow(hwnd);
    MINMAXINFO* mm = (MINMAXINFO*)lp;
    mm->ptMinTrackSize.x = MulDiv(220, dpi ? dpi : 96, 96);
    mm->ptMinTrackSize.y = MulDiv(120, dpi ? dpi : 96, 96);    // small enough to show only the display
    return 0;
  }

  case WM_ACTIVATE:
    _active = LOWORD(wp) != WA_INACTIVE;
    UpdateCaptionColor();   // (the title text grayer while inactive)
    break;

  case WM_SETTINGCHANGE:
    // "ImmersiveColorSet" = light / dark mode or the accent color changed
    if (lp && lstrcmpiW((const wchar_t*)lp, L"ImmersiveColorSet") == 0)
    {
      RefreshWindowsTheme();
      ReadSystemAccent();
      if (_model.set.windowsTheme) UpdateTitleBarTheme();
      if (_model.set.windowsTheme || _model.set.theme.accentDisplay) { _fullFrames = 2; Redraw(); }
    }
    break;

  case WM_DWMCOLORIZATIONCOLORCHANGED:
    ReadSystemAccent();
    if (_model.set.theme.accentDisplay && !_model.set.windowsTheme) { _fullFrames = 2; Redraw(); }
    break;

  case WM_DPICHANGED:
  {
    const RECT* r = (const RECT*)lp;
    SetWindowPos(hwnd, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
    return 0;
  }

  // After sleep or a display change DWM could show the swap chain's frame offset from the client
  // area (the keys drawn away from where they are hit) until the window was resized: the same done here
  case WM_POWERBROADCAST:
    if (wp == PBT_APMRESUMEAUTOMATIC || wp == PBT_APMRESUMESUSPEND) RefreshFrame();
    return TRUE;

  case WM_DISPLAYCHANGE:
    RefreshFrame();
    break;

  case WM_MOUSEMOVE:
  {
    if (!_trackingMouse)
    {
      TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, hwnd, 0 };
      _trackingMouse = TrackMouseEvent(&tme) != FALSE;
    }

    int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
    if (_view.GetInput().dragging)
    {
      DragHandle();
      return 0;
    }

    if (_slide.pageBit && _view.GetInput().pressed != -1)
    {
      const int hit = _view.HitTest(x, y);
      int t = hit;
      if (t == _slide.index || (t >= 0 && _view.GetLayout().buttons[t].cmd == C_Logo)) t = -1;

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
          const int bit = PageBitOf(_view.GetLayout().buttons[t].cmd);
          if (bit && !(_slide.slidPages & bit))
          {
            _slide.slidPages |= bit;
            if (!(PageState() & bit)) _model.DoCommand(_view.GetLayout().buttons[t].cmd);
          }
        }

        Redraw();
      }
    }

    if (_dispPress)
    {
      const int dy = y - _dispPressY;
      if (!_dispScrolling && std::abs(dy) >= GetSystemMetrics(SM_CYDRAG)) _dispScrolling = true;
      if (_dispScrolling)
      {
        _view.SetStackScroll(_dispPressScroll + dy, false);
        SetCursor(LoadCursorW(nullptr, IDC_SIZENS));
        Redraw();
      }

      return 0;
    }

    bool onHandle = _view.InHandle(x, y);
    int h = onHandle ? -1 : _view.HitTest(x, y);
    if (h != _view.GetInput().hover || onHandle != _view.GetInput().handleHover)
    {
      if (h != _view.GetInput().hover && _tipSuppressed) { _tipSuppressed = false; UpdateTooltipActive(); }
      const bool handle = onHandle != _view.GetInput().handleHover;
      _view.SetHover(h);
      _view.SetHandleHover(onHandle);

      // (without hover effects nothing changes on screen; the handle is drawn with the display)
      if (_model.set.hoverEffects) { if (handle) Redraw(); else RedrawKeys(); }
    }

    return 0;
  }

  case WM_MOUSELEAVE:
    _trackingMouse = false;
    if (_tipSuppressed) { _tipSuppressed = false; UpdateTooltipActive(); }
    if (_view.GetInput().hover != -1 || _view.GetInput().handleHover)
    {
      const bool handle = _view.GetInput().handleHover;
      _view.SetHover(-1); _view.SetHandleHover(false);
      if (_model.set.hoverEffects) { if (handle) Redraw(); else RedrawKeys(); }
    }

    return 0;

  case WM_SETCURSOR:
    if (LOWORD(lp) == HTCLIENT)
    {
      POINT p;
      GetCursorPos(&p);
      ScreenToClient(hwnd, &p);
      LPCWSTR cur = IDC_ARROW;
      if (_view.GetInput().dragging || _dispScrolling || _view.InHandle(p.x, p.y)) cur = IDC_SIZENS;
      else if (_view.EntryDigitAt(p.x, p.y) >= 0 || _view.LogoAt(p.x, p.y) || _view.MemoryAt(p.x, p.y) >= 0) cur = IDC_HAND;
      SetCursor(LoadCursorW(nullptr, cur));
      return TRUE;
    }
    break;

  case WM_LBUTTONDOWN:
  case WM_LBUTTONDBLCLK:
  {
    int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
    if (_view.InHandle(x, y))
    {
      // Double-click: like the title bar's (just the display / the keys back)
      if (msg == WM_LBUTTONDBLCLK && !IsZoomed(_wnd)) ToggleDisplayOnly();
      else StartDrag();
      return 0;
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
      SetCapture(hwnd);
      return 0;
    }

    if (_view.LogoAt(x, y)) { ShowHelp(); return 0; }

    int h = _view.HitTest(x, y);
    if (h < 0) return 0;

    // No tooltip popping up again for the clicked button until the mouse leaves it
    _tipSuppressed = true;
    UpdateTooltipActive();
    _view.SetPressed(h);
    _slide = PageSlide();
    _slide.pageBit = PageBitOf(_view.GetLayout().buttons[h].cmd);
    _slide.pagesBefore = PageState();
    _slide.index = h;
    SetCapture(hwnd);
    _model.PressKey(_view.GetLayout().buttons[h].cmd);
    return 0;
  }

  case WM_RBUTTONDOWN:
  case WM_RBUTTONDBLCLK:
  {
    int ch = _view.EntryDigitAt(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
    if (ch >= 0)
    {
      ClickDigit(ch, -1);
      _rightHandled = true;
      return 0;
    }
    break;
  }

  case WM_RBUTTONUP:
    if (_rightHandled) { _rightHandled = false; return 0; }   // skip the context menu
    break;

  case WM_LBUTTONUP:
    if (_dispPress)
    {
      const bool click = !_dispScrolling && _dispDigit >= 0;
      const int ch = _dispDigit, mem = _dispScrolling ? -1 : _dispMem;
      ReleaseCapture();
      if (click) ClickDigit(ch, +1);
      else if (mem >= 0) _model.RecallMemory((size_t)mem);
      return 0;
    }

    if (_slide.slid)
    {
      // The end of a slide from 2nd / vec: the key under the mouse runs (a page key: nothing)
      const PageSlide sl = _slide;
      _slide = PageSlide();
      const Button* b = sl.target >= 0 && sl.target < (int)_view.GetLayout().buttons.size() ? &_view.GetLayout().buttons[(size_t)sl.target] : nullptr;
      if (b && b->enabled && !PageBitOf(b->cmd)) _model.PressKey(b->cmd);
      _model.SecondOffAfterClick();
      for (int bit : { 1, 2 })
        if ((PageState() & bit) != (sl.pagesBefore & bit)) _model.DoCommand(bit == 1 ? C_Second : C_VecPage);

      ReleaseCapture();
      return 0;
    }

    _slide = PageSlide();
    if (_view.GetInput().pressed != -1 || _view.GetInput().dragging) ReleaseCapture();    // WM_CAPTURECHANGED ends the press / drag
    _model.SecondOffAfterClick();
    return 0;

  case WM_CAPTURECHANGED:
    if (_dispPress)
    {
      _dispPress = _dispScrolling = false;
      return 0;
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

    return 0;

  case WM_NOTIFY:
  {
    NMHDR* hdr = (NMHDR*)lp;
    if (hdr->hwndFrom == _tip && hdr->code == TTN_GETDISPINFOW)
    {
      NMTTDISPINFOW* di = (NMTTDISPINFOW*)lp;
      size_t i = (size_t)hdr->idFrom;
      _tipText = i < _view.GetLayout().buttons.size() ? _model.Describe(_view.GetLayout().buttons[i].cmd) : L"";
      di->lpszText = (LPWSTR)_tipText.c_str();
      return 0;
    }
    break;
  }

  // The wheel over the display scrolls the stack a line per notch (up: the levels above)
  case WM_MOUSEWHEEL:
  {
    POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
    ScreenToClient(hwnd, &pt);
    if (!_view.InDisplay(pt.x, pt.y) || _dispPress) return 0;

    const float lines = (float)GET_WHEEL_DELTA_WPARAM(wp) / WHEEL_DELTA;
    _view.SetStackScroll(_view.StackScrollTarget() + lines * _view.StackLineHeight(), true);
    Redraw();
    return 0;
  }

  case WM_CONTEXTMENU:
  {
    int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
    if (x == -1 && y == -1) { POINT p = { 10, 10 }; ClientToScreen(hwnd, &p); x = p.x; y = p.y; }
    ShowContextMenu(x, y);
    return 0;
  }

  case WM_KEYUP:
  case WM_SYSKEYUP:
    if (wp == VK_F10) return 0;     // F10 is f16 here, not the menu key
    if (_model.OnKeyUp(VkToKey(wp), KeyPressOf(lp)) != KeyResult::NotHandled) return 0;
    break;

  case WM_KILLFOCUS:
    _model.OnFocusLost();
    break;

  // Keys: F10 and Alt combinations come as system keys
  case WM_SYSKEYDOWN:
  case WM_KEYDOWN:
  {
    const KeyResult r = _model.OnKeyDown(VkToKey(wp), CurrentMods(), KeyPressOf(lp));
    if (r == KeyResult::Swallow) _skipChar = true;
    if (r != KeyResult::NotHandled) return 0;
    break;
  }

  case WM_SYSCHAR:
  case WM_CHAR:
    if (_skipChar) { _skipChar = false; return 0; }
    if (_model.OnChar((wchar_t)wp, CurrentMods(), KeyPressOf(lp)) != KeyResult::NotHandled) return 0;
    break;

  case WM_TIMER:
    if (wp == TIMER_FLASH) { KillTimer(hwnd, TIMER_FLASH); _view.SetFlashCmd(0); Redraw(); }
    if (wp == TIMER_FRAME) { KillTimer(hwnd, TIMER_FRAME); Redraw(); }
    if (wp == TIMER_HOLD)
    {
      KillTimer(hwnd, TIMER_HOLD);
      POINT pt;
      GetCursorPos(&pt);
      ScreenToClient(hwnd, &pt);
      _model.OnHoldTimer(_view.GetInput().pressed >= 0, _view.GetInput().pressed >= 0 && _view.HitTest(pt.x, pt.y) == _view.GetInput().pressed);
    }
    else if (wp == TIMER_SAVE) { KillTimer(hwnd, TIMER_SAVE); SaveNow(); }
    else if (wp == TIMER_BLINK) { KillTimer(hwnd, TIMER_BLINK); Redraw(); }
    return 0;

  case WM_ENDSESSION:
    if (wp) SaveNow();
    return 0;

  case WM_DESTROY:
    KillTimer(hwnd, TIMER_SAVE);
    SaveNow();
    PostQuitMessage(0);
    return 0;
  }

  return DefWindowProcW(hwnd, msg, wp, lp);
}

// ---------------------------------------------------------------------------
// Entry point
// ---------------------------------------------------------------------------

// Settings, the window at its saved place, the message loop; saved on exit
int MainWindow::Run(HINSTANCE hInst, int nCmdShow)
{
  INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_STANDARD_CLASSES | ICC_BAR_CLASSES | ICC_UPDOWN_CLASS | ICC_LINK_CLASS };
  InitCommonControlsEx(&icc);

  if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &_d2d)) ||
      FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown**)&_dw)))
  {
    MessageBoxW(nullptr, L"Direct2D is not available.", L"cgCalc", MB_ICONERROR);
    return 1;
  }

  _painter.Init(_d2d, _dw);
  _model.SetHost(this);
  LoadAll(_model.set, _model.calc);
  ReadSystemAccent();

  WNDCLASSEXW wc = { sizeof(wc) };
  wc.style = CS_DBLCLKS;
  wc.lpfnWndProc = WndProc;
  wc.hInstance = hInst;
  wc.hIcon = LoadIconW(hInst, MAKEINTRESOURCEW(IDI_APP));
  wc.hIconSm = (HICON)LoadImageW(hInst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.hbrBackground = nullptr;     // everything is painted by Direct2D
  wc.lpszClassName = L"cgCalcWindow";
  RegisterClassExW(&wc);

  UINT dpi = GetDpiForSystem();
  // (WndProc sets wnd at WM_NCCREATE)
  if (!CreateWindowExW(_model.set.topmost ? WS_EX_TOPMOST : 0, wc.lpszClassName, L"cgCalc", WS_OVERLAPPEDWINDOW,
                       CW_USEDEFAULT, CW_USEDEFAULT, MulDiv(454, dpi, 96), MulDiv(768, dpi, 96),
                       nullptr, nullptr, hInst, this))
    return 1;

  UpdateTitleBarTheme();

  _tip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX,
                          0, 0, 0, 0, _wnd, nullptr, hInst, nullptr);
  if (_tip)
  {
    SendMessageW(_tip, TTM_SETMAXTIPWIDTH, 0, MulDiv(360, dpi, 96));
    SendMessageW(_tip, TTM_SETDELAYTIME, TTDT_INITIAL, 1000);
    UpdateTooltipActive();
    SendMessageW(_tip, TTM_SETDELAYTIME, TTDT_AUTOPOP, 20000);
  }

  _valueTip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX,
                               0, 0, 0, 0, _wnd, nullptr, hInst, nullptr);
  if (_valueTip)
  {
    SendMessageW(_valueTip, TTM_SETMAXTIPWIDTH, 0, MulDiv(360, dpi, 96));
    SendMessageW(_valueTip, TTM_SETDELAYTIME, TTDT_INITIAL, 600);
    SendMessageW(_valueTip, TTM_SETDELAYTIME, TTDT_AUTOPOP, 20000);
  }

  // Keep the window cloaked until the first frame is drawn, so it never flashes white
  BOOL cloak = TRUE;
  DwmSetWindowAttribute(_wnd, DWMWA_CLOAK, &cloak, sizeof(cloak));

  RECT wr = ToRECT(_model.set.window);
  if (wr.right - wr.left > 100 && wr.bottom - wr.top > 100 && MonitorFromRect(&wr, MONITOR_DEFAULTTONULL))
  {
    WINDOWPLACEMENT wp = { sizeof(wp) };
    GetWindowPlacement(_wnd, &wp);
    wp.rcNormalPosition = wr;
    wp.showCmd = (nCmdShow == SW_SHOWMINIMIZED || nCmdShow == SW_MINIMIZE) ? SW_SHOWMINIMIZED : SW_SHOWNORMAL;
    SetWindowPlacement(_wnd, &wp);
  }
  else
  {
    ShowWindow(_wnd, nCmdShow);
  }

  UpdateWindow(_wnd);
  cloak = FALSE;
  DwmSetWindowAttribute(_wnd, DWMWA_CLOAK, &cloak, sizeof(cloak));

  MSG msg;
  while (GetMessageW(&msg, nullptr, 0, 0))
  {
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }

  ReleaseTarget();
  _painter.ClearCaches();
  SafeRelease(_dw);
  SafeRelease(_d2d);
  return 0;
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int nCmdShow)
{
  // Character classes and case from the system (memory names: towlower / iswalpha know only ASCII in
  // the "C" locale). Only LC_CTYPE: numbers are formatted by the engine itself.
  setlocale(LC_CTYPE, "");

  static MainWindow app;    // (static: big, and alive until the very end)
  return app.Run(hInst, nCmdShow);
}
