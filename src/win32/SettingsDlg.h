// cgCalc - settings and theme editor dialog
#pragma once
#include <functional>
#include "../Settings.h"

// Shows the modal settings dialog. Changes are written to 's' immediately and
// onChange() is called so the main window can preview them live. On Cancel the
// original settings are restored (and onChange() called again).
bool ShowSettingsDialog(HWND owner, Settings& s, std::function<void()> onChange);
