#include "calendar.h"
#include "time_ir.h"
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

        m_detector.initialize();
        if (!m_popup.create(m_hInst)) return false;

        m_popup.setCallbacks(
            [this]() { onToggleThemeClicked(); },
            [this]() { onToggleStartupClicked(); },
            [this]() { onRefreshClicked(); }
        );

        m_timeIr.initialize(m_hwnd);

        DayViewData data = m_timeIr.getTodayData();
        m_lastDay = data.info.jalali;
        bool isDark = Settings::resolveIsDarkTheme(m_themeMode);
        m_popup.setState(data, isDark, m_startupEnabled);
        m_tray.create(m_hwnd, data.info.jalali.day, isDark, buildTooltip(data));

        SetTimer(m_hwnd, kTimerPoll, 50, nullptr);
        SetTimer(m_hwnd, kTimerDayCheck, 60000, nullptr);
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
        DayViewData data = m_timeIr.getTodayData();
        bool isDark = Settings::resolveIsDarkTheme(m_themeMode);
        m_startupEnabled = Settings::isStartupEnabled();
        m_popup.setState(data, isDark, m_startupEnabled);
        m_tray.update(data.info.jalali.day, isDark, buildTooltip(data));
    }

    void onToggleThemeClicked() {
        bool currentlyDark = Settings::resolveIsDarkTheme(m_themeMode);
        m_themeMode = currentlyDark ? ThemeMode::Light : ThemeMode::Dark;
        Settings::saveThemeMode(m_themeMode);
        refreshUiState();
    }

    void setThemeMode(ThemeMode mode) {
        m_themeMode = mode;
        Settings::saveThemeMode(m_themeMode);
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
        refreshUiState();
    }

    void onPollHover() {
        POINT pt{};
        if (!GetCursorPos(&pt)) return;
        ULONGLONG now = GetTickCount64();

        // Hide immediately if user presses Escape
        if (m_popup.isVisible() && (GetAsyncKeyState(VK_ESCAPE) & 0x8000)) {
            m_pinnedByClick = false;
            m_popup.hideAnimated();
            return;
        }

        // If pinned via tray click, hide if user clicks anywhere outside popup
        if (m_pinnedByClick && m_popup.isVisible()) {
            bool leftDown = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
            bool rightDown = (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;
            if ((leftDown || rightDown) && !m_popup.isCursorInside(pt) && (now - m_pinTick > 350)) {
                m_pinnedByClick = false;
                m_popup.hideAnimated();
                return;
            }
            if (m_popup.isCursorInside(pt)) {
                // Once cursor enters popup, release pin so leaving popup dismisses naturally
                m_pinnedByClick = false;
            }
            return;
        }

        RECT clockRc{};
        HWND tbHwnd = nullptr;
        bool overClock = m_detector.isCursorOverClock(pt, clockRc, tbHwnd);
        bool overPopup = m_popup.isCursorInside(pt);

        // If user clicks the Windows clock to open Windows' own calendar/notifications, hide ours cleanly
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
                        DayViewData data = m_timeIr.getTodayData();
                        bool isDark = Settings::resolveIsDarkTheme(m_themeMode);
                        m_startupEnabled = Settings::isStartupEnabled();
                        m_popup.setState(data, isDark, m_startupEnabled);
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
            m_timeIr.requestSync(true);
            refreshUiState();
        }
    }

    void togglePopupFromTray() {
        if (m_popup.isVisible()) {
            m_pinnedByClick = false;
            m_popup.hideAnimated();
            return;
        }
        RECT rc{};
        HWND tb = nullptr;
        if (m_detector.getPrimaryClockRect(rc, tb)) {
            DayViewData data = m_timeIr.getTodayData();
            bool isDark = Settings::resolveIsDarkTheme(m_themeMode);
            m_startupEnabled = Settings::isStartupEnabled();
            m_popup.setState(data, isDark, m_startupEnabled);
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
                break;

            case WM_APP_DATA_UPDATED:
                refreshUiState();
                return 0;

            case WM_SETTINGCHANGE:
                refreshUiState();
                return 0;

            case WM_APP_TRAY_ICON: {
                UINT ev = LOWORD(lParam);
                if (ev == WM_RBUTTONUP || ev == WM_CONTEXTMENU) {
                    m_tray.showContextMenu(m_themeMode, Settings::isStartupEnabled());
                } else if (ev == WM_LBUTTONUP || ev == NIN_SELECT) {
                    togglePopupFromTray();
                }
                return 0;
            }

            case WM_COMMAND:
                switch (LOWORD(wParam)) {
                    case IDM_SHOW_POPUP:   togglePopupFromTray(); break;
                    case IDM_THEME_SYSTEM: setThemeMode(ThemeMode::System); break;
                    case IDM_THEME_LIGHT:  setThemeMode(ThemeMode::Light); break;
                    case IDM_THEME_DARK:   setThemeMode(ThemeMode::Dark); break;
                    case IDM_STARTUP:      onToggleStartupClicked(); break;
                    case IDM_REFRESH:      onRefreshClicked(); break;
                    case IDM_EXIT:         PostQuitMessage(0); break;
                }
                return 0;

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
    YMD m_lastDay{};

    TaskbarClockDetector m_detector;
    TimeIrService m_timeIr;
    PopupWindow m_popup;
    TrayIcon m_tray;

    bool m_hoveringClock = false;
    bool m_suppressUntilLeave = false;
    ULONGLONG m_hoverStartTick = 0;
    ULONGLONG m_leaveStartTick = 0;
    RECT m_pendingClockRect{};
    HWND m_pendingTaskbarHwnd = nullptr;

    bool m_pinnedByClick = false;
    ULONGLONG m_pinTick = 0;
};

// Optional CLI preview generator: TorobTime.exe --preview <light.png> <dark.png> [time_ir.html]
int runPreviewMode(int argc, LPWSTR* argv) {
    if (argc < 4) return 1;
    std::wstring lightOut = argv[2];
    std::wstring darkOut = argv[3];

    DayViewData data;
    data.info = Calendar::getLocalToday();
    data.syncState = SyncState::Synced;
    data.hasSyncedDataForToday = true;

    if (argc >= 5) {
        std::ifstream f(argv[4], std::ios::binary);
        if (f.is_open()) {
            std::stringstream ss;
            ss << f.rdbuf();
            MonthSnapshot snap;
            if (TimeIrService::parseTimeIrHtml(ss.str(), snap)) {
                for (const auto& dm : snap.days) {
                    if (dm.jalaliDay == data.info.jalali.day) {
                        if (dm.hasHijri) data.info.hijri = dm.hijri;
                        data.info.isHoliday = dm.isHoliday;
                        break;
                    }
                }
                for (const auto& ev : snap.events) {
                    if (ev.jalaliYear == data.info.jalali.year &&
                        ev.jalaliMonth == data.info.jalali.month &&
                        ev.jalaliDay == data.info.jalali.day) {
                        data.events.push_back(ev);
                    }
                }
            }
        }
    }

    if (data.events.empty()) {
        data.events.push_back({ data.info.jalali.year, data.info.jalali.month, data.info.jalali.day,
                                L"جشن آذرگان، آذر روز", false });
        data.events.push_back({ data.info.jalali.year, data.info.jalali.month, data.info.jalali.day,
                                L"ولادت حضرت فاطمه زهرا (س) و روز مادر", false });
    }

    PopupWindow popup;
    popup.setState(data, false, false);
    bool ok1 = popup.renderToPng(lightOut, 2.0f);
    popup.setState(data, true, true);
    bool ok2 = popup.renderToPng(darkOut, 2.0f);
    return (ok1 && ok2) ? 0 : 2;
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

    // Ensure single running instance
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
