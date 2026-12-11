// Windows side of the settings: where cgCalc.ini lives, UTF-8 file I/O, the system dark mode
#include <windows.h>
#include "../Settings.h"
#include "../Calc.h"

// Windows "app mode" is dark (AppsUseLightTheme = 0)
bool SystemDarkMode()
{
  DWORD light = 1, size = sizeof(light);
  RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"AppsUseLightTheme",
               RRF_RT_REG_DWORD, nullptr, &light, &size);
  return light == 0;
}

namespace
{
  // cgCalc.ini next to the exe (portable use) ...
  std::wstring ExeIniPath()
  {
    wchar_t path[MAX_PATH];
    DWORD n = GetModuleFileNameW(nullptr, path, MAX_PATH);
    std::wstring p(path, n);
    size_t dot = p.find_last_of(L'.');
    size_t slash = p.find_last_of(L"\\/");
    if (dot != std::wstring::npos && (slash == std::wstring::npos || dot > slash)) p.resize(dot);
    return p + L".ini";
  }

  // ... or in %APPDATA%\cgCalc when the exe's folder isn't writable
  std::wstring AppDataIniPath(bool create)
  {
    // (from the environment, not SHGetFolderPath: that would load shell32 and windows.storage)
    wchar_t path[MAX_PATH];
    const DWORD n = GetEnvironmentVariableW(L"APPDATA", path, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return L"";

    std::wstring dir = std::wstring(path, n) + L"\\cgCalc";
    if (create) CreateDirectoryW(dir.c_str(), nullptr);
    return dir + L"\\cgCalc.ini";
  }

  bool FileExists(const std::wstring& p)
  {
    DWORD a = GetFileAttributesW(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
  }

  // A UTF-8 file as text
  bool ReadText(const std::wstring& path, std::wstring& text)
  {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;

    LARGE_INTEGER size;
    GetFileSizeEx(h, &size);
    if (size.QuadPart > 64 * 1024 * 1024) { CloseHandle(h); return false; }

    std::string data((size_t)size.QuadPart, '\0');
    DWORD read = 0;
    BOOL ok = data.empty() || ReadFile(h, &data[0], (DWORD)data.size(), &read, nullptr);
    CloseHandle(h);
    if (!ok) return false;

    data.resize(read);

    int wlen = MultiByteToWideChar(CP_UTF8, 0, data.data(), (int)data.size(), nullptr, 0);
    text.assign(wlen, L'\0');
    if (wlen) MultiByteToWideChar(CP_UTF8, 0, data.data(), (int)data.size(), &text[0], wlen);
    return true;
  }

  // Text to a UTF-8 file
  bool WriteText(const std::wstring& path, const std::wstring& text)
  {
    int len = WideCharToMultiByte(CP_UTF8, 0, text.data(), (int)text.size(), nullptr, 0, nullptr, nullptr);
    std::string data(len, '\0');
    if (len) WideCharToMultiByte(CP_UTF8, 0, text.data(), (int)text.size(), &data[0], len, nullptr, nullptr);

    // Write to a temp file and swap it in so a crash never leaves a half-written ini
    std::wstring tmp = path + L".tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;

    DWORD written = 0;
    BOOL ok = WriteFile(h, data.data(), (DWORD)data.size(), &written, nullptr);
    CloseHandle(h);
    if (!ok || written != data.size()) { DeleteFileW(tmp.c_str()); return false; }
    if (!MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) { DeleteFileW(tmp.c_str()); return false; }
    return true;
  }

  std::wstring g_iniPath;
}

// Settings and state from the ini; no ini (first start): a theme for the current light / dark mode
void LoadAll(Settings& s, Calculator& calc)
{
  std::wstring exePath = ExeIniPath();
  std::wstring appPath = AppDataIniPath(false);
  g_iniPath = (!FileExists(exePath) && !appPath.empty() && FileExists(appPath)) ? appPath : exePath;

  std::wstring text;
  if (!ReadText(g_iniPath, text)) { s.ChooseFirstTheme(); return; }
  LoadSettingsText(text, s, calc);
}

// Settings and state to the ini (next to the exe if it can be written there, else %APPDATA%)
void SaveAll(const Settings& s, const Calculator& calc)
{
  const std::wstring t = SaveSettingsText(s, calc);
  if (g_iniPath.empty()) g_iniPath = ExeIniPath();
  if (!WriteText(g_iniPath, t))
  {
    // Exe folder not writable (e.g. Program Files): fall back to %APPDATA%
    std::wstring app = AppDataIniPath(true);
    if (!app.empty() && WriteText(app, t)) g_iniPath = app;
  }
}
