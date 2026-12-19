// Settings window of the Linux platform: the controls of the Windows settings dialog, drawn with the
// Painter in a plain X window (no toolkit). Changes apply at once; Cancel restores the settings it
// started with. Not modal: the calculator stays usable while it is open.
#pragma once
#include <functional>
#include <string>
#include <vector>
#include "X11Popup.h"
#include "../Settings.h"

class SettingsWindow
{
public:
  struct Host
  {
    std::function<void()> changed;                                                    // apply the settings
    std::function<int(const std::vector<X11Popup::Item>&, int rootX, int rootY)> menu; // modal menu: chosen id, 0 = none
    std::function<void(unsigned ms)> startTipTimer;                                   // OnTipTimer() after ms
    std::function<void(bool ok)> closed;
  };

  SettingsWindow(Display*& dpy, CairoPainter& painter) : _dpy(dpy), _painter(painter), _tip(dpy, painter, X11Popup::Tip) {}
  ~SettingsWindow() { Destroy(); }
  SettingsWindow(const SettingsWindow&) = delete;
  SettingsWindow& operator=(const SettingsWindow&) = delete;

  // Opens beside the window 'owner' (raised if it is open already)
  void Show(Settings& s, Window owner, float scale, const X11Popup::Colors& colors, const Host& host);
  bool Shown() const { return _win != 0; }

  // Colors changed (another theme): used from the next Draw
  void SetColors(const X11Popup::Colors& colors) { _colors = colors; }

  // An event of this window or of its tooltip; true if it was one
  bool HandleEvent(const XEvent& ev);
  void OnTipTimer();

  // The settings changed outside the window (stack lines dragged, always on top from the menu)
  void Refresh() { Draw(); }

  // Closed without asking (the app quits): the settings stay as they are
  void Destroy();

private:
  enum Type { Group, Label, Check, Slider, Spin, Choice, Button, Swatch, SatVal, Hue, Note, Link };
  enum Id
  {
    I_None, I_DispFont, I_DispSize, I_BtnFont, I_BtnSize, I_Depth, I_DepthWide, I_Prec, I_VecPrec, I_RowScale,
    I_LayLand, I_LayFull, I_LayHalf, I_LayDisp, I_ChangeCue, I_Hover, I_Tooltips, I_ModKey, I_Sticky, I_BF16,
    I_Topmost, I_RollAll, I_InvertRoll, I_RoundSteps, I_Preset, I_Random, I_Effects, I_Rounding, I_SatVal, I_Hue,
    I_MemGap, I_Defaults, I_Ok, I_Cancel, I_WebLink, I_Swatch0
  };

  struct Ctl
  {
    Type type;
    float x, y, w, h;          // 96 dpi pixels
    int id;
    std::wstring text;
    const wchar_t* tip = nullptr;
    int lo = 0, hi = 0;        // slider / spin range
  };

  Display*& _dpy;
  CairoPainter& _painter;
  X11Popup _tip;
  Window _win = 0, _owner = 0;
  Atom _wmDelete = 0;
  float _scale = 1;
  int _w = 0, _h = 0;
  X11Popup::Colors _colors;
  Host _host;
  Settings* _s = nullptr;
  Settings _backup;
  std::vector<Ctl> _ctls;
  std::vector<std::wstring> _fonts;

  int _hot = -1, _pressed = -1;  // control under the pointer, pressed control
  int _spinDir = 0;              // spin: the pressed half (-1 / +1)
  bool _dragging = false;        // a swatch is being dragged onto another
  int _pressX = 0, _pressY = 0, _lastX = 0, _lastY = 0;
  int _sel = TC_Accent;          // color shown in the picker
  float _hueSel = 0, _satSel = 0, _valSel = 0;
  int _tipCtl = -1;

  float S(float v) const { return v * _scale; }
  TextFont Font(bool bold = false) const;
  RectF R(const Ctl& c) const { return RectF(S(c.x), S(c.y), S(c.x + c.w), S(c.y + c.h)); }
  void Build();
  int CtlAt(int x, int y) const;
  bool Enabled(const Ctl& c) const;
  int Value(int id) const;
  void SetValue(int id, int v);
  bool Flag(int id) const;
  void SetFlag(int id, bool v);
  std::wstring ChoiceText(int id) const;
  void OpenChoice(const Ctl& c);
  int PresetIndex() const;       // -1 System, presets 0.., -2 Custom
  void Changed();
  void SliderTo(const Ctl& c, int x);
  void PickerTo(const Ctl& c, int x, int y);
  void SelectColor(int i);
  void Close(bool ok);
  void Draw();
  void DrawCtl(const Ctl& c, int index);
};
