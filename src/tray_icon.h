#pragma once
#include "settings.h"
#include <windows.h>
#include <shellapi.h>
#include <string>

constexpr UINT WM_APP_TRAY_ICON = WM_APP + 102;

enum TrayMenuCmd : UINT {
    IDM_SHOW_POPUP    = 1001,
    IDM_SHOW_HOLIDAYS = 1002,
    IDM_SHOW_WEATHER  = 1003,
    IDM_THEME_SYSTEM  = 1004,
    IDM_THEME_LIGHT   = 1005,
    IDM_THEME_DARK    = 1006,
    IDM_THEME_GLASS   = 1007,
    IDM_SHOW_HIJRI    = 1008,
    IDM_STARTUP       = 1009,
    IDM_REFRESH       = 1010,
    IDM_EXIT          = 1011,
    IDM_CITY_BASE     = 2000 // 2000 .. 2050 for weather cities
};

class TrayIcon {
public:
    TrayIcon();
    ~TrayIcon();

    bool create(HWND ownerHwnd, int jalaliDay, bool darkTaskbar, const std::wstring& tooltip);
    void update(int jalaliDay, bool darkTaskbar, const std::wstring& tooltip);
    void remove();
    void showContextMenu(ThemeMode themeMode, bool startupEnabled, bool showHijri, int activeCityIndex);
    int showCityMenuAt(POINT screenPt, int activeCityIndex);

private:
    HICON createDayIcon(int jalaliDay, bool darkTaskbar);

    HWND m_hwnd = nullptr;
    NOTIFYICONDATAW m_nid{};
    HICON m_icon = nullptr;
    bool m_added = false;
    int m_lastDay = -1;
    bool m_lastDark = false;
};
