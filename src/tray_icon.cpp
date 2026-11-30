#include "tray_icon.h"
#include "weather.h"
#include <cstring>

TrayIcon::TrayIcon() = default;

TrayIcon::~TrayIcon() {
    remove();
}

HICON TrayIcon::createDayIcon(int /*jalaliDay*/, bool /*darkTaskbar*/) {
    int cx = GetSystemMetrics(SM_CXSMICON);
    int cy = GetSystemMetrics(SM_CYSMICON);
    HICON hIcon = static_cast<HICON>(LoadImageW(
        GetModuleHandleW(nullptr),
        MAKEINTRESOURCEW(101),
        IMAGE_ICON,
        cx > 0 ? cx : 32,
        cy > 0 ? cy : 32,
        LR_DEFAULTCOLOR
    ));
    if (hIcon) {
        return hIcon;
    }
    return LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(101));
}

bool TrayIcon::create(HWND ownerHwnd, int jalaliDay, bool darkTaskbar, const std::wstring& tooltip) {
    m_hwnd = ownerHwnd;
    if (m_icon) {
        DestroyIcon(m_icon);
        m_icon = nullptr;
    }
    m_icon = createDayIcon(jalaliDay, darkTaskbar);
    m_lastDay = jalaliDay;
    m_lastDark = darkTaskbar;

    std::memset(&m_nid, 0, sizeof(m_nid));
    m_nid.cbSize = sizeof(m_nid);
    m_nid.hWnd = m_hwnd;
    m_nid.uID = 1;
    m_nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
    m_nid.uCallbackMessage = WM_APP_TRAY_ICON;
    m_nid.hIcon = m_icon;
    wcsncpy_s(m_nid.szTip, tooltip.c_str(), _TRUNCATE);

    m_added = Shell_NotifyIconW(NIM_ADD, &m_nid) != FALSE;
    if (m_added) {
        m_nid.uVersion = NOTIFYICON_VERSION_4;
        Shell_NotifyIconW(NIM_SETVERSION, &m_nid);
        // Re-apply NIF_SHOWTIP after switching to NOTIFYICON_VERSION_4 so Windows displays szTip
        m_nid.uFlags = NIF_TIP | NIF_SHOWTIP;
        Shell_NotifyIconW(NIM_MODIFY, &m_nid);
    }
    return m_added;
}

void TrayIcon::update(int jalaliDay, bool darkTaskbar, const std::wstring& tooltip) {
    if (!m_added) {
        create(m_hwnd, jalaliDay, darkTaskbar, tooltip);
        return;
    }
    if (jalaliDay != m_lastDay || darkTaskbar != m_lastDark) {
        HICON nextIcon = createDayIcon(jalaliDay, darkTaskbar);
        if (nextIcon) {
            if (m_icon) DestroyIcon(m_icon);
            m_icon = nextIcon;
            m_nid.hIcon = m_icon;
            m_lastDay = jalaliDay;
            m_lastDark = darkTaskbar;
        }
    }
    wcsncpy_s(m_nid.szTip, tooltip.c_str(), _TRUNCATE);
    m_nid.uFlags = NIF_ICON | NIF_TIP | NIF_SHOWTIP;
    Shell_NotifyIconW(NIM_MODIFY, &m_nid);
}

void TrayIcon::remove() {
    if (m_added) {
        Shell_NotifyIconW(NIM_DELETE, &m_nid);
        m_added = false;
    }
    if (m_icon) {
        DestroyIcon(m_icon);
        m_icon = nullptr;
    }
}

void TrayIcon::showContextMenu(ThemeMode themeMode, bool startupEnabled, bool showHijri, int activeCityIndex) {
    HMENU hMenu = CreatePopupMenu();
    if (!hMenu) return;

    AppendMenuW(hMenu, MF_STRING, IDM_SHOW_POPUP, L"نمایش تقویم امروز");
    AppendMenuW(hMenu, MF_STRING, IDM_SHOW_HOLIDAYS, L"نمایش تعطیلات رسمی سال");
    AppendMenuW(hMenu, MF_STRING, IDM_SHOW_WEATHER, L"نمایش پیش‌بینی آب‌وهوا");
    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);

    HMENU hCitySub = CreatePopupMenu();
    if (hCitySub) {
        const auto& cities = Weather::getCities();
        for (size_t i = 0; i < cities.size(); ++i) {
            UINT flags = MF_STRING | (static_cast<int>(i) == activeCityIndex ? MF_CHECKED : 0);
            AppendMenuW(hCitySub, flags, IDM_CITY_BASE + static_cast<UINT>(i), cities[i].nameFa);
        }
        AppendMenuW(hMenu, MF_POPUP, reinterpret_cast<UINT_PTR>(hCitySub), L"شهر آب‌وهوا");
    }

    AppendMenuW(hMenu, MF_STRING | (showHijri ? MF_CHECKED : 0),
                IDM_SHOW_HIJRI, L"نمایش تقویم هجری قمری");

    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(hMenu, MF_STRING | (themeMode == ThemeMode::System ? MF_CHECKED : 0),
                IDM_THEME_SYSTEM, L"تم خودکار (مطابق ویندوز)");
    AppendMenuW(hMenu, MF_STRING | (themeMode == ThemeMode::Light ? MF_CHECKED : 0),
                IDM_THEME_LIGHT, L"تم روشن");
    AppendMenuW(hMenu, MF_STRING | (themeMode == ThemeMode::Dark ? MF_CHECKED : 0),
                IDM_THEME_DARK, L"تم تاریک");
    AppendMenuW(hMenu, MF_STRING | (themeMode == ThemeMode::LiquidGlass ? MF_CHECKED : 0),
                IDM_THEME_GLASS, L"تم شیشه‌ای");

    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(hMenu, MF_STRING | (startupEnabled ? MF_CHECKED : 0),
                IDM_STARTUP, L"شروع خودکار با ویندوز");
    AppendMenuW(hMenu, MF_STRING, IDM_REFRESH, L"بروزرسانی تقویم و آب‌وهوا");
    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(hMenu, MF_STRING, IDM_EXIT, L"خروج");

    POINT pt{};
    GetCursorPos(&pt);
    SetForegroundWindow(m_hwnd);
    TrackPopupMenu(hMenu, TPM_RIGHTALIGN | TPM_BOTTOMALIGN | TPM_RIGHTBUTTON, pt.x, pt.y, 0, m_hwnd, nullptr);
    PostMessageW(m_hwnd, WM_NULL, 0, 0);
    DestroyMenu(hMenu);
}

int TrayIcon::showCityMenuAt(POINT screenPt, int activeCityIndex) {
    HMENU hMenu = CreatePopupMenu();
    if (!hMenu) return -1;

    const auto& cities = Weather::getCities();
    for (size_t i = 0; i < cities.size(); ++i) {
        UINT flags = MF_STRING | (static_cast<int>(i) == activeCityIndex ? MF_CHECKED : 0);
        AppendMenuW(hMenu, flags, IDM_CITY_BASE + static_cast<UINT>(i), cities[i].nameFa);
    }

    SetForegroundWindow(m_hwnd);
    UINT cmd = TrackPopupMenu(
        hMenu,
        TPM_RIGHTALIGN | TPM_TOPALIGN | TPM_RIGHTBUTTON | TPM_RETURNCMD | TPM_NONOTIFY,
        screenPt.x, screenPt.y, 0, m_hwnd, nullptr
    );
    PostMessageW(m_hwnd, WM_NULL, 0, 0);
    DestroyMenu(hMenu);

    if (cmd >= IDM_CITY_BASE && cmd < IDM_CITY_BASE + cities.size()) {
        return static_cast<int>(cmd - IDM_CITY_BASE);
    }
    return -1;
}
