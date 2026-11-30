#pragma once
#include "settings.h"
#include <windows.h>
#include <shellapi.h>
#include <string>

constexpr UINT WM_APP_TRAY_ICON = WM_APP + 102;

enum TrayMenuCmd : UINT {
    IDM_SHOW_POPUP   = 1001,
    IDM_THEME_SYSTEM = 1002,
    IDM_THEME_LIGHT  = 1003,
    IDM_THEME_DARK   = 1004,
    IDM_STARTUP      = 1005,
    IDM_REFRESH      = 1006,
    IDM_EXIT         = 1007
};

class TrayIcon {
public:
    TrayIcon();
    ~TrayIcon();

    bool create(HWND ownerHwnd, int jalaliDay, bool darkTaskbar, const std::wstring& tooltip);
    void update(int jalaliDay, bool darkTaskbar, const std::wstring& tooltip);
    void remove();
    void showContextMenu(ThemeMode themeMode, bool startupEnabled);

private:
    HICON createDayIcon(int jalaliDay, bool darkTaskbar);

    HWND m_hwnd = nullptr;
    NOTIFYICONDATAW m_nid{};
    HICON m_icon = nullptr;
    bool m_added = false;
    int m_lastDay = -1;
    bool m_lastDark = false;
};
