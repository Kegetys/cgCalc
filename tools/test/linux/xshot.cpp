// xshot: starts its own cgCalc (Linux), sends it input, saves a PNG of its window and closes it.
// The Linux counterpart of tools/test/shot.ps1; input goes only to the windows it started.
//   xshot <cgCalc> <out.png> "<items>"
// Items separated by '|':
//   k:text      typed characters (backtick = Enter), each as a key press + release
//   K:name      one key by its X keysym name, with optional modifiers: K:ctrl+c, K:shift+Tab, K:F1, K:alt+x
//   c:x,y       left click, r:x,y right click, h:x,y pointer move (hover), m:x,y,n wheel n notches (up > 0)
//   d:x,y0,y1   left-button drag
//   p:x,y,ms    left button held for ms
//   w:ms        wait
//   z:w,h       resize the window (client size)
//   s:file.png  an extra screenshot now; an open menu / tooltip / help window goes to file-pop.png
//   P:text      this text becomes the PRIMARY selection (what a middle click pastes)
//   M:x,y       middle click
//   t:1         the items after this go to cgCalc's other framed window (settings); t:0 back to the main one
// Events are sent with XSendEvent (synthetic), so the real pointer and keyboard are not touched.
// Build: g++ -O1 -o xshot xshot.cpp $(pkg-config --cflags --libs x11 cairo)
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/Xatom.h>
#include <X11/XKBlib.h>
#include <X11/keysym.h>
#include <cairo.h>
#include <ctime>
#include <algorithm>
#include <unistd.h>
#include <signal.h>
#include <sys/wait.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <string>
#include <vector>
#include <chrono>
#include <thread>

static Display* dpy;
static Window win;
static pid_t child;

// The PRIMARY selection (P: item): this text is handed out while waiting
static Window g_selWin = 0;
static std::string g_primary;

static void ServeSelection()
{
  while (g_selWin && XPending(dpy))
  {
    XEvent ev;
    XNextEvent(dpy, &ev);
    if (ev.type != SelectionRequest) continue;
    const XSelectionRequestEvent& r = ev.xselectionrequest;
    XSelectionEvent n = {};
    n.type = SelectionNotify;
    n.requestor = r.requestor; n.selection = r.selection; n.target = r.target; n.time = r.time;
    const Atom utf8 = XInternAtom(dpy, "UTF8_STRING", False);
    if (r.target == utf8 || r.target == XA_STRING)
    {
      XChangeProperty(dpy, r.requestor, r.property, r.target, 8, PropModeReplace, (const unsigned char*)g_primary.data(), (int)g_primary.size());
      n.property = r.property;
    }

    XSendEvent(dpy, r.requestor, False, NoEventMask, (XEvent*)&n);
    XFlush(dpy);
  }
}

static void Sleep(int ms)
{
  for (int t = 0; t < ms; t += 10)
  {
    ServeSelection();
    std::this_thread::sleep_for(std::chrono::milliseconds(std::min(10, ms - t)));
  }
}

// Windows under the root and one level below it (a window manager may reparent them into frames)
static std::vector<Window> TopWindows()
{
  std::vector<Window> out;
  Window root, parent, *kids = nullptr;
  unsigned n = 0;
  if (XQueryTree(dpy, DefaultRootWindow(dpy), &root, &parent, &kids, &n))
    for (unsigned i = 0; i < n; i++)
    {
      out.push_back(kids[i]);
      Window* sub = nullptr;
      unsigned m = 0;
      if (XQueryTree(dpy, kids[i], &root, &parent, &sub, &m))
        for (unsigned j = 0; j < m; j++) out.push_back(sub[j]);
      if (sub) XFree(sub);
    }

  if (kids) XFree(kids);
  return out;
}

// The main window of a process (by _NET_WM_PID)
static Window WindowOf(pid_t pid)
{
  Atom aPid = XInternAtom(dpy, "_NET_WM_PID", False);
  for (Window w : TopWindows())
  {
    Atom type; int fmt; unsigned long cnt, after; unsigned char* data = nullptr;
    bool match = false;
    if (XGetWindowProperty(dpy, w, aPid, 0, 1, False, XA_CARDINAL, &type, &fmt, &cnt, &after, &data) == Success && data)
    {
      match = cnt == 1 && (pid_t)*(long*)data == pid;
      XFree(data);
    }

    XWindowAttributes wa;
    if (match && XGetWindowAttributes(dpy, w, &wa) && wa.map_state == IsViewable) return w;
  }

  return 0;
}

// A mapped popup of cgCalc (menu, tooltip, help): class "cgCalc", or override-redirect
static Window mainWin = 0;
static Window PopupWindow()
{
  Window found = 0;
  for (Window w : TopWindows())
  {
    if (w == win || w == mainWin) continue;
    XWindowAttributes wa;
    if (!XGetWindowAttributes(dpy, w, &wa) || wa.map_state != IsViewable) continue;
    XClassHint ch = {};
    bool ours = false;
    if (XGetClassHint(dpy, w, &ch))
    {
      ours = ch.res_class && !strcmp(ch.res_class, "cgCalc");
      XFree(ch.res_name);
      XFree(ch.res_class);
    }

    if (ours || wa.override_redirect) found = w;
  }

  return found;
}

static bool Shoot(Window w, const std::string& file)
{
  XWindowAttributes wa;
  if (!XGetWindowAttributes(dpy, w, &wa)) return false;
  XImage* img = XGetImage(dpy, w, 0, 0, (unsigned)wa.width, (unsigned)wa.height, AllPlanes, ZPixmap);
  if (!img) { fprintf(stderr, "XGetImage failed\n"); return false; }
  cairo_surface_t* s = cairo_image_surface_create(CAIRO_FORMAT_RGB24, wa.width, wa.height);
  cairo_surface_flush(s);
  unsigned char* d = cairo_image_surface_get_data(s);
  const int stride = cairo_image_surface_get_stride(s);
  for (int y = 0; y < wa.height; y++)
    for (int x = 0; x < wa.width; x++) *(uint32_t*)(d + y * stride + x * 4) = (uint32_t)XGetPixel(img, x, y) & 0xFFFFFF;
  cairo_surface_mark_dirty(s);
  const bool ok = cairo_surface_write_to_png(s, file.c_str()) == CAIRO_STATUS_SUCCESS;
  cairo_surface_destroy(s);
  XDestroyImage(img);
  printf("%s %dx%d\n", file.c_str(), wa.width, wa.height);
  return ok;
}

// cgCalc's framed window other than the main one (the settings window), 0 = none
static Window DialogWindow(Window mainWin)
{
  for (Window w : TopWindows())
  {
    if (w == mainWin) continue;
    XWindowAttributes wa;
    if (!XGetWindowAttributes(dpy, w, &wa) || wa.map_state != IsViewable || wa.override_redirect) continue;
    XClassHint ch = {};
    bool ours = false;
    if (XGetClassHint(dpy, w, &ch))
    {
      ours = ch.res_class && !strcmp(ch.res_class, "cgCalc");
      XFree(ch.res_name);
      XFree(ch.res_class);
    }

    if (ours) return w;
  }

  return 0;
}

// Key events go to the window that should get them: a menu has the keyboard while it is open
static Window KeyTarget() { Window p = PopupWindow(); XWindowAttributes wa; return p && XGetWindowAttributes(dpy, p, &wa) && wa.override_redirect ? p : win; }

static void SendKey(KeySym sym, unsigned state)
{
  const KeyCode kc = XKeysymToKeycode(dpy, sym);
  if (!kc) { fprintf(stderr, "no keycode for keysym 0x%lx\n", sym); return; }

  // A character on the shifted / AltGr level of its key
  if (XkbKeycodeToKeysym(dpy, kc, 0, 0) != sym)
  {
    if (XkbKeycodeToKeysym(dpy, kc, 0, 1) == sym) state |= ShiftMask;
    else if (XkbKeycodeToKeysym(dpy, kc, 0, 2) == sym) state |= Mod5Mask;
    else if (XkbKeycodeToKeysym(dpy, kc, 0, 3) == sym) state |= Mod5Mask | ShiftMask;
  }

  const Window target = KeyTarget();
  XKeyEvent e = {};
  e.display = dpy;
  e.window = target;
  e.root = DefaultRootWindow(dpy);
  e.time = CurrentTime;
  e.same_screen = True;
  e.keycode = kc;
  e.state = state;
  for (int type : { KeyPress, KeyRelease })
  {
    e.type = type;
    XSendEvent(dpy, target, True, type == KeyPress ? KeyPressMask : KeyReleaseMask, (XEvent*)&e);
    XFlush(dpy);
    Sleep(20);
  }
}

// While dragging, the pointer moves on the screen as a real one would even if the window moves (the
// stack line handle grows the window upwards): root coordinates from the window's place at the press
static bool g_fixRoot = false;
static int g_rootOX = 0, g_rootOY = 0;

static void RootPos(Window w, int x, int y, int& rx, int& ry)
{
  Window c;
  if (g_fixRoot && w == win) { rx = g_rootOX + x; ry = g_rootOY + y; return; }
  XTranslateCoordinates(dpy, w, DefaultRootWindow(dpy), x, y, &rx, &ry, &c);
}

// A pointer event at (x, y) in the main window's coordinates; sent to the popup that has the grab, if any
static void SendPointer(int type, int x, int y, unsigned button, unsigned state)
{
  Window target = win;
  int tx = x, ty = y, rx, ry;
  RootPos(win, x, y, rx, ry);
  Window p = PopupWindow();
  XWindowAttributes wa;
  if (p && XGetWindowAttributes(dpy, p, &wa) && wa.override_redirect && type != MotionNotify)
  {
    Window c;
    target = p;
    XTranslateCoordinates(dpy, DefaultRootWindow(dpy), p, rx, ry, &tx, &ty, &c);
  }

  XEvent e = {};
  if (type == MotionNotify)
  {
    XMotionEvent& m = e.xmotion;
    m.type = MotionNotify; m.display = dpy; m.window = target; m.root = DefaultRootWindow(dpy);
    m.x = tx; m.y = ty; m.x_root = rx; m.y_root = ry; m.state = state; m.same_screen = True;
    XSendEvent(dpy, target, True, PointerMotionMask, &e);
  }
  else
  {
    XButtonEvent& b = e.xbutton;
    b.type = type; b.display = dpy; b.window = target; b.root = DefaultRootWindow(dpy);
    b.x = tx; b.y = ty; b.x_root = rx; b.y_root = ry; b.button = button; b.state = state; b.same_screen = True;
    timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    b.time = (Time)(ts.tv_sec * 1000 + ts.tv_nsec / 1000000);   // (double-clicks are timed)
    XSendEvent(dpy, target, True, type == ButtonPress ? ButtonPressMask : ButtonReleaseMask, &e);
  }

  XFlush(dpy);
  Sleep(20);
}

static void Click(int x, int y, unsigned button, int holdMs = 30)
{
  SendPointer(MotionNotify, x, y, 0, 0);
  SendPointer(ButtonPress, x, y, button, 0);
  Sleep(holdMs);
  SendPointer(ButtonRelease, x, y, button, button == 1 ? Button1Mask : button == 3 ? Button3Mask : 0);
}

static KeySym CharSym(char c)
{
  if (c == '`') return XK_Return;
  if (c == ' ') return XK_space;
  char name[2] = { c, 0 };
  KeySym s = XStringToKeysym(name);
  if (s != NoSymbol) return s;
  switch (c)
  {
  case '+': return XK_plus; case '-': return XK_minus; case '*': return XK_asterisk; case '/': return XK_slash;
  case '.': return XK_period; case ',': return XK_comma; case '^': return XK_asciicircum; case '%': return XK_percent;
  case '&': return XK_ampersand; case '|': return XK_bar; case '~': return XK_asciitilde; case '<': return XK_less;
  case '>': return XK_greater; case '(': return XK_parenleft; case ')': return XK_parenright;
  case '=': return XK_equal; case '_': return XK_underscore;
  }

  return NoSymbol;
}

// (a popup may close between two events sent to it)
static int IgnoreErrors(Display*, XErrorEvent*) { return 0; }

int main(int argc, char** argv)
{
  if (argc < 3) { fprintf(stderr, "usage: xshot <cgCalc> <out.png> [items]\n"); return 2; }
  dpy = XOpenDisplay(nullptr);
  if (!dpy) { fprintf(stderr, "no display\n"); return 1; }
  XSetErrorHandler(IgnoreErrors);

  child = fork();
  if (child == 0) { execl(argv[1], argv[1], (char*)nullptr); _exit(127); }

  for (int i = 0; i < 100 && !(win = WindowOf(child)); i++) Sleep(50);
  if (!win) { fprintf(stderr, "cgCalc window not found\n"); kill(child, SIGTERM); return 1; }
  Sleep(400);
  mainWin = win;

  const std::string items = argc > 3 ? argv[3] : "";
  size_t pos = 0;
  int extra = 0;
  while (pos <= items.size() && !items.empty())
  {
    size_t bar = items.find('|', pos);
    // (a '|' right after "k:" or inside k: text is a character: "k:|" types it)
    std::string it = items.substr(pos, bar == std::string::npos ? std::string::npos : bar - pos);
    if (it == "k:" && bar != std::string::npos) { it = "k:|"; bar = items.find('|', bar + 1); }
    pos = bar == std::string::npos ? items.size() + 1 : bar + 1;
    if (it.size() < 2 || it[1] != ':') continue;
    const std::string a = it.substr(2);
    int x = 0, y = 0, z = 0;
    switch (it[0])
    {
    case 'k':
      for (char c : a) { KeySym s = CharSym(c); if (s != NoSymbol) SendKey(s, 0); }
      break;
    case 'K':
    {
      unsigned state = 0;
      std::string name = a;
      for (;;)
      {
        size_t plus = name.find('+');
        if (plus == std::string::npos || plus == 0) break;
        const std::string m = name.substr(0, plus);
        if (m == "ctrl") state |= ControlMask; else if (m == "shift") state |= ShiftMask; else if (m == "alt") state |= Mod1Mask;
        name = name.substr(plus + 1);
      }

      KeySym s = XStringToKeysym(name.c_str());
      if (s == NoSymbol && name.size() == 1) s = CharSym(name[0]);
      if (s == NoSymbol) fprintf(stderr, "unknown key %s\n", name.c_str());
      else SendKey(s, state);
      break;
    }
    case 'c': sscanf(a.c_str(), "%d,%d", &x, &y); Click(x, y, 1); break;
    case 'r': sscanf(a.c_str(), "%d,%d", &x, &y); Click(x, y, 3); break;
    case 'M': sscanf(a.c_str(), "%d,%d", &x, &y); Click(x, y, 2); break;
    case 'P':
      if (!g_selWin) g_selWin = XCreateSimpleWindow(dpy, DefaultRootWindow(dpy), 0, 0, 1, 1, 0, 0, 0);
      g_primary = a;
      XSetSelectionOwner(dpy, XA_PRIMARY, g_selWin, CurrentTime);
      XFlush(dpy);
      break;
    case 'p': sscanf(a.c_str(), "%d,%d,%d", &x, &y, &z); Click(x, y, 1, z); break;
    case 'h': sscanf(a.c_str(), "%d,%d", &x, &y); SendPointer(MotionNotify, x, y, 0, 0); break;
    case 'm':
      sscanf(a.c_str(), "%d,%d,%d", &x, &y, &z);
      for (int i = 0; i < abs(z); i++) Click(x, y, z > 0 ? 4 : 5, 1);
      break;
    case 'd':
    {
      sscanf(a.c_str(), "%d,%d,%d", &x, &y, &z);
      RootPos(win, 0, 0, g_rootOX, g_rootOY);
      g_fixRoot = true;
      SendPointer(MotionNotify, x, y, 0, 0);
      SendPointer(ButtonPress, x, y, 1, 0);
      const int steps = 10;
      for (int i = 1; i <= steps; i++) { SendPointer(MotionNotify, x, y + (z - y) * i / steps, 0, Button1Mask); Sleep(30); }
      SendPointer(ButtonRelease, x, z, 1, Button1Mask);
      g_fixRoot = false;
      break;
    }
    case 'w': Sleep(atoi(a.c_str())); break;
    case 't':
      if (atoi(a.c_str()) == 0) win = mainWin;
      else
      {
        Window d = 0;
        for (int i = 0; i < 40 && !(d = DialogWindow(mainWin)); i++) Sleep(50);
        if (d) win = d; else fprintf(stderr, "no settings window\n");
      }
      break;
    case 'z':
      sscanf(a.c_str(), "%d,%d", &x, &y);
      XResizeWindow(dpy, win, (unsigned)x, (unsigned)y);
      XFlush(dpy);
      Sleep(30);
      break;
    case 's':
    {
      Sleep(150);
      Shoot(win, a);
      if (Window p = PopupWindow())
      {
        std::string f = a;
        const size_t dot = f.rfind('.');
        f = (dot == std::string::npos ? f : f.substr(0, dot)) + "-pop.png";
        Shoot(p, f);
      }
      extra++;
      break;
    }
    }

    Sleep(30);
  }

  Sleep(300);
  Shoot(win, argv[2]);

  // Close it like the window manager does (it saves its state)
  XEvent e = {};
  e.xclient.type = ClientMessage;
  e.xclient.window = mainWin;
  e.xclient.message_type = XInternAtom(dpy, "WM_PROTOCOLS", False);
  e.xclient.format = 32;
  e.xclient.data.l[0] = (long)XInternAtom(dpy, "WM_DELETE_WINDOW", False);
  e.xclient.data.l[1] = CurrentTime;
  XSendEvent(dpy, mainWin, False, NoEventMask, &e);
  XFlush(dpy);

  int status = 0;
  for (int i = 0; i < 60; i++)
  {
    if (waitpid(child, &status, WNOHANG) == child) { XCloseDisplay(dpy); return 0; }
    Sleep(50);
  }

  fprintf(stderr, "cgCalc did not close; killed\n");
  kill(child, SIGKILL);
  waitpid(child, &status, 0);
  XCloseDisplay(dpy);
  return 1;
}
