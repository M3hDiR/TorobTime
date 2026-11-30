#pragma once
#include <windows.h>
#include <uiautomation.h>

class TaskbarClockDetector {
public:
    TaskbarClockDetector();
    ~TaskbarClockDetector();

    bool initialize();

    // Returns true if cursor pt is hovering over a Windows 10/11 taskbar clock/date widget.
    // Outputs the screen-coordinate bounding rectangle of the clock widget and its taskbar HWND.
    bool isCursorOverClock(POINT pt, RECT& outClockRect, HWND& outTaskbarHwnd);

    // Finds the primary taskbar clock rect (used when user clicks the tray icon to open popup).
    bool getPrimaryClockRect(RECT& outClockRect, HWND& outTaskbarHwnd);

private:
    bool findWin32ClockRect(HWND hTaskbar, RECT& outRect);
    bool checkUiaClockAtPoint(POINT pt, HWND hTaskbar, RECT& outRect);
    bool findPrimaryClockViaUia(HWND hTaskbar, RECT& outRect);
    static bool looksLikeClockElement(const wchar_t* autoId, const wchar_t* clsName, const wchar_t* name);
    static bool isPointOnTaskbarTopmost(POINT pt, HWND hTaskbar);

    IUIAutomation* m_uia = nullptr;
    IUIAutomationTreeWalker* m_walker = nullptr;

    HWND m_cachedTaskbar = nullptr;
    RECT m_cachedClockRect{};
    ULONGLONG m_cacheTick = 0;
};
