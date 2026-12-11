// Linux side of the settings: where cgCalc.ini lives, UTF-8 file I/O, the system dark mode
#include <unistd.h>
#include <sys/stat.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include "../Settings.h"
#include "../Calc.h"
#include "CairoPainter.h"

namespace
{
  std::string Env(const char* name) { const char* v = getenv(name); return v ? v : ""; }

  bool FileExists(const std::string& p)
  {
    struct stat st;
    return stat(p.c_str(), &st) == 0 && S_ISREG(st.st_mode);
  }

  bool ReadFile(const std::string& path, std::string& data)
  {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return false;
    data.clear();
    char buf[16384];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0 && data.size() < 64u * 1024 * 1024) data.append(buf, n);
    fclose(f);
    return true;
  }

  // cgCalc.ini next to the executable (portable use, if one is there) ...
  std::string ExeIniPath()
  {
    char path[4096];
    const ssize_t n = readlink("/proc/self/exe", path, sizeof(path) - 1);
    if (n <= 0) return "";
    std::string p(path, (size_t)n);
    const size_t slash = p.find_last_of('/');
    return (slash == std::string::npos ? std::string(".") : p.substr(0, slash)) + "/cgCalc.ini";
  }

  // ... else $XDG_CONFIG_HOME/cgCalc/cgCalc.ini (~/.config/cgCalc/cgCalc.ini)
  std::string ConfigIniPath(bool create)
  {
    std::string base = Env("XDG_CONFIG_HOME");
    if (base.empty() || base[0] != '/')
    {
      const std::string home = Env("HOME");
      if (home.empty()) return "";
      base = home + "/.config";
    }

    const std::string dir = base + "/cgCalc";
    if (create)
    {
      mkdir(base.c_str(), 0700);
      mkdir(dir.c_str(), 0700);
    }

    return dir + "/cgCalc.ini";
  }

  // Text to a UTF-8 file, through a temp file so a crash never leaves a half-written ini
  bool WriteText(const std::string& path, const std::wstring& text)
  {
    const std::string data = CairoPainter::Utf8(text);
    const std::string tmp = path + ".tmp";
    FILE* f = fopen(tmp.c_str(), "wb");
    if (!f) return false;

    bool ok = fwrite(data.data(), 1, data.size(), f) == data.size();
    ok = fflush(f) == 0 && ok;
    ok = fclose(f) == 0 && ok;
    if (!ok || rename(tmp.c_str(), path.c_str()) != 0) { unlink(tmp.c_str()); return false; }
    return true;
  }

  std::string g_iniPath;

  bool ContainsDark(std::string s)
  {
    for (char& c : s) c = (char)tolower((unsigned char)c);
    return s.find("dark") != std::string::npos;
  }

  // The first line a command prints ("" if it can't be run)
  std::string CommandLine(const char* cmd)
  {
    FILE* p = popen(cmd, "r");
    if (!p) return "";
    char buf[256] = {};
    if (!fgets(buf, sizeof(buf), p)) buf[0] = 0;
    pclose(p);
    return buf;
  }
}

namespace
{
  std::string Lower(std::string s) { for (char& c : s) c = (char)tolower((unsigned char)c); return s; }

  std::string ConfigDir()
  {
    const std::string cfg = Env("XDG_CONFIG_HOME");
    return !cfg.empty() && cfg[0] == '/' ? cfg : Env("HOME") + "/.config";
  }

  // KDE Plasma: the window background color of the color scheme in kdeglobals is dark
  int KdeDark()
  {
    std::string data;
    if (!ReadFile(ConfigDir() + "/kdeglobals", data)) return -1;
    const size_t sec = data.find("[Colors:Window]");
    if (sec != std::string::npos)
    {
      const size_t key = data.find("\nBackgroundNormal=", sec);
      const size_t next = data.find("\n[", sec + 1);
      if (key != std::string::npos && (next == std::string::npos || key < next))
      {
        int r = 0, g = 0, b = 0;
        if (sscanf(data.c_str() + key + 18, "%d,%d,%d", &r, &g, &b) == 3) return (r * 299 + g * 587 + b * 114) / 1000 < 128 ? 1 : 0;
      }
    }

    const size_t cs = data.find("\nColorScheme=");
    if (cs != std::string::npos) return ContainsDark(data.substr(cs, data.find('\n', cs + 1) - cs)) ? 1 : 0;
    return -1;
  }

  // A gsettings key: 1 = says dark, 0 = says light / default, -1 = no such key (or no gsettings)
  int GSettingsDark(const char* schemaKey)
  {
    const std::string v = CommandLine((std::string("gsettings get ") + schemaKey + " 2>/dev/null").c_str());
    if (v.empty() || v[0] != '\'') return -1;
    return ContainsDark(v) ? 1 : 0;
  }

  // The GTK 3 settings file (other desktops; KDE writes it too)
  int GtkSettingsDark()
  {
    std::string data;
    if (!ReadFile(ConfigDir() + "/gtk-3.0/settings.ini", data)) return -1;
    if (data.find("gtk-application-prefer-dark-theme=1") != std::string::npos ||
        data.find("gtk-application-prefer-dark-theme=true") != std::string::npos) return 1;
    const size_t t = data.find("gtk-theme-name=");
    return t != std::string::npos && ContainsDark(data.substr(t, data.find('\n', t) - t)) ? 1 : 0;
  }
}

// Dark desktop, by the desktop in use: GTK_THEME (e.g. "Adwaita:dark") first; Cinnamon: Mint's color
// scheme, else the GTK theme's name ("Mint-Y-Dark"); KDE: the color scheme's window color; GNOME and
// others: the color scheme, else the GTK theme's name; last the GTK 3 settings file
bool SystemDarkMode()
{
  const std::string gtkTheme = Env("GTK_THEME");
  if (!gtkTheme.empty()) return ContainsDark(gtkTheme);

  const std::string desktop = Lower(Env("XDG_CURRENT_DESKTOP"));
  int dark = -1;
  if (desktop.find("cinnamon") != std::string::npos)
  {
    if (GSettingsDark("org.x.apps.portal color-scheme") == 1) return true;   // ('default' leaves it to the theme)
    dark = GSettingsDark("org.cinnamon.desktop.interface gtk-theme");
  }
  else if (desktop.find("kde") != std::string::npos) dark = KdeDark();
  else
  {
    dark = GSettingsDark("org.gnome.desktop.interface color-scheme");
    if (dark != 1) { const int t = GSettingsDark("org.gnome.desktop.interface gtk-theme"); if (t >= 0) dark = t; }
  }

  if (dark < 0) dark = GtkSettingsDark();
  return dark == 1;
}

// Settings and state from the ini; no ini (first start): a theme for the current light / dark mode
void LoadAll(Settings& s, Calculator& calc)
{
  const std::string exePath = ExeIniPath();
  g_iniPath = (!exePath.empty() && FileExists(exePath)) ? exePath : ConfigIniPath(false);

  std::string data;
  if (g_iniPath.empty() || !ReadFile(g_iniPath, data)) { s.ChooseFirstTheme(); return; }
  LoadSettingsText(CairoPainter::Wide(data), s, calc);
}

// Settings and state to the ini (where it was read from, else the config folder)
void SaveAll(const Settings& s, const Calculator& calc)
{
  const std::wstring t = SaveSettingsText(s, calc);
  if (g_iniPath.empty() || g_iniPath == ConfigIniPath(false)) g_iniPath = ConfigIniPath(true);   // (makes the folder)
  if (g_iniPath.empty()) return;
  if (!WriteText(g_iniPath, t))
  {
    const std::string cfg = ConfigIniPath(true);
    if (!cfg.empty() && cfg != g_iniPath && WriteText(cfg, t)) g_iniPath = cfg;
  }
}
