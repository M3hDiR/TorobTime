#include "calendar.h"
#include "time_ir.h"
#include "weather.h"
#include "settings.h"
#include "taskbar_hover.h"
#include "popup_window.h"
#include "tray_icon.h"

#include <windows.h>
#include <shellapi.h>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "advapi32.lib")

namespace {

constexpr wchar_t kAppWndClass[] = L"TorobTimeControllerClass";
constexpr UINT_PTR kTimerPoll = 10;
constexpr UINT_PTR kTimerDayCheck = 11;
constexpr UINT_PTR kTimerWeatherCheck = 12;

constexpr ULONGLONG kHoverShowDelayMs = 320;
constexpr ULONGLONG kHoverHideDelayMs = 240;

class TorobTimeApp {
public:
    bool init(HINSTANCE hInst) {
        m_hInst = hInst;
        m_taskbarCreatedMsg = RegisterWindowMessageW(L"TaskbarCreated");

        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = WndProc;
        wc.hInstance = hInst;
        wc.hIcon = LoadIconW(hInst, MAKEINTRESOURCEW(101));
        wc.hIconSm = static_cast<HICON>(LoadImageW(hInst, MAKEINTRESOURCEW(101), IMAGE_ICON,
                                                   GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR));
        wc.lpszClassName = kAppWndClass;
        RegisterClassExW(&wc);

        m_hwnd = CreateWindowExW(
            0, kAppWndClass, L"TorobTime", 0,
            0, 0, 0, 0, nullptr, nullptr, hInst, this
        );
        if (!m_hwnd) return false;

        m_themeMode = Settings::loadThemeMode();
        m_startupEnabled = Settings::isStartupEnabled();
        m_showHijri = Settings::loadShowHijri();
        m_cityIndex = Weather::clampCityIndex(Settings::loadCityIndex());

        m_detector.initialize();
        if (!m_popup.create(m_hInst)) return false;

        m_popup.setCallbacks(
            [this]() { onToggleThemeClicked(); },
            [this]() { onToggleStartupClicked(); },
            [this]() { onRefreshClicked(); },
            [this](POINT screenPt) { onSelectCityClicked(screenPt); },
            [this](PopupTab tab) {
                if (tab == PopupTab::Weather) {
                    m_weather.requestSync(false);
                } else if (tab == PopupTab::Holidays) {
                    m_timeIr.requestAnnualSync(false);
                }
            },
            [this](int dayDelta) { onCalendarDayNavigate(dayDelta); }
        );

        m_timeIr.initialize(m_hwnd);
        m_weather.initialize(m_hwnd, m_cityIndex);

        DayViewData data = m_timeIr.getTodayData();
        AnnualHolidaysData annual = m_timeIr.getAnnualHolidays();
        WeatherViewData wdata = m_weather.getWeatherData();
        m_lastDay = data.info.jalali;
        VisualTheme vtheme = Settings::resolveVisualTheme(m_themeMode);
        bool isDark = Settings::resolveIsDarkTheme(m_themeMode);
        m_popup.setState(data, annual, wdata, vtheme, m_startupEnabled, m_showHijri);
        m_tray.create(m_hwnd, data.info.jalali.day, isDark, buildTooltip(data));

        SetTimer(m_hwnd, kTimerPoll, 50, nullptr);
        SetTimer(m_hwnd, kTimerDayCheck, 60000, nullptr);
        SetTimer(m_hwnd, kTimerWeatherCheck, 30 * 60 * 1000, nullptr);
        return true;
    }

    int run() {
        MSG msg{};
        while (GetMessageW(&msg, nullptr, 0, 0)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        return static_cast<int>(msg.wParam);
    }

    void shutdown() {
        if (m_hwnd) {
            KillTimer(m_hwnd, kTimerPoll);
            KillTimer(m_hwnd, kTimerDayCheck);
            KillTimer(m_hwnd, kTimerWeatherCheck);
        }
        m_popup.destroy();
        m_tray.remove();
        if (m_hwnd) {
            DestroyWindow(m_hwnd);
            m_hwnd = nullptr;
        }
    }

private:
    static std::wstring buildTooltip(const DayViewData& data) {
        return L"TorobTime - " + Calendar::getPersianWeekday(data.info.dayOfWeek) + L" " +
               Calendar::toPersianInt(data.info.jalali.day) + L" " +
               Calendar::getJalaliMonthName(data.info.jalali.month) + L" " +
               Calendar::toPersianInt(data.info.jalali.year);
    }

    void refreshUiState() {
        DayViewData viewData = m_timeIr.getDateData(m_calendarDayOffset);
        DayViewData todayData = (m_calendarDayOffset == 0) ? viewData : m_timeIr.getTodayData();
        AnnualHolidaysData annual = m_timeIr.getAnnualHolidays();
        WeatherViewData wdata = m_weather.getWeatherData();
        VisualTheme vtheme = Settings::resolveVisualTheme(m_themeMode);
        bool isDark = Settings::resolveIsDarkTheme(m_themeMode);
        m_startupEnabled = Settings::isStartupEnabled();
        m_popup.setState(viewData, annual, wdata, vtheme, m_startupEnabled, m_showHijri);
        m_tray.update(todayData.info.jalali.day, isDark, buildTooltip(todayData));
    }

    void onCalendarDayNavigate(int dayDelta) {
        if (dayDelta == 0) {
            m_calendarDayOffset = 0;
        } else {
            m_calendarDayOffset += dayDelta;
        }
        refreshUiState();
    }

    void onToggleThemeClicked() {
        VisualTheme cur = Settings::resolveVisualTheme(m_themeMode);
        if (cur == VisualTheme::Light) {
            m_themeMode = ThemeMode::Dark;
        } else if (cur == VisualTheme::Dark) {
            m_themeMode = ThemeMode::LiquidGlass;
        } else {
            m_themeMode = ThemeMode::Light;
        }
        Settings::saveThemeMode(m_themeMode);
        refreshUiState();
    }

    void setThemeMode(ThemeMode mode) {
        m_themeMode = mode;
        Settings::saveThemeMode(m_themeMode);
        refreshUiState();
    }

    void setCityIndex(int index) {
        m_cityIndex = Weather::clampCityIndex(index);
        Settings::saveCityIndex(m_cityIndex);
        m_weather.setCity(m_cityIndex);
        refreshUiState();
    }

    void onSelectCityClicked(POINT screenPt) {
        m_menuOpen = true;
        int picked = m_tray.showCityMenuAt(screenPt, m_cityIndex);
        m_menuOpen = false;
        m_leaveStartTick = 0;
        if (picked >= 0) {
            setCityIndex(picked);
        }
    }

    void onToggleHijriClicked() {
        m_showHijri = !m_showHijri;
        Settings::saveShowHijri(m_showHijri);
        refreshUiState();
    }

    void onToggleStartupClicked() {
        bool target = !Settings::isStartupEnabled();
        if (Settings::setStartupEnabled(target)) {
            m_startupEnabled = target;
            refreshUiState();
        }
    }

    void onRefreshClicked() {
        m_timeIr.requestSync(true);
        m_timeIr.requestAnnualSync(true);
        m_weather.requestSync(true);
        refreshUiState();
    }

    void onPollHover() {
        if (m_menuOpen) return;

        POINT pt{};
        if (!GetCursorPos(&pt)) return;
        ULONGLONG now = GetTickCount64();

        if (m_popup.isVisible() && (GetAsyncKeyState(VK_ESCAPE) & 0x8000)) {
            m_pinnedByClick = false;
            m_popup.hideAnimated();
            return;
        }

        if (m_pinnedByClick && m_popup.isVisible()) {
            bool leftDown = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
            bool rightDown = (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;
            if ((leftDown || rightDown) && !m_popup.isCursorInside(pt) && (now - m_pinTick > 350)) {
                m_pinnedByClick = false;
                m_popup.hideAnimated();
                return;
            }
            if (m_popup.isCursorInside(pt)) {
                m_pinnedByClick = false;
            }
            return;
        }

        RECT clockRc{};
        HWND tbHwnd = nullptr;
        bool overClock = m_detector.isCursorOverClock(pt, clockRc, tbHwnd);
        bool overPopup = m_popup.isCursorInside(pt);

        if (overClock && m_popup.isVisible() && (GetAsyncKeyState(VK_LBUTTON) & 0x8000)) {
            m_hoveringClock = false;
            m_suppressUntilLeave = true;
            m_popup.hideImmediate();
            return;
        }

        if (!overClock) {
            m_suppressUntilLeave = false;
        }

        if (overClock && !m_suppressUntilLeave) {
            m_leaveStartTick = 0;
            if (!m_popup.isVisible()) {
                if (!m_hoveringClock) {
                    m_hoveringClock = true;
                    m_hoverStartTick = now;
                    m_pendingClockRect = clockRc;
                    m_pendingTaskbarHwnd = tbHwnd;
                } else {
                    m_pendingClockRect = clockRc;
                    m_pendingTaskbarHwnd = tbHwnd;
                    if (now - m_hoverStartTick >= kHoverShowDelayMs) {
                        m_calendarDayOffset = 0;
                        DayViewData data = m_timeIr.getDateData(0);
                        AnnualHolidaysData annual = m_timeIr.getAnnualHolidays();
                        WeatherViewData wdata = m_weather.getWeatherData();
                        VisualTheme vtheme = Settings::resolveVisualTheme(m_themeMode);
                        m_startupEnabled = Settings::isStartupEnabled();
                        m_popup.setState(data, annual, wdata, vtheme, m_startupEnabled, m_showHijri);
                        m_popup.showAnchoredTo(m_pendingClockRect, m_pendingTaskbarHwnd);
                    }
                }
            }
        } else if (overPopup) {
            m_leaveStartTick = 0;
            m_hoveringClock = false;
        } else {
            m_hoveringClock = false;
            if (m_popup.isVisible()) {
                if (m_leaveStartTick == 0) {
                    m_leaveStartTick = now;
                } else if (now - m_leaveStartTick >= kHoverHideDelayMs) {
                    m_popup.hideAnimated();
                    m_leaveStartTick = 0;
                }
            }
        }
    }

    void onDayCheck() {
        TodayCalendarInfo nowInfo = Calendar::getLocalToday();
        if (nowInfo.jalali.day != m_lastDay.day ||
            nowInfo.jalali.month != m_lastDay.month ||
            nowInfo.jalali.year != m_lastDay.year) {
            m_lastDay = nowInfo.jalali;
            m_calendarDayOffset = 0;
            m_timeIr.requestSync(true);
            m_timeIr.requestAnnualSync(false);
            m_weather.requestSync(true);
            refreshUiState();
        }
    }

    void openPopupFromTray(PopupTab tab, bool toggleIfSame) {
        if (toggleIfSame && m_popup.isVisible() && m_popup.activeTab() == tab) {
            m_pinnedByClick = false;
            m_popup.hideAnimated();
            return;
        }
        RECT rc{};
        HWND tb = nullptr;
        if (m_detector.getPrimaryClockRect(rc, tb)) {
            if (!m_popup.isVisible()) {
                m_calendarDayOffset = 0;
            }
            m_popup.setActiveTab(tab);
            if (tab == PopupTab::Weather) {
                m_weather.requestSync(false);
            } else if (tab == PopupTab::Holidays) {
                m_timeIr.requestAnnualSync(false);
            }
            DayViewData data = m_timeIr.getDateData(m_calendarDayOffset);
            AnnualHolidaysData annual = m_timeIr.getAnnualHolidays();
            WeatherViewData wdata = m_weather.getWeatherData();
            VisualTheme vtheme = Settings::resolveVisualTheme(m_themeMode);
            m_startupEnabled = Settings::isStartupEnabled();
            m_popup.setState(data, annual, wdata, vtheme, m_startupEnabled, m_showHijri);
            m_popup.showAnchoredTo(rc, tb);
            m_pinnedByClick = true;
            m_pinTick = GetTickCount64();
        }
    }

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        TorobTimeApp* self = nullptr;
        if (msg == WM_NCCREATE) {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
            self = static_cast<TorobTimeApp*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
            self->m_hwnd = hwnd;
        } else {
            self = reinterpret_cast<TorobTimeApp*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        }
        if (self) {
            return self->handleMessage(msg, wParam, lParam);
        }
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    LRESULT handleMessage(UINT msg, WPARAM wParam, LPARAM lParam) {
        if (msg == m_taskbarCreatedMsg && m_taskbarCreatedMsg != 0) {
            DayViewData data = m_timeIr.getTodayData();
            bool isDark = Settings::resolveIsDarkTheme(m_themeMode);
            m_tray.create(m_hwnd, data.info.jalali.day, isDark, buildTooltip(data));
            return 0;
        }

        switch (msg) {
            case WM_TIMER:
                if (wParam == kTimerPoll) {
                    onPollHover();
                    return 0;
                }
                if (wParam == kTimerDayCheck) {
                    onDayCheck();
                    return 0;
                }
                if (wParam == kTimerWeatherCheck) {
                    m_weather.requestSync(false);
                    return 0;
                }
                break;

            case WM_APP_DATA_UPDATED:
            case WM_APP_WEATHER_UPDATED:
                refreshUiState();
                return 0;

            case WM_SETTINGCHANGE:
                refreshUiState();
                return 0;

            case WM_APP_TRAY_ICON: {
                UINT ev = LOWORD(lParam);
                if (ev == WM_RBUTTONUP || ev == WM_CONTEXTMENU) {
                    m_menuOpen = true;
                    m_tray.showContextMenu(m_themeMode, Settings::isStartupEnabled(), m_showHijri, m_cityIndex);
                    m_menuOpen = false;
                } else if (ev == WM_LBUTTONUP || ev == NIN_SELECT) {
                    openPopupFromTray(m_popup.activeTab(), true);
                }
                return 0;
            }

            case WM_COMMAND: {
                UINT cmd = LOWORD(wParam);
                const auto& cities = Weather::getCities();
                if (cmd >= IDM_CITY_BASE && cmd < IDM_CITY_BASE + cities.size()) {
                    setCityIndex(static_cast<int>(cmd - IDM_CITY_BASE));
                    return 0;
                }
                switch (cmd) {
                    case IDM_SHOW_POPUP:    openPopupFromTray(PopupTab::Calendar, false); break;
                    case IDM_SHOW_HOLIDAYS: openPopupFromTray(PopupTab::Holidays, false); break;
                    case IDM_SHOW_WEATHER:  openPopupFromTray(PopupTab::Weather, false); break;
                    case IDM_THEME_SYSTEM:  setThemeMode(ThemeMode::System); break;
                    case IDM_THEME_LIGHT:   setThemeMode(ThemeMode::Light); break;
                    case IDM_THEME_DARK:    setThemeMode(ThemeMode::Dark); break;
                    case IDM_THEME_GLASS:   setThemeMode(ThemeMode::LiquidGlass); break;
                    case IDM_SHOW_HIJRI:    onToggleHijriClicked(); break;
                    case IDM_STARTUP:      onToggleStartupClicked(); break;
                    case IDM_REFRESH:      onRefreshClicked(); break;
                    case IDM_EXIT:         PostQuitMessage(0); break;
                }
                return 0;
            }

            case WM_DESTROY:
                PostQuitMessage(0);
                return 0;
        }
        return DefWindowProcW(m_hwnd, msg, wParam, lParam);
    }

    HINSTANCE m_hInst = nullptr;
    HWND m_hwnd = nullptr;
    UINT m_taskbarCreatedMsg = 0;

    ThemeMode m_themeMode = ThemeMode::System;
    bool m_startupEnabled = false;
    bool m_showHijri = false;
    int m_cityIndex = 0;
    int m_calendarDayOffset = 0;
    YMD m_lastDay{};

    TaskbarClockDetector m_detector;
    TimeIrService m_timeIr;
    WeatherService m_weather;
    PopupWindow m_popup;
    TrayIcon m_tray;

    bool m_menuOpen = false;
    bool m_hoveringClock = false;
    bool m_suppressUntilLeave = false;
    ULONGLONG m_hoverStartTick = 0;
    ULONGLONG m_leaveStartTick = 0;
    RECT m_pendingClockRect{};
    HWND m_pendingTaskbarHwnd = nullptr;

    bool m_pinnedByClick = false;
    ULONGLONG m_pinTick = 0;
};

// Optional CLI preview generator:
// TorobTime.exe --preview <cal_light.png> <hol_khordad_light.png> <hol_farv_dark.png> <hol_azar_light.png> [time_ir.html] [event_year.html] [weather.json]
int runPreviewMode(int argc, LPWSTR* argv) {
    if (argc < 6) return 1;
    std::wstring p1 = argv[2];
    std::wstring p2 = argv[3];
    std::wstring p3 = argv[4];
    std::wstring p4 = argv[5];

    MonthSnapshot snap;
    bool hasSnap = false;
    if (argc >= 7) {
        std::ifstream f(argv[6], std::ios::binary);
        if (f.is_open()) {
            std::stringstream ss;
            ss << f.rdbuf();
            hasSnap = TimeIrService::parseTimeIrHtml(ss.str(), snap);
        }
    }

    AnnualHolidaysData annual;
    if (argc >= 8) {
        std::ifstream af(argv[7], std::ios::binary);
        if (af.is_open()) {
            std::stringstream ass;
            ass << af.rdbuf();
            TimeIrService::parseAnnualEventYearHtml(ass.str(), annual);
        }
    }

    WeatherViewData wdata;
    wdata.cityIndex = 0;
    wdata.cityNameFa = L"تهران";
    if (argc >= 9) {
        std::ifstream wf(argv[8], std::ios::binary);
        if (wf.is_open()) {
            std::stringstream wss;
            wss << wf.rdbuf();
            WeatherService::parseOpenMeteoJson(wss.str(), wdata);
            wdata.cityIndex = 0;
            wdata.cityNameFa = L"تهران";
            wdata.syncState = SyncState::Synced;
        }
    }

    DayViewData today;
    today.dayOffset = 0;
    today.info = Calendar::getLocalDateWithOffset(0, hasSnap ? snap.hijriOffset : 0);
    today.syncState = SyncState::Synced;
    if (hasSnap) {
        today.hasSyncedDataForToday = true;
        for (const auto& ev : snap.events) {
            if (ev.jalaliDay == today.info.jalali.day) today.events.push_back(ev);
        }
    }

    PopupWindow popup;
    popup.setActiveTab(PopupTab::Calendar);
    popup.setState(today, annual, wdata, VisualTheme::LiquidGlass, true, false);
    bool ok1 = popup.renderGlassPreviewToPng(p1, true, 2.0f);  // Calendar Dark Liquid Glass

    popup.setState(today, annual, wdata, VisualTheme::LiquidGlass, false, false);
    bool ok2 = popup.renderGlassPreviewToPng(p2, false, 2.0f); // Calendar Light Liquid Glass

    popup.setActiveTab(PopupTab::Weather);
    popup.setState(today, annual, wdata, VisualTheme::LiquidGlass, true, false);
    bool ok3 = popup.renderGlassPreviewToPng(p3, true, 2.0f);  // Weather Dark Liquid Glass

    popup.setActiveTab(PopupTab::Holidays);
    popup.setSelectedHolidayMonth(3);
    popup.setState(today, annual, wdata, VisualTheme::LiquidGlass, false, false);
    bool ok4 = popup.renderGlassPreviewToPng(p4, false, 2.0f); // Holidays Light Liquid Glass

    return (ok1 && ok2 && ok3 && ok4) ? 0 : 2;
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, LPWSTR, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv && argc >= 2 && wcscmp(argv[1], L"--preview") == 0) {
        int code = runPreviewMode(argc, argv);
        LocalFree(argv);
        CoUninitialize();
        return code;
    }
    if (argv) LocalFree(argv);

    HANDLE hMutex = CreateMutexW(nullptr, TRUE, L"Local\\TorobTime_SingleInstance_Mutex");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        if (hMutex) CloseHandle(hMutex);
        CoUninitialize();
        return 0;
    }

    TorobTimeApp app;
    int exitCode = 0;
    if (app.init(hInst)) {
        exitCode = app.run();
        app.shutdown();
    }

    if (hMutex) {
        ReleaseMutex(hMutex);
        CloseHandle(hMutex);
    }
    CoUninitialize();
    return exitCode;
}
