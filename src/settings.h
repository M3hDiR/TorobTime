#pragma once
#include <string>

enum class ThemeMode : int {
    System = 0, // Follow Windows AppsUseLightTheme (default)
    Light  = 1,
    Dark   = 2
};

namespace Settings {

// Theme management
ThemeMode loadThemeMode();
void saveThemeMode(ThemeMode mode);
bool isWindowsDarkTheme();
bool resolveIsDarkTheme(ThemeMode mode);

// Windows Startup (HKCU\Software\Microsoft\Windows\CurrentVersion\Run)
bool isStartupEnabled();
bool setStartupEnabled(bool enable);

// Show Hijri (Islamic) calendar row (default: false)
bool loadShowHijri();
void saveShowHijri(bool show);

// Weather city selection (index into Weather::getCities())
int loadCityIndex();
void saveCityIndex(int index);

// App data directory (%LOCALAPPDATA%\TorobTime)
std::wstring getAppDataDir();

} // namespace Settings
