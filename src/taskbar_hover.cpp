#include "taskbar_hover.h"
#include <vector>
#include <string>
#include <algorithm>
#include <cwctype>

#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "oleaut32.lib")

namespace {

bool isDigitChar(wchar_t c) {
    return (c >= L'0' && c <= L'9') || (c >= 0x06F0 && c <= 0x06F9) || (c >= 0x0660 && c <= 0x0669);
}

bool containsTimeOrDatePattern(const wchar_t* s) {
    if (!s) return false;
    std::wstring str(s);
    for (size_t i = 1; i + 1 < str.size(); ++i) {
        if ((str[i] == L':' || str[i] == L'/') && isDigitChar(str[i - 1]) && isDigitChar(str[i + 1])) {
            return true;
        }
    }
    return false;
}

bool eqInsensitive(const wchar_t* a, const wchar_t* b) {
    if (!a || !b) return false;
    return _wcsicmp(a, b) == 0;
}

bool containsInsensitive(const wchar_t* haystack, const wchar_t* needle) {
    if (!haystack || !needle) return false;
    std::wstring h(haystack), n(needle);
    for (auto& c : h) c = towlower(c);
    for (auto& c : n) c = towlower(c);
    return h.find(n) != std::wstring::npos;
}

void collectTaskbarWindows(std::vector<HWND>& out) {
    if (HWND hMain = FindWindowW(L"Shell_TrayWnd", nullptr)) {
        out.push_back(hMain);
    }
    HWND hSec = nullptr;
    while ((hSec = FindWindowExW(nullptr, hSec, L"Shell_SecondaryTrayWnd", nullptr)) != nullptr) {
        out.push_back(hSec);
    }
}

bool isValidClockRect(const RECT& r, const RECT& tbRect) {
    int w = r.right - r.left;
    int h = r.bottom - r.top;
    if (w < 24 || w > 340 || h < 12 || h > 160) return false;
    // Must overlap the taskbar
    RECT inter{};
    return IntersectRect(&inter, &r, &tbRect) != FALSE;
}

} // namespace

TaskbarClockDetector::TaskbarClockDetector() = default;

TaskbarClockDetector::~TaskbarClockDetector() {
    if (m_walker) {
        m_walker->Release();
        m_walker = nullptr;
    }
    if (m_uia) {
        m_uia->Release();
        m_uia = nullptr;
    }
}

bool TaskbarClockDetector::initialize() {
    HRESULT hr = CoCreateInstance(
        CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER,
        IID_IUIAutomation, reinterpret_cast<void**>(&m_uia)
    );
    if (SUCCEEDED(hr) && m_uia) {
        m_uia->get_ControlViewWalker(&m_walker);
    }
    return true;
}

bool TaskbarClockDetector::isPointOnTaskbarTopmost(POINT pt, HWND hTaskbar) {
    HWND hAtPt = WindowFromPoint(pt);
    if (!hAtPt) return false;
    HWND hRoot = GetAncestor(hAtPt, GA_ROOT);
    if (hRoot == hTaskbar) return true;

    // On Windows 11, XAML input site or tooltip could be owned by explorer/taskbar
    DWORD pidPt = 0, pidTb = 0;
    GetWindowThreadProcessId(hAtPt, &pidPt);
    GetWindowThreadProcessId(hTaskbar, &pidTb);
    if (pidPt != pidTb) return false;

    wchar_t cls[128]{};
    GetClassNameW(hRoot, cls, 128);
    if (eqInsensitive(cls, L"Shell_TrayWnd") || eqInsensitive(cls, L"Shell_SecondaryTrayWnd")) {
        return true;
    }
    return false;
}

bool TaskbarClockDetector::findWin32ClockRect(HWND hTaskbar, RECT& outRect) {
    RECT tbRect{};
    if (!GetWindowRect(hTaskbar, &tbRect)) return false;

    // Windows 10 & classic primary taskbar
    HWND hTrayNotify = FindWindowExW(hTaskbar, nullptr, L"TrayNotifyWnd", nullptr);
    if (hTrayNotify) {
        HWND hClock = FindWindowExW(hTrayNotify, nullptr, L"TrayClockWClass", nullptr);
        if (hClock && IsWindowVisible(hClock)) {
            RECT r{};
            if (GetWindowRect(hClock, &r) && isValidClockRect(r, tbRect)) {
                outRect = r;
                return true;
            }
        }
    }

    // Secondary taskbar clock class
    HWND hSecClock = FindWindowExW(hTaskbar, nullptr, L"ClockButton", nullptr);
    if (hSecClock && IsWindowVisible(hSecClock)) {
        RECT r{};
        if (GetWindowRect(hSecClock, &r) && isValidClockRect(r, tbRect)) {
            outRect = r;
            return true;
        }
    }
    return false;
}

bool TaskbarClockDetector::looksLikeClockElement(const wchar_t* autoId, const wchar_t* clsName, const wchar_t* name) {
    if (autoId && autoId[0]) {
        if (eqInsensitive(autoId, L"NotificationCenterButton") ||
            eqInsensitive(autoId, L"ClockButton") ||
            eqInsensitive(autoId, L"SystemClock") ||
            eqInsensitive(autoId, L"TimeInnerTextBlock") ||
            eqInsensitive(autoId, L"DateInnerTextBlock") ||
            containsInsensitive(autoId, L"ClockButton") ||
            containsInsensitive(autoId, L"DateTimeIcon")) {
            return true;
        }
    }
    if (clsName && clsName[0]) {
        if (eqInsensitive(clsName, L"TrayClockWClass") ||
            eqInsensitive(clsName, L"ClockButton") ||
            containsInsensitive(clsName, L"DateTimeIconContent") ||
            containsInsensitive(clsName, L"Clock")) {
            return true;
        }
        // OmniButton is shared between ControlCenter (wifi/vol) and NotificationCenter (clock/date).
        // Distinguish clock OmniButton by checking name for time/date pattern or "System Clock".
        if (containsInsensitive(clsName, L"OmniButton") || eqInsensitive(clsName, L"SystemTray.NormalButton")) {
            if (containsTimeOrDatePattern(name) ||
                containsInsensitive(name, L"clock") ||
                containsInsensitive(name, L"ساعت")) {
                return true;
            }
        }
    }
    if (name && containsTimeOrDatePattern(name)) {
        // Only match time/date text if it's a button/textblock in system tray (not a random browser tab title)
        if (!clsName || clsName[0] == 0 ||
            containsInsensitive(clsName, L"TextBlock") ||
            containsInsensitive(clsName, L"SystemTray") ||
            containsInsensitive(clsName, L"Clock") ||
            containsInsensitive(clsName, L"Button")) {
            return true;
        }
    }
    return false;
}

bool TaskbarClockDetector::checkUiaClockAtPoint(POINT pt, HWND hTaskbar, RECT& outRect) {
    if (!m_uia || !m_walker) return false;

    RECT tbRect{};
    if (!GetWindowRect(hTaskbar, &tbRect)) return false;

    IUIAutomationElement* elem = nullptr;
    HRESULT hr = m_uia->ElementFromPoint(pt, &elem);
    if (FAILED(hr) || !elem) return false;

    bool matched = false;
    RECT bestRect{};
    bool hasBestRect = false;

    IUIAutomationElement* cur = elem; // takes ownership
    for (int depth = 0; depth < 6 && cur; ++depth) {
        BSTR bAutoId = nullptr;
        BSTR bCls = nullptr;
        BSTR bName = nullptr;
        RECT r{};

        cur->get_CurrentAutomationId(&bAutoId);
        cur->get_CurrentClassName(&bCls);
        cur->get_CurrentName(&bName);
        cur->get_CurrentBoundingRectangle(&r);

        // Stop if we hit the taskbar root itself
        bool isRoot = (bCls && (eqInsensitive(bCls, L"Shell_TrayWnd") || eqInsensitive(bCls, L"Shell_SecondaryTrayWnd")));
        if (isRoot) {
            if (bAutoId) SysFreeString(bAutoId);
            if (bCls) SysFreeString(bCls);
            if (bName) SysFreeString(bName);
            break;
        }

        // Reject ControlCenter (Wi-Fi/Volume/Battery) or Taskbar App icons explicitly
        bool isExcluded = (bAutoId && (
            eqInsensitive(bAutoId, L"ControlCenterButton") ||
            eqInsensitive(bAutoId, L"ShowDesktopButton") ||
            containsInsensitive(bAutoId, L"Appid:")
        ));
        if (isExcluded) {
            if (bAutoId) SysFreeString(bAutoId);
            if (bCls) SysFreeString(bCls);
            if (bName) SysFreeString(bName);
            matched = false;
            break;
        }

        if (looksLikeClockElement(bAutoId, bCls, bName)) {
            matched = true;
            if (isValidClockRect(r, tbRect)) {
                bestRect = r;
                hasBestRect = true;
            }
            // Prefer the outer button rect (NotificationCenterButton / ClockButton) over tiny inner TextBlock
            if (bAutoId && (eqInsensitive(bAutoId, L"NotificationCenterButton") || eqInsensitive(bAutoId, L"ClockButton"))) {
                if (bAutoId) SysFreeString(bAutoId);
                if (bCls) SysFreeString(bCls);
                if (bName) SysFreeString(bName);
                break;
            }
        } else if (matched && bCls && (containsInsensitive(bCls, L"OmniButton") || containsInsensitive(bCls, L"DateTimeIconContent"))) {
            if (isValidClockRect(r, tbRect)) {
                bestRect = r;
                hasBestRect = true;
            }
            if (bAutoId) SysFreeString(bAutoId);
            if (bCls) SysFreeString(bCls);
            if (bName) SysFreeString(bName);
            break;
        }

        if (bAutoId) SysFreeString(bAutoId);
        if (bCls) SysFreeString(bCls);
        if (bName) SysFreeString(bName);

        IUIAutomationElement* parent = nullptr;
        hr = m_walker->GetParentElement(cur, &parent);
        cur->Release();
        cur = (SUCCEEDED(hr) && parent) ? parent : nullptr;
    }

    if (cur) cur->Release();

    if (matched && hasBestRect) {
        outRect = bestRect;
        return true;
    }
    return false;
}

bool TaskbarClockDetector::findPrimaryClockViaUia(HWND hTaskbar, RECT& outRect) {
    if (!m_uia) return false;

    RECT tbRect{};
    if (!GetWindowRect(hTaskbar, &tbRect)) return false;

    IUIAutomationElement* tbElem = nullptr;
    if (FAILED(m_uia->ElementFromHandle(hTaskbar, &tbElem)) || !tbElem) {
        return false;
    }

    // Try finding NotificationCenterButton or ClockButton directly via UIA property condition
    const wchar_t* ids[] = { L"NotificationCenterButton", L"ClockButton", L"SystemClock" };
    bool found = false;

    for (const wchar_t* targetId : ids) {
        VARIANT v;
        VariantInit(&v);
        v.vt = VT_BSTR;
        v.bstrVal = SysAllocString(targetId);

        IUIAutomationCondition* cond = nullptr;
        if (SUCCEEDED(m_uia->CreatePropertyCondition(UIA_AutomationIdPropertyId, v, &cond)) && cond) {
            IUIAutomationElement* el = nullptr;
            if (SUCCEEDED(tbElem->FindFirst(TreeScope_Descendants, cond, &el)) && el) {
                RECT r{};
                if (SUCCEEDED(el->get_CurrentBoundingRectangle(&r)) && isValidClockRect(r, tbRect)) {
                    outRect = r;
                    found = true;
                }
                el->Release();
            }
            cond->Release();
        }
        VariantClear(&v);
        if (found) break;
    }

    tbElem->Release();
    return found;
}

bool TaskbarClockDetector::isCursorOverClock(POINT pt, RECT& outClockRect, HWND& outTaskbarHwnd) {
    std::vector<HWND> taskbars;
    collectTaskbarWindows(taskbars);

    HWND hHitTaskbar = nullptr;
    RECT tbRect{};
    for (HWND hTb : taskbars) {
        if (!IsWindowVisible(hTb)) continue;
        RECT r{};
        if (GetWindowRect(hTb, &r) && PtInRect(&r, pt)) {
            hHitTaskbar = hTb;
            tbRect = r;
            break;
        }
    }

    if (!hHitTaskbar) {
        return false;
    }

    if (!isPointOnTaskbarTopmost(pt, hHitTaskbar)) {
        return false;
    }

    // Fast path: cached clock rect
    ULONGLONG now = GetTickCount64();
    if (m_cachedTaskbar == hHitTaskbar && (now - m_cacheTick) < 2500 && PtInRect(&m_cachedClockRect, pt)) {
        outClockRect = m_cachedClockRect;
        outTaskbarHwnd = hHitTaskbar;
        return true;
    }

    // Strategy 1: Classic Win32 TrayClockWClass / ClockButton
    RECT clockRc{};
    if (findWin32ClockRect(hHitTaskbar, clockRc)) {
        if (PtInRect(&clockRc, pt)) {
            m_cachedTaskbar = hHitTaskbar;
            m_cachedClockRect = clockRc;
            m_cacheTick = now;
            outClockRect = clockRc;
            outTaskbarHwnd = hHitTaskbar;
            return true;
        }
    }

    // Strategy 2: Windows 11 XAML Taskbar UIAutomation
    if (checkUiaClockAtPoint(pt, hHitTaskbar, clockRc)) {
        m_cachedTaskbar = hHitTaskbar;
        m_cachedClockRect = clockRc;
        m_cacheTick = now;
        outClockRect = clockRc;
        outTaskbarHwnd = hHitTaskbar;
        return true;
    }

    // Strategy 3: Fallback if UIA failed to initialize (check tray edge)
    if (!m_uia) {
        HWND hNotify = FindWindowExW(hHitTaskbar, nullptr, L"TrayNotifyWnd", nullptr);
        if (hNotify) {
            RECT nr{};
            if (GetWindowRect(hNotify, &nr)) {
                bool isRtl = (GetWindowLongPtrW(hHitTaskbar, GWL_EXSTYLE) & WS_EX_LAYOUTRTL) != 0;
                RECT guess = nr;
                if (isRtl) {
                    guess.left = nr.left + 8;
                    guess.right = std::min(nr.right, guess.left + 110);
                } else {
                    guess.right = nr.right - 8;
                    guess.left = std::max(nr.left, guess.right - 110);
                }
                if (PtInRect(&guess, pt)) {
                    outClockRect = guess;
                    outTaskbarHwnd = hHitTaskbar;
                    return true;
                }
            }
        }
    }

    return false;
}

bool TaskbarClockDetector::getPrimaryClockRect(RECT& outClockRect, HWND& outTaskbarHwnd) {
    HWND hMain = FindWindowW(L"Shell_TrayWnd", nullptr);
    if (!hMain) return false;
    outTaskbarHwnd = hMain;

    if (findWin32ClockRect(hMain, outClockRect)) return true;
    if (findPrimaryClockViaUia(hMain, outClockRect)) return true;

    RECT tbRect{};
    if (GetWindowRect(hMain, &tbRect)) {
        bool isRtl = (GetWindowLongPtrW(hMain, GWL_EXSTYLE) & WS_EX_LAYOUTRTL) != 0;
        outClockRect = tbRect;
        if (isRtl) {
            outClockRect.left = tbRect.left + 12;
            outClockRect.right = std::min(tbRect.right, outClockRect.left + 110);
        } else {
            outClockRect.right = tbRect.right - 12;
            outClockRect.left = std::max(tbRect.left, outClockRect.right - 110);
        }
        return true;
    }
    return false;
}
