#include "settings.h"
#include <windows.h>
#include <shlobj.h>

namespace Settings {

static const wchar_t* kAppRegPath     = L"Software\\TorobTime";
static const wchar_t* kThemeValueName = L"ThemeMode";
static const wchar_t* kCityValueName  = L"CityIndex";
static const wchar_t* kHijriValueName = L"ShowHijri";
static const wchar_t* kRunRegPath     = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static const wchar_t* kRunValueName   = L"TorobTime";

ThemeMode loadThemeMode() {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kAppRegPath, 0, KEY_READ, &hKey) != ERROR_SUCCESS) {
        return ThemeMode::System;
    }
    DWORD val = 0;
    DWORD size = sizeof(val);
    DWORD type = 0;
    LONG res = RegQueryValueExW(hKey, kThemeValueName, nullptr, &type, reinterpret_cast<LPBYTE>(&val), &size);
    RegCloseKey(hKey);
    if (res == ERROR_SUCCESS && type == REG_DWORD && val <= 3) {
        return static_cast<ThemeMode>(val);
    }
    return ThemeMode::System;
}

void saveThemeMode(ThemeMode mode) {
    HKEY hKey = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kAppRegPath, 0, nullptr, 0, KEY_WRITE, nullptr, &hKey, nullptr) == ERROR_SUCCESS) {
        DWORD val = static_cast<DWORD>(mode);
        RegSetValueExW(hKey, kThemeValueName, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&val), sizeof(val));
        RegCloseKey(hKey);
    }
}

bool isWindowsDarkTheme() {
    HKEY hKey = nullptr;
    const wchar_t* path = L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize";
    if (RegOpenKeyExW(HKEY_CURRENT_USER, path, 0, KEY_READ, &hKey) != ERROR_SUCCESS) {
        return false; // default light
    }
    DWORD appsUseLight = 1;
    DWORD size = sizeof(appsUseLight);
    DWORD type = 0;
    LONG res = RegQueryValueExW(hKey, L"AppsUseLightTheme", nullptr, &type, reinterpret_cast<LPBYTE>(&appsUseLight), &size);
    RegCloseKey(hKey);
    if (res == ERROR_SUCCESS && type == REG_DWORD) {
        return appsUseLight == 0;
    }
    return false;
}

bool resolveIsDarkTheme(ThemeMode mode) {
    switch (mode) {
        case ThemeMode::Light: return false;
        case ThemeMode::Dark:  return true;
        case ThemeMode::LiquidGlass:
        case ThemeMode::System:
        default:
            return isWindowsDarkTheme();
    }
}

VisualTheme resolveVisualTheme(ThemeMode mode) {
    switch (mode) {
        case ThemeMode::Light:       return VisualTheme::Light;
        case ThemeMode::Dark:        return VisualTheme::Dark;
        case ThemeMode::LiquidGlass: return VisualTheme::LiquidGlass;
        case ThemeMode::System:
        default:
            return isWindowsDarkTheme() ? VisualTheme::Dark : VisualTheme::Light;
    }
}

static std::wstring getCurrentExePath() {
    wchar_t buf[MAX_PATH * 4]{};
    DWORD len = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(std::size(buf)));
    return std::wstring(buf, len);
}

bool isStartupEnabled() {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunRegPath, 0, KEY_READ, &hKey) != ERROR_SUCCESS) {
        return false;
    }
    DWORD type = 0;
    DWORD size = 0;
    LONG res = RegQueryValueExW(hKey, kRunValueName, nullptr, &type, nullptr, &size);
    RegCloseKey(hKey);
    return (res == ERROR_SUCCESS && (type == REG_SZ || type == REG_EXPAND_SZ) && size > sizeof(wchar_t));
}

bool setStartupEnabled(bool enable) {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunRegPath, 0, KEY_SET_VALUE, &hKey) != ERROR_SUCCESS) {
        return false;
    }
    LONG res = ERROR_SUCCESS;
    if (enable) {
        std::wstring cmd = L"\"" + getCurrentExePath() + L"\"";
        res = RegSetValueExW(
            hKey, kRunValueName, 0, REG_SZ,
            reinterpret_cast<const BYTE*>(cmd.c_str()),
            static_cast<DWORD>((cmd.size() + 1) * sizeof(wchar_t))
        );
    } else {
        res = RegDeleteValueW(hKey, kRunValueName);
        if (res == ERROR_FILE_NOT_FOUND) {
            res = ERROR_SUCCESS;
        }
    }
    RegCloseKey(hKey);
    return res == ERROR_SUCCESS;
}

bool loadShowHijri() {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kAppRegPath, 0, KEY_READ, &hKey) != ERROR_SUCCESS) {
        return false; // Hidden by default
    }
    DWORD val = 0;
    DWORD size = sizeof(val);
    DWORD type = 0;
    LONG res = RegQueryValueExW(hKey, kHijriValueName, nullptr, &type, reinterpret_cast<LPBYTE>(&val), &size);
    RegCloseKey(hKey);
    if (res == ERROR_SUCCESS && type == REG_DWORD) {
        return val != 0;
    }
    return false;
}

void saveShowHijri(bool show) {
    HKEY hKey = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kAppRegPath, 0, nullptr, 0, KEY_WRITE, nullptr, &hKey, nullptr) == ERROR_SUCCESS) {
        DWORD val = show ? 1 : 0;
        RegSetValueExW(hKey, kHijriValueName, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&val), sizeof(val));
        RegCloseKey(hKey);
    }
}

int loadCityIndex() {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kAppRegPath, 0, KEY_READ, &hKey) != ERROR_SUCCESS) {
        return 0; // Tehran default
    }
    DWORD val = 0;
    DWORD size = sizeof(val);
    DWORD type = 0;
    LONG res = RegQueryValueExW(hKey, kCityValueName, nullptr, &type, reinterpret_cast<LPBYTE>(&val), &size);
    RegCloseKey(hKey);
    if (res == ERROR_SUCCESS && type == REG_DWORD) {
        return static_cast<int>(val);
    }
    return 0;
}

void saveCityIndex(int index) {
    HKEY hKey = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kAppRegPath, 0, nullptr, 0, KEY_WRITE, nullptr, &hKey, nullptr) == ERROR_SUCCESS) {
        DWORD val = static_cast<DWORD>(index >= 0 ? index : 0);
        RegSetValueExW(hKey, kCityValueName, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&val), sizeof(val));
        RegCloseKey(hKey);
    }
}

std::wstring getAppDataDir() {
    PWSTR localAppData = nullptr;
    std::wstring dir;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &localAppData)) && localAppData) {
        dir = std::wstring(localAppData) + L"\\TorobTime";
        CoTaskMemFree(localAppData);
    } else {
        wchar_t temp[MAX_PATH]{};
        GetTempPathW(MAX_PATH, temp);
        dir = std::wstring(temp) + L"TorobTime";
    }
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir;
}

} // namespace Settings
