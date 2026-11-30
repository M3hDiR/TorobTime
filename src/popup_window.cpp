#include "popup_window.h"
#include "calendar.h"
#include <wincodec.h>
#include <shellscalingapi.h>
#include <windowsx.h>
#include <algorithm>
#include <cmath>

#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "shcore.lib")

namespace {

constexpr wchar_t kPopupClassName[] = L"TorobTimePopupWindowClass";

struct ThemePalette {
    D2D1_COLOR_F cardBg;
    D2D1_COLOR_F cardBorder;
    D2D1_COLOR_F divider;
    D2D1_COLOR_F textPrimary;
    D2D1_COLOR_F textSecondary;
    D2D1_COLOR_F textMuted;
    D2D1_COLOR_F accent;
    D2D1_COLOR_F holiday;
    D2D1_COLOR_F btnHoverBg;
    D2D1_COLOR_F pillActiveBg;
    D2D1_COLOR_F pillActiveBorder;
    D2D1_COLOR_F scrollTrack;
    D2D1_COLOR_F scrollThumb;
    float shadowOpacity;
};

D2D1_COLOR_F rgb(uint8_t r, uint8_t g, uint8_t b, float a = 1.0f) {
    return D2D1::ColorF(r / 255.0f, g / 255.0f, b / 255.0f, a);
}

ThemePalette getPalette(bool isDark) {
    if (!isDark) {
        // Warm cream card faithfully matching the user's attached design
        return ThemePalette{
            rgb(250, 248, 242),      // cardBg (#FAF8F2)
            rgb(228, 223, 212),      // cardBorder (#E4DFD4)
            rgb(233, 229, 220),      // divider (#E9E5DC)
            rgb(44,  41,  36),       // textPrimary (#2C2924)
            rgb(74,  70,  63),       // textSecondary (#4A463F)
            rgb(138, 132, 122),      // textMuted (#8A847A)
            rgb(176, 124, 74),       // accent (#B07C4A warm bronze)
            rgb(196, 69,  58),       // holiday (#C4453A)
            rgb(239, 234, 223),      // btnHoverBg
            rgb(242, 232, 220),      // pillActiveBg
            rgb(209, 174, 138),      // pillActiveBorder
            rgb(235, 231, 222, 0.7f),// scrollTrack
            rgb(186, 175, 160, 0.9f),// scrollThumb
            0.16f                    // shadowOpacity
        };
    } else {
        // Harmonious warm dark theme
        return ThemePalette{
            rgb(31,  30,  28),       // cardBg (#1F1E1C)
            rgb(56,  53,  48),       // cardBorder (#383530)
            rgb(51,  48,  44),       // divider (#33302C)
            rgb(242, 239, 233),      // textPrimary (#F2EFE9)
            rgb(206, 200, 190),      // textSecondary (#CEC8BE)
            rgb(142, 136, 126),      // textMuted (#8E887E)
            rgb(212, 161, 110),      // accent (#D4A16E warm gold-bronze)
            rgb(232, 113, 102),      // holiday (#E87166)
            rgb(47,  45,  41),       // btnHoverBg
            rgb(54,  44,  33),       // pillActiveBg
            rgb(138, 104, 68),       // pillActiveBorder
            rgb(45,  43,  39, 0.8f), // scrollTrack
            rgb(108, 100, 90, 0.9f), // scrollThumb
            0.34f                    // shadowOpacity
        };
    }
}

template<typename T>
void safeRelease(T*& ptr) {
    if (ptr) {
        ptr->Release();
        ptr = nullptr;
    }
}

bool pointInRectF(float x, float y, const D2D1_RECT_F& r) {
    return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom;
}

// Builds a unified rounded-rectangle + speech-bubble pointer path
ID2D1PathGeometry* createBubbleGeometry(
    ID2D1Factory* factory,
    float x, float y, float w, float h, float r,
    bool pointerOnTop, float pointerTipX, float pointerW, float pointerH
) {
    ID2D1PathGeometry* geo = nullptr;
    if (FAILED(factory->CreatePathGeometry(&geo)) || !geo) return nullptr;

    ID2D1GeometrySink* sink = nullptr;
    if (FAILED(geo->Open(&sink)) || !sink) {
        geo->Release();
        return nullptr;
    }

    float left = x;
    float top = y;
    float right = x + w;
    float bottom = y + h;
    float halfPW = pointerW * 0.5f;

    // Clamp pointer base cleanly inside rounded corners
    float minTip = left + r + halfPW + 6.0f;
    float maxTip = right - r - halfPW - 6.0f;
    float tipX = std::clamp(pointerTipX, minTip, maxTip);

    sink->BeginFigure(D2D1::Point2F(left + r, top), D2D1_FIGURE_BEGIN_FILLED);

    // Top edge
    if (pointerOnTop) {
        sink->AddLine(D2D1::Point2F(tipX - halfPW, top));
        sink->AddLine(D2D1::Point2F(tipX, top - pointerH));
        sink->AddLine(D2D1::Point2F(tipX + halfPW, top));
    }
    sink->AddLine(D2D1::Point2F(right - r, top));
    sink->AddArc(D2D1::ArcSegment(
        D2D1::Point2F(right, top + r),
        D2D1::SizeF(r, r), 0.0f, D2D1_SWEEP_DIRECTION_CLOCKWISE, D2D1_ARC_SIZE_SMALL
    ));

    // Right edge
    sink->AddLine(D2D1::Point2F(right, bottom - r));
    sink->AddArc(D2D1::ArcSegment(
        D2D1::Point2F(right - r, bottom),
        D2D1::SizeF(r, r), 0.0f, D2D1_SWEEP_DIRECTION_CLOCKWISE, D2D1_ARC_SIZE_SMALL
    ));

    // Bottom edge
    if (!pointerOnTop) {
        sink->AddLine(D2D1::Point2F(tipX + halfPW, bottom));
        sink->AddLine(D2D1::Point2F(tipX, bottom + pointerH));
        sink->AddLine(D2D1::Point2F(tipX - halfPW, bottom));
    }
    sink->AddLine(D2D1::Point2F(left + r, bottom));
    sink->AddArc(D2D1::ArcSegment(
        D2D1::Point2F(left, bottom - r),
        D2D1::SizeF(r, r), 0.0f, D2D1_SWEEP_DIRECTION_CLOCKWISE, D2D1_ARC_SIZE_SMALL
    ));

    // Left edge
    sink->AddLine(D2D1::Point2F(left, top + r));
    sink->AddArc(D2D1::ArcSegment(
        D2D1::Point2F(left + r, top),
        D2D1::SizeF(r, r), 0.0f, D2D1_SWEEP_DIRECTION_CLOCKWISE, D2D1_ARC_SIZE_SMALL
    ));

    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    sink->Close();
    sink->Release();
    return geo;
}

// Vector icons drawn cleanly with Direct2D
void drawMoonIcon(ID2D1RenderTarget* rt, ID2D1Brush* brush, float cx, float cy, float radius) {
    // Simple crisp crescent moon via two arcs
    ID2D1Factory* factory = nullptr;
    rt->GetFactory(&factory);
    if (!factory) return;

    ID2D1PathGeometry* geo = nullptr;
    if (SUCCEEDED(factory->CreatePathGeometry(&geo)) && geo) {
        ID2D1GeometrySink* sink = nullptr;
        if (SUCCEEDED(geo->Open(&sink)) && sink) {
            float r = radius;
            D2D1_POINT_2F p1 = D2D1::Point2F(cx + r * 0.25f, cy - r * 0.92f);
            D2D1_POINT_2F p2 = D2D1::Point2F(cx + r * 0.92f, cy + r * 0.25f);
            sink->BeginFigure(p1, D2D1_FIGURE_BEGIN_FILLED);
            sink->AddArc(D2D1::ArcSegment(p2, D2D1::SizeF(r, r), 0.0f, D2D1_SWEEP_DIRECTION_COUNTER_CLOCKWISE, D2D1_ARC_SIZE_LARGE));
            sink->AddArc(D2D1::ArcSegment(p1, D2D1::SizeF(r * 0.78f, r * 0.78f), 0.0f, D2D1_SWEEP_DIRECTION_CLOCKWISE, D2D1_ARC_SIZE_SMALL));
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            sink->Close();
            sink->Release();
            rt->FillGeometry(geo, brush);
        }
        geo->Release();
    }
    factory->Release();
}

void drawSunIcon(ID2D1RenderTarget* rt, ID2D1Brush* brush, float cx, float cy, float radius) {
    float coreR = radius * 0.45f;
    rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), coreR, coreR), brush);
    float innerR = radius * 0.70f;
    float outerR = radius * 1.02f;
    for (int i = 0; i < 8; ++i) {
        float ang = i * 3.14159265f / 4.0f;
        float cs = std::cos(ang);
        float sn = std::sin(ang);
        rt->DrawLine(
            D2D1::Point2F(cx + cs * innerR, cy + sn * innerR),
            D2D1::Point2F(cx + cs * outerR, cy + sn * outerR),
            brush, 1.4f
        );
    }
}

void drawCheckBoxIcon(ID2D1RenderTarget* rt, ID2D1Brush* accentBrush, ID2D1Brush* mutedBrush, float cx, float cy, float size, bool checked) {
    float half = size * 0.5f;
    D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(
        D2D1::RectF(cx - half, cy - half, cx + half, cy + half),
        3.2f, 3.2f
    );
    if (checked) {
        rt->FillRoundedRectangle(rr, accentBrush);
        // White/card checkmark inside
        ID2D1SolidColorBrush* chkBrush = nullptr;
        rt->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.96f), &chkBrush);
        if (chkBrush) {
            rt->DrawLine(
                D2D1::Point2F(cx - half * 0.48f, cy + half * 0.02f),
                D2D1::Point2F(cx - half * 0.10f, cy + half * 0.42f),
                chkBrush, 1.6f
            );
            rt->DrawLine(
                D2D1::Point2F(cx - half * 0.10f, cy + half * 0.42f),
                D2D1::Point2F(cx + half * 0.52f, cy - half * 0.36f),
                chkBrush, 1.6f
            );
            chkBrush->Release();
        }
    } else {
        rt->DrawRoundedRectangle(rr, mutedBrush, 1.35f);
    }
}

void drawRefreshIcon(ID2D1RenderTarget* rt, ID2D1Brush* brush, float cx, float cy, float r) {
    ID2D1Factory* factory = nullptr;
    rt->GetFactory(&factory);
    if (!factory) return;

    ID2D1PathGeometry* geo = nullptr;
    if (SUCCEEDED(factory->CreatePathGeometry(&geo)) && geo) {
        ID2D1GeometrySink* sink = nullptr;
        if (SUCCEEDED(geo->Open(&sink)) && sink) {
            float a1 = -0.65f;
            float a2 = 4.35f;
            D2D1_POINT_2F pStart = D2D1::Point2F(cx + r * std::cos(a1), cy + r * std::sin(a1));
            D2D1_POINT_2F pEnd   = D2D1::Point2F(cx + r * std::cos(a2), cy + r * std::sin(a2));
            sink->BeginFigure(pStart, D2D1_FIGURE_BEGIN_HOLLOW);
            sink->AddArc(D2D1::ArcSegment(pEnd, D2D1::SizeF(r, r), 0.0f, D2D1_SWEEP_DIRECTION_CLOCKWISE, D2D1_ARC_SIZE_LARGE));
            sink->EndFigure(D2D1_FIGURE_END_OPEN);
            sink->Close();
            sink->Release();
            rt->DrawGeometry(geo, brush, 1.45f);

            // Small arrowhead at pStart
            rt->DrawLine(pStart, D2D1::Point2F(pStart.x - 3.6f, pStart.y - 0.5f), brush, 1.45f);
            rt->DrawLine(pStart, D2D1::Point2F(pStart.x + 0.4f, pStart.y - 3.6f), brush, 1.45f);
        }
        geo->Release();
    }
    factory->Release();
}

float getMonitorDpiScale(POINT pt) {
    HMONITOR hMon = MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
    UINT dpiX = 96, dpiY = 96;
    if (hMon && SUCCEEDED(GetDpiForMonitor(hMon, MDT_EFFECTIVE_DPI, &dpiX, &dpiY))) {
        return dpiX / 96.0f;
    }
    return 1.0f;
}

} // namespace

PopupWindow::PopupWindow() = default;

PopupWindow::~PopupWindow() {
    destroy();
}

bool PopupWindow::create(HINSTANCE hInst) {
    m_hInst = hInst;
    if (!initGraphics()) return false;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kPopupClassName;
    RegisterClassExW(&wc);

    m_hwnd = CreateWindowExW(
        WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE,
        kPopupClassName,
        L"TorobTimePopup",
        WS_POPUP,
        0, 0, 10, 10,
        nullptr, nullptr, hInst, this
    );

    return m_hwnd != nullptr;
}

void PopupWindow::destroy() {
    if (m_hwnd) {
        KillTimer(m_hwnd, kTimerAnim);
        DestroyWindow(m_hwnd);
        m_hwnd = nullptr;
    }
    if (m_memDC) {
        if (m_oldBmp) SelectObject(m_memDC, m_oldBmp);
        if (m_dib) DeleteObject(m_dib);
        DeleteDC(m_memDC);
        m_memDC = nullptr;
        m_dib = nullptr;
        m_oldBmp = nullptr;
        m_dibBits = nullptr;
    }
    releaseGraphics();
}

bool PopupWindow::initGraphics() {
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &m_d2dFactory))) {
        return false;
    }
    if (FAILED(DWriteCreateFactory(
        DWRITE_FACTORY_TYPE_SHARED,
        __uuidof(IDWriteFactory),
        reinterpret_cast<IUnknown**>(&m_dwriteFactory)
    ))) {
        return false;
    }

    D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
        D2D1_RENDER_TARGET_TYPE_DEFAULT,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
        96.0f, 96.0f,
        D2D1_RENDER_TARGET_USAGE_NONE,
        D2D1_FEATURE_LEVEL_DEFAULT
    );
    if (FAILED(m_d2dFactory->CreateDCRenderTarget(&props, &m_dcTarget))) {
        return false;
    }

    chooseBestPersianFont();
    recreateTextFormats();
    return true;
}

void PopupWindow::releaseGraphics() {
    clearMeasuredEvents();
    safeRelease(m_fmtWeekday);
    safeRelease(m_fmtDate);
    safeRelease(m_fmtMonth);
    safeRelease(m_fmtBigDay);
    safeRelease(m_fmtBigDaySmall);
    safeRelease(m_fmtEvent);
    safeRelease(m_fmtFooter);
    safeRelease(m_dcTarget);
    safeRelease(m_dwriteFactory);
    safeRelease(m_d2dFactory);
}

void PopupWindow::chooseBestPersianFont() {
    m_fontFamily = L"Segoe UI";
    if (!m_dwriteFactory) return;

    IDWriteFontCollection* col = nullptr;
    if (FAILED(m_dwriteFactory->GetSystemFontCollection(&col, FALSE)) || !col) return;

    const wchar_t* candidates[] = {
        L"Vazir FD",
        L"Vazirmatn",
        L"Vazir",
        L"Iranian Sans",
        L"IRANSans",
        L"Segoe UI",
        L"Tahoma"
    };
    for (const wchar_t* name : candidates) {
        UINT32 idx = 0;
        BOOL exists = FALSE;
        if (SUCCEEDED(col->FindFamilyName(name, &idx, &exists)) && exists) {
            m_fontFamily = name;
            break;
        }
    }
    col->Release();
}

void PopupWindow::recreateTextFormats() {
    safeRelease(m_fmtWeekday);
    safeRelease(m_fmtDate);
    safeRelease(m_fmtMonth);
    safeRelease(m_fmtBigDay);
    safeRelease(m_fmtBigDaySmall);
    safeRelease(m_fmtEvent);
    safeRelease(m_fmtFooter);

    auto makeFmt = [&](float size, DWRITE_FONT_WEIGHT weight, DWRITE_TEXT_ALIGNMENT align, bool rtl) -> IDWriteTextFormat* {
        IDWriteTextFormat* fmt = nullptr;
        m_dwriteFactory->CreateTextFormat(
            m_fontFamily.c_str(), nullptr,
            weight, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
            size, L"fa-IR", &fmt
        );
        if (fmt) {
            fmt->SetReadingDirection(rtl ? DWRITE_READING_DIRECTION_RIGHT_TO_LEFT : DWRITE_READING_DIRECTION_LEFT_TO_RIGHT);
            fmt->SetTextAlignment(align);
            fmt->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }
        return fmt;
    };

    m_fmtWeekday     = makeFmt(19.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_TEXT_ALIGNMENT_LEADING, true);
    m_fmtDate        = makeFmt(14.5f, DWRITE_FONT_WEIGHT_MEDIUM,    DWRITE_TEXT_ALIGNMENT_LEADING, true);
    m_fmtMonth       = makeFmt(14.5f, DWRITE_FONT_WEIGHT_NORMAL,    DWRITE_TEXT_ALIGNMENT_LEADING, true);
    m_fmtBigDay      = makeFmt(54.0f, DWRITE_FONT_WEIGHT_BOLD,      DWRITE_TEXT_ALIGNMENT_CENTER,  true);
    m_fmtBigDaySmall = makeFmt(46.0f, DWRITE_FONT_WEIGHT_BOLD,      DWRITE_TEXT_ALIGNMENT_CENTER,  true);

    m_fmtEvent = makeFmt(13.2f, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_TEXT_ALIGNMENT_LEADING, true);
    if (m_fmtEvent) {
        m_fmtEvent->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
        m_fmtEvent->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
        m_fmtEvent->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_PROPORTIONAL, 1.38f, 0.80f);
    }

    m_fmtFooter = makeFmt(12.2f, DWRITE_FONT_WEIGHT_MEDIUM, DWRITE_TEXT_ALIGNMENT_CENTER, true);
}

void PopupWindow::clearMeasuredEvents() {
    for (auto& me : m_measuredEvents) {
        safeRelease(me.layout);
    }
    m_measuredEvents.clear();
}

void PopupWindow::setCallbacks(
    std::function<void()> onToggleTheme,
    std::function<void()> onToggleStartup,
    std::function<void()> onRefresh
) {
    m_onToggleTheme = std::move(onToggleTheme);
    m_onToggleStartup = std::move(onToggleStartup);
    m_onRefresh = std::move(onRefresh);
}

void PopupWindow::setState(const DayViewData& data, bool isDark, bool startupEnabled) {
    bool dayChanged = (m_data.info.jalali.day != data.info.jalali.day ||
                       m_data.info.jalali.month != data.info.jalali.month ||
                       m_data.events.size() != data.events.size());
    m_data = data;
    m_isDark = isDark;
    m_startupEnabled = startupEnabled;
    if (dayChanged) {
        m_scrollY = 0.0f;
    }

    if (m_visible && m_hwnd) {
        updatePositionFromAnchor();
        redrawAndPresent(static_cast<BYTE>(std::clamp(m_alpha, 0.0f, 1.0f) * 255.0f));
    }
}

void PopupWindow::computeLayout(float dpiScale) {
    m_dpiScale = dpiScale;
    clearMeasuredEvents();

    LayoutMetrics& L = m_layout;
    L.cardWidth = 356.0f;
    L.shadowLeft = 14.0f;
    L.shadowRight = 14.0f;
    L.shadowTop = L.pointerOnTop ? 18.0f : 12.0f;
    L.shadowBottom = L.pointerOnTop ? 14.0f : 18.0f;
    L.pointerHeight = 9.0f;
    L.pointerWidth = 18.0f;

    L.cardX = L.shadowLeft;
    L.cardY = L.shadowTop + (L.pointerOnTop ? L.pointerHeight : 0.0f);

    // Header section height (matches screenshot proportions)
    const float headerHeight = 142.0f;
    L.divider1Y = L.cardY + headerHeight;
    L.eventsTopY = L.divider1Y + 13.0f;

    // Measure events (or placeholder message)
    const float padX = 22.0f;
    const float bulletCol = 15.0f;
    const float textMaxW = L.cardWidth - padX * 2.0f - bulletCol;

    std::vector<std::pair<std::wstring, bool>> items;
    if (!m_data.events.empty()) {
        for (const auto& ev : m_data.events) {
            std::wstring text = ev.title;
            if (ev.isHoliday && text.find(L"تعطیل") == std::wstring::npos) {
                text += L" (تعطیل رسمی)";
            }
            items.push_back({ text, ev.isHoliday });
        }
    } else if (m_data.syncState == SyncState::Syncing) {
        items.push_back({ L"در حال دریافت مناسبت‌ها از time.ir...", false });
    } else if (m_data.hasSyncedDataForToday) {
        items.push_back({ L"مناسبتی برای امروز ثبت نشده است.", false });
    } else {
        items.push_back({ L"مناسبت‌ها در دسترس نیست (اتصال اینترنت بررسی شود).", false });
    }

    float contentH = 0.0f;
    const float itemGap = 5.0f;
    for (size_t i = 0; i < items.size(); ++i) {
        IDWriteTextLayout* tl = nullptr;
        if (m_dwriteFactory && m_fmtEvent) {
            m_dwriteFactory->CreateTextLayout(
                items[i].first.c_str(),
                static_cast<UINT32>(items[i].first.size()),
                m_fmtEvent,
                textMaxW,
                1000.0f,
                &tl
            );
        }
        float h = 22.0f;
        if (tl) {
            DWRITE_TEXT_METRICS tm{};
            if (SUCCEEDED(tl->GetMetrics(&tm))) {
                h = std::ceil(tm.height) + 2.0f;
            }
        }
        m_measuredEvents.push_back({ tl, h, items[i].second });
        contentH += h;
        if (i + 1 < items.size()) contentH += itemGap;
    }

    L.eventsContentHeight = contentH;
    const float minEventsH = 44.0f;
    const float maxEventsH = 210.0f;
    L.eventsViewHeight = std::clamp(contentH, minEventsH, maxEventsH);

    float maxScroll = std::max(0.0f, L.eventsContentHeight - L.eventsViewHeight);
    m_scrollY = std::clamp(m_scrollY, 0.0f, maxScroll);

    L.divider2Y = L.eventsTopY + L.eventsViewHeight + 13.0f;
    L.footerTopY = L.divider2Y;
    L.footerHeight = 48.0f;

    L.cardHeight = (L.footerTopY + L.footerHeight) - L.cardY;
    L.totalWidth = L.shadowLeft + L.cardWidth + L.shadowRight;
    L.totalHeight = L.shadowTop + L.cardHeight + L.pointerHeight + L.shadowBottom;

    // Interactive footer button hit boxes
    float btnH = 28.0f;
    float btnY = L.footerTopY + (L.footerHeight - btnH) * 0.5f;

    // Right side (RTL start): Theme toggle button ("تم تاریک" / "تم روشن")
    float themeW = 94.0f;
    L.themeBtnRect = D2D1::RectF(
        L.cardX + L.cardWidth - padX - themeW + 6.0f,
        btnY,
        L.cardX + L.cardWidth - padX + 6.0f,
        btnY + btnH
    );

    // Left side (RTL end): Startup toggle button ("شروع با ویندوز")
    float startupW = 122.0f;
    L.startupBtnRect = D2D1::RectF(
        L.cardX + padX - 6.0f,
        btnY,
        L.cardX + padX - 6.0f + startupW,
        btnY + btnH
    );

    // Subtle refresh icon button beside startup button
    float refSize = 28.0f;
    L.refreshBtnRect = D2D1::RectF(
        L.startupBtnRect.right + 6.0f,
        btnY,
        L.startupBtnRect.right + 6.0f + refSize,
        btnY + refSize
    );
}

void PopupWindow::updatePositionFromAnchor() {
    POINT anchorCenter{
        (m_anchorRect.left + m_anchorRect.right) / 2,
        (m_anchorRect.top + m_anchorRect.bottom) / 2
    };
    float scale = getMonitorDpiScale(anchorCenter);

    HMONITOR hMon = MonitorFromPoint(anchorCenter, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(hMon, &mi);
    RECT mon = mi.rcMonitor;

    // Detect if taskbar is at top of monitor
    m_layout.pointerOnTop = (m_anchorRect.top < (mon.top + mon.bottom) / 2);

    computeLayout(scale);

    int pxTotalW = static_cast<int>(std::ceil(m_layout.totalWidth * scale));
    int pxTotalH = static_cast<int>(std::ceil(m_layout.totalHeight * scale));
    int pxCardW  = static_cast<int>(std::round(m_layout.cardWidth * scale));
    int pxShadowL = static_cast<int>(std::round(m_layout.shadowLeft * scale));
    int pxShadowT = static_cast<int>(std::round(m_layout.shadowTop * scale));
    int pxShadowB = static_cast<int>(std::round(m_layout.shadowBottom * scale));
    int pxPtrH    = static_cast<int>(std::round(m_layout.pointerHeight * scale));

    // Align card cleanly near the right edge of the clock (matching screenshot!)
    int margin = static_cast<int>(std::round(10.0f * scale));
    int cardLeftPx = m_anchorRect.right - pxCardW + static_cast<int>(std::round(4.0f * scale));

    // Clamp inside monitor horizontal bounds
    if (cardLeftPx + pxCardW > mon.right - margin) {
        cardLeftPx = mon.right - margin - pxCardW;
    }
    if (cardLeftPx < mon.left + margin) {
        cardLeftPx = mon.left + margin;
    }

    int winX = cardLeftPx - pxShadowL;
    int winY = 0;

    int gapPx = static_cast<int>(std::round(3.0f * scale));
    if (!m_layout.pointerOnTop) {
        // Taskbar at bottom: pointer tip sits cleanly just above the taskbar clock
        int tipY = m_anchorRect.top - gapPx;
        winY = tipY - (pxTotalH - pxShadowB);
    } else {
        // Taskbar at top: pointer tip sits cleanly just below the taskbar clock
        int tipY = m_anchorRect.bottom + gapPx;
        winY = tipY - pxShadowT;
    }

    // Clamp vertically inside monitor
    if (winY < mon.top) winY = mon.top;
    if (winY + pxTotalH > mon.bottom) winY = mon.bottom - pxTotalH;

    // Position the speech-bubble pointer horizontally directly over the center of the clock!
    float tipDipX = (anchorCenter.x - cardLeftPx) / scale;
    m_layout.pointerOffsetX = std::clamp(tipDipX, 34.0f, m_layout.cardWidth - 34.0f);

    m_winPos = { winX, winY };
    ensureSurface(pxTotalW, pxTotalH);
}

bool PopupWindow::ensureSurface(int pxWidth, int pxHeight) {
    if (pxWidth <= 0 || pxHeight <= 0) return false;
    if (m_memDC && m_dib && m_surfW == pxWidth && m_surfH == pxHeight) {
        return true;
    }

    if (m_memDC) {
        if (m_oldBmp) SelectObject(m_memDC, m_oldBmp);
        if (m_dib) DeleteObject(m_dib);
        DeleteDC(m_memDC);
        m_memDC = nullptr;
        m_dib = nullptr;
        m_oldBmp = nullptr;
        m_dibBits = nullptr;
    }

    HDC screenDC = GetDC(nullptr);
    m_memDC = CreateCompatibleDC(screenDC);
    ReleaseDC(nullptr, screenDC);
    if (!m_memDC) return false;

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = pxWidth;
    bmi.bmiHeader.biHeight = -pxHeight; // top-down DIB
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    m_dib = CreateDIBSection(m_memDC, &bmi, DIB_RGB_COLORS, &m_dibBits, nullptr, 0);
    if (!m_dib) {
        DeleteDC(m_memDC);
        m_memDC = nullptr;
        return false;
    }

    m_oldBmp = static_cast<HBITMAP>(SelectObject(m_memDC, m_dib));
    m_surfW = pxWidth;
    m_surfH = pxHeight;
    return true;
}

void PopupWindow::renderCard(ID2D1RenderTarget* rt, float dpiScale) {
    const ThemePalette pal = getPalette(m_isDark);
    const LayoutMetrics& L = m_layout;

    rt->SetTransform(D2D1::Matrix3x2F::Scale(dpiScale, dpiScale));
    rt->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    rt->Clear(D2D1::ColorF(0, 0, 0, 0));

    // Create unified bubble geometry
    ID2D1PathGeometry* bubbleGeo = createBubbleGeometry(
        m_d2dFactory,
        L.cardX, L.cardY, L.cardWidth, L.cardHeight, 16.0f,
        L.pointerOnTop, L.cardX + L.pointerOffsetX, L.pointerWidth, L.pointerHeight
    );
    if (!bubbleGeo) return;

    // 1. Soft multi-ring drop shadow
    struct ShadowStep { float dy; float strokeW; float alphaMul; };
    const ShadowStep shadows[] = {
        { 4.5f, 11.0f, 0.14f },
        { 3.5f, 8.0f,  0.18f },
        { 2.5f, 5.5f,  0.22f },
        { 1.5f, 3.2f,  0.28f },
        { 0.8f, 1.5f,  0.34f }
    };
    for (const auto& s : shadows) {
        ID2D1SolidColorBrush* sb = nullptr;
        if (SUCCEEDED(rt->CreateSolidColorBrush(D2D1::ColorF(0.0f, 0.0f, 0.0f, pal.shadowOpacity * s.alphaMul), &sb)) && sb) {
            rt->SetTransform(D2D1::Matrix3x2F::Translation(0.0f, s.dy) * D2D1::Matrix3x2F::Scale(dpiScale, dpiScale));
            rt->DrawGeometry(bubbleGeo, sb, s.strokeW);
            sb->Release();
        }
    }
    rt->SetTransform(D2D1::Matrix3x2F::Scale(dpiScale, dpiScale));

    // 2. Fill card & draw crisp 1px border
    ID2D1SolidColorBrush* bgBrush = nullptr;
    ID2D1SolidColorBrush* borderBrush = nullptr;
    ID2D1SolidColorBrush* divBrush = nullptr;
    ID2D1SolidColorBrush* primaryBrush = nullptr;
    ID2D1SolidColorBrush* secondaryBrush = nullptr;
    ID2D1SolidColorBrush* mutedBrush = nullptr;
    ID2D1SolidColorBrush* accentBrush = nullptr;
    ID2D1SolidColorBrush* holidayBrush = nullptr;
    ID2D1SolidColorBrush* hoverBrush = nullptr;
    ID2D1SolidColorBrush* pillBgBrush = nullptr;
    ID2D1SolidColorBrush* pillBorderBrush = nullptr;

    rt->CreateSolidColorBrush(pal.cardBg, &bgBrush);
    rt->CreateSolidColorBrush(pal.cardBorder, &borderBrush);
    rt->CreateSolidColorBrush(pal.divider, &divBrush);
    rt->CreateSolidColorBrush(pal.textPrimary, &primaryBrush);
    rt->CreateSolidColorBrush(pal.textSecondary, &secondaryBrush);
    rt->CreateSolidColorBrush(pal.textMuted, &mutedBrush);
    rt->CreateSolidColorBrush(pal.accent, &accentBrush);
    rt->CreateSolidColorBrush(pal.holiday, &holidayBrush);
    rt->CreateSolidColorBrush(pal.btnHoverBg, &hoverBrush);
    rt->CreateSolidColorBrush(pal.pillActiveBg, &pillBgBrush);
    rt->CreateSolidColorBrush(pal.pillActiveBorder, &pillBorderBrush);

    if (bgBrush) rt->FillGeometry(bubbleGeo, bgBrush);
    if (borderBrush) rt->DrawGeometry(bubbleGeo, borderBrush, 1.0f);

    const float padX = 22.0f;
    const float cardLeft = L.cardX;
    const float cardRight = L.cardX + L.cardWidth;

    // 3. TOP SECTION: Weekday + 3 Date rows + Big Day Number
    const TodayCalendarInfo& info = m_data.info;

    // Weekday title (top right)
    std::wstring weekday = Calendar::getPersianWeekday(info.dayOfWeek);
    if (m_fmtWeekday && primaryBrush) {
        D2D1_RECT_F rcDay = D2D1::RectF(cardLeft + padX, L.cardY + 14.0f, cardRight - padX, L.cardY + 46.0f);
        rt->DrawTextW(weekday.c_str(), static_cast<UINT32>(weekday.size()), m_fmtWeekday, rcDay, primaryBrush);
    }

    // 3 calendar rows: Shamsi, Gregorian, Hijri
    struct CalRow {
        std::wstring dateStr;
        std::wstring monthStr;
    };
    const CalRow rows[3] = {
        { Calendar::formatYMD(info.jalali),    Calendar::getJalaliMonthName(info.jalali.month) },
        { Calendar::formatYMD(info.gregorian), Calendar::getGregorianMonthNameFa(info.gregorian.month) },
        { Calendar::formatYMD(info.hijri),     Calendar::getHijriMonthNameFa(info.hijri.month) }
    };

    const float rowStartY = L.cardY + 51.0f;
    const float rowStepY = 27.0f;
    const float dateColRight = cardRight - padX;
    const float dateColLeft = dateColRight - 102.0f;
    const float monthColRight = dateColLeft - 10.0f;
    const float monthColLeft = cardLeft + 104.0f;

    for (int i = 0; i < 3; ++i) {
        float ry = rowStartY + i * rowStepY;
        D2D1_RECT_F rcDate = D2D1::RectF(dateColLeft, ry, dateColRight, ry + 24.0f);
        D2D1_RECT_F rcMonth = D2D1::RectF(monthColLeft, ry, monthColRight, ry + 24.0f);
        if (m_fmtDate && primaryBrush) {
            rt->DrawTextW(rows[i].dateStr.c_str(), static_cast<UINT32>(rows[i].dateStr.size()), m_fmtDate, rcDate, primaryBrush);
        }
        if (m_fmtMonth && primaryBrush) {
            rt->DrawTextW(rows[i].monthStr.c_str(), static_cast<UINT32>(rows[i].monthStr.size()), m_fmtMonth, rcMonth, primaryBrush);
        }
    }

    // Huge Persian Day Number on the left side
    std::wstring bigDayStr = Calendar::toPersianInt(info.jalali.day);
    IDWriteTextFormat* bigFmt = (info.jalali.day >= 10) ? m_fmtBigDaySmall : m_fmtBigDay;
    ID2D1Brush* bigDayBrush = info.isHoliday ? holidayBrush : accentBrush;
    if (bigFmt && bigDayBrush) {
        D2D1_RECT_F rcBig = D2D1::RectF(cardLeft + 18.0f, L.cardY + 42.0f, cardLeft + 106.0f, L.cardY + 132.0f);
        rt->DrawTextW(bigDayStr.c_str(), static_cast<UINT32>(bigDayStr.size()), bigFmt, rcBig, bigDayBrush);
    }

    // 4. Divider #1
    if (divBrush) {
        rt->DrawLine(
            D2D1::Point2F(cardLeft + padX, L.divider1Y),
            D2D1::Point2F(cardRight - padX, L.divider1Y),
            divBrush, 1.0f
        );
    }

    // 5. MIDDLE SECTION: Events list (clipped + scrollable)
    D2D1_RECT_F clipRc = D2D1::RectF(
        cardLeft + 12.0f,
        L.eventsTopY - 2.0f,
        cardRight - 12.0f,
        L.eventsTopY + L.eventsViewHeight + 2.0f
    );
    rt->PushAxisAlignedClip(clipRc, D2D1_ANTIALIAS_MODE_ALIASED);

    const float bulletCol = 15.0f;
    const float textX = cardLeft + padX;
    float curY = L.eventsTopY - m_scrollY;
    const bool hasRealEvents = !m_data.events.empty();

    for (size_t i = 0; i < m_measuredEvents.size(); ++i) {
        const auto& me = m_measuredEvents[i];
        if (curY + me.height >= L.eventsTopY - 6.0f && curY <= L.eventsTopY + L.eventsViewHeight + 6.0f) {
            if (hasRealEvents) {
                // Crisp bullet circle on the right side
                ID2D1Brush* dotBrush = me.isHoliday ? holidayBrush : secondaryBrush;
                if (dotBrush) {
                    rt->FillEllipse(
                        D2D1::Ellipse(D2D1::Point2F(cardRight - padX - 4.0f, curY + 11.0f), 2.3f, 2.3f),
                        dotBrush
                    );
                }
            }
            if (me.layout) {
                ID2D1Brush* textBrush = !hasRealEvents ? mutedBrush : (me.isHoliday ? holidayBrush : secondaryBrush);
                if (textBrush) {
                    rt->DrawTextLayout(D2D1::Point2F(textX, curY), me.layout, textBrush);
                }
            }
        }
        curY += me.height + 5.0f;
    }

    rt->PopAxisAlignedClip();

    // Slim scrollbar if events overflow viewport
    if (L.eventsContentHeight > L.eventsViewHeight + 1.0f) {
        float trackX = cardLeft + 9.0f;
        float trackTop = L.eventsTopY + 2.0f;
        float trackH = L.eventsViewHeight - 4.0f;
        float thumbH = std::max(24.0f, trackH * (L.eventsViewHeight / L.eventsContentHeight));
        float maxScroll = L.eventsContentHeight - L.eventsViewHeight;
        float thumbTop = trackTop + (trackH - thumbH) * (m_scrollY / maxScroll);

        ID2D1SolidColorBrush* thumbBrush = nullptr;
        if (SUCCEEDED(rt->CreateSolidColorBrush(pal.scrollThumb, &thumbBrush)) && thumbBrush) {
            rt->FillRoundedRectangle(
                D2D1::RoundedRect(D2D1::RectF(trackX, thumbTop, trackX + 3.5f, thumbTop + thumbH), 1.8f, 1.8f),
                thumbBrush
            );
            thumbBrush->Release();
        }
    }

    // 6. Divider #2
    if (divBrush) {
        rt->DrawLine(
            D2D1::Point2F(cardLeft + padX, L.divider2Y),
            D2D1::Point2F(cardRight - padX, L.divider2Y),
            divBrush, 1.0f
        );
    }

    // 7. FOOTER BAR: Theme toggle (right), Startup toggle (left), Refresh icon
    // --- Theme Toggle Button ---
    if (m_hovered == HitTarget::ThemeButton && hoverBrush) {
        rt->FillRoundedRectangle(D2D1::RoundedRect(L.themeBtnRect, 8.0f, 8.0f), hoverBrush);
    }
    {
        std::wstring themeLabel = m_isDark ? L"تم روشن" : L"تم تاریک";
        float iconCx = L.themeBtnRect.right - 14.0f;
        float iconCy = (L.themeBtnRect.top + L.themeBtnRect.bottom) * 0.5f;
        if (accentBrush) {
            if (m_isDark) {
                drawSunIcon(rt, accentBrush, iconCx, iconCy, 6.2f);
            } else {
                drawMoonIcon(rt, accentBrush, iconCx, iconCy, 5.8f);
            }
            if (m_fmtFooter) {
                D2D1_RECT_F rcLbl = D2D1::RectF(L.themeBtnRect.left + 4.0f, L.themeBtnRect.top, iconCx - 9.0f, L.themeBtnRect.bottom);
                rt->DrawTextW(themeLabel.c_str(), static_cast<UINT32>(themeLabel.size()), m_fmtFooter, rcLbl, accentBrush);
            }
        }
    }

    // --- Startup Toggle Button ---
    if (m_startupEnabled) {
        if (pillBgBrush) {
            rt->FillRoundedRectangle(D2D1::RoundedRect(L.startupBtnRect, 8.0f, 8.0f), pillBgBrush);
        }
        if (pillBorderBrush) {
            rt->DrawRoundedRectangle(D2D1::RoundedRect(L.startupBtnRect, 8.0f, 8.0f), pillBorderBrush, 1.0f);
        }
    } else if (m_hovered == HitTarget::StartupButton && hoverBrush) {
        rt->FillRoundedRectangle(D2D1::RoundedRect(L.startupBtnRect, 8.0f, 8.0f), hoverBrush);
    }
    {
        std::wstring startupLabel = L"شروع با ویندوز";
        float chkCx = L.startupBtnRect.right - 14.0f;
        float chkCy = (L.startupBtnRect.top + L.startupBtnRect.bottom) * 0.5f;
        if (accentBrush && mutedBrush) {
            drawCheckBoxIcon(rt, accentBrush, mutedBrush, chkCx, chkCy, 12.5f, m_startupEnabled);
            ID2D1Brush* lblBrush = m_startupEnabled ? accentBrush : secondaryBrush;
            if (m_fmtFooter && lblBrush) {
                D2D1_RECT_F rcLbl = D2D1::RectF(L.startupBtnRect.left + 4.0f, L.startupBtnRect.top, chkCx - 9.0f, L.startupBtnRect.bottom);
                rt->DrawTextW(startupLabel.c_str(), static_cast<UINT32>(startupLabel.size()), m_fmtFooter, rcLbl, lblBrush);
            }
        }
    }

    // --- Refresh Button ---
    if (m_hovered == HitTarget::RefreshButton && hoverBrush) {
        rt->FillRoundedRectangle(D2D1::RoundedRect(L.refreshBtnRect, 8.0f, 8.0f), hoverBrush);
    }
    {
        float cx = (L.refreshBtnRect.left + L.refreshBtnRect.right) * 0.5f;
        float cy = (L.refreshBtnRect.top + L.refreshBtnRect.bottom) * 0.5f;
        ID2D1Brush* refBrush = (m_hovered == HitTarget::RefreshButton || m_data.syncState == SyncState::Syncing)
            ? accentBrush : mutedBrush;
        if (refBrush) {
            drawRefreshIcon(rt, refBrush, cx, cy, 5.5f);
        }
    }

    safeRelease(bgBrush);
    safeRelease(borderBrush);
    safeRelease(divBrush);
    safeRelease(primaryBrush);
    safeRelease(secondaryBrush);
    safeRelease(mutedBrush);
    safeRelease(accentBrush);
    safeRelease(holidayBrush);
    safeRelease(hoverBrush);
    safeRelease(pillBgBrush);
    safeRelease(pillBorderBrush);
    bubbleGeo->Release();
}

void PopupWindow::redrawAndPresent(BYTE alpha) {
    if (!m_hwnd || !m_dcTarget || !m_memDC || m_surfW <= 0 || m_surfH <= 0) return;

    RECT bindRect{ 0, 0, m_surfW, m_surfH };
    if (FAILED(m_dcTarget->BindDC(m_memDC, &bindRect))) return;

    m_dcTarget->BeginDraw();
    renderCard(m_dcTarget, m_dpiScale);
    HRESULT hr = m_dcTarget->EndDraw();
    if (hr == D2DERR_RECREATE_TARGET) {
        safeRelease(m_dcTarget);
        D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
            D2D1_RENDER_TARGET_TYPE_DEFAULT,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
            96.0f, 96.0f
        );
        m_d2dFactory->CreateDCRenderTarget(&props, &m_dcTarget);
        return;
    }

    POINT ptSrc{ 0, 0 };
    SIZE sz{ m_surfW, m_surfH };
    BLENDFUNCTION bf{};
    bf.BlendOp = AC_SRC_OVER;
    bf.BlendFlags = 0;
    bf.SourceConstantAlpha = alpha;
    bf.AlphaFormat = AC_SRC_ALPHA;

    HDC screenDC = GetDC(nullptr);
    UpdateLayeredWindow(m_hwnd, screenDC, &m_winPos, &sz, m_memDC, &ptSrc, 0, &bf, ULW_ALPHA);
    ReleaseDC(nullptr, screenDC);
}

void PopupWindow::showAnchoredTo(const RECT& anchorRect, HWND taskbarHwnd) {
    m_anchorRect = anchorRect;
    m_taskbarHwnd = taskbarHwnd;
    m_hiding = false;

    updatePositionFromAnchor();

    if (!m_visible) {
        m_visible = true;
        m_alpha = 0.0f;
        m_animStartTick = GetTickCount64();
        redrawAndPresent(1);
        SetWindowPos(m_hwnd, HWND_TOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        SetTimer(m_hwnd, kTimerAnim, 16, nullptr);
    } else {
        m_animStartTick = GetTickCount64();
        redrawAndPresent(static_cast<BYTE>(std::clamp(m_alpha, 0.0f, 1.0f) * 255.0f));
        SetWindowPos(m_hwnd, HWND_TOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        SetTimer(m_hwnd, kTimerAnim, 16, nullptr);
    }
}

void PopupWindow::hideAnimated() {
    if (!m_visible || m_hiding) return;
    m_hiding = true;
    m_hovered = HitTarget::None;
    m_animStartTick = GetTickCount64();
    SetTimer(m_hwnd, kTimerAnim, 16, nullptr);
}

void PopupWindow::hideImmediate() {
    if (m_hwnd) {
        KillTimer(m_hwnd, kTimerAnim);
        ShowWindow(m_hwnd, SW_HIDE);
    }
    m_visible = false;
    m_hiding = false;
    m_alpha = 0.0f;
    m_hovered = HitTarget::None;
}

void PopupWindow::onAnimTick() {
    ULONGLONG elapsed = GetTickCount64() - m_animStartTick;
    if (!m_hiding) {
        float t = std::min(1.0f, elapsed / 135.0f);
        // Smooth cubic ease-out
        m_alpha = 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
        redrawAndPresent(static_cast<BYTE>(std::round(m_alpha * 255.0f)));
        if (t >= 1.0f) {
            KillTimer(m_hwnd, kTimerAnim);
        }
    } else {
        float t = std::min(1.0f, elapsed / 100.0f);
        m_alpha = 1.0f - t;
        if (t >= 1.0f) {
            hideImmediate();
        } else {
            redrawAndPresent(static_cast<BYTE>(std::round(m_alpha * 255.0f)));
        }
    }
}

bool PopupWindow::isCursorInside(POINT screenPt) const {
    if (!m_visible || !m_hwnd) return false;
    // Check inside the card bounds (plus small bridge down to taskbar so cursor moves smoothly!)
    int left = m_winPos.x + static_cast<int>(m_layout.cardX * m_dpiScale) - 4;
    int right = m_winPos.x + static_cast<int>((m_layout.cardX + m_layout.cardWidth) * m_dpiScale) + 4;
    int top = m_winPos.y + static_cast<int>(m_layout.cardY * m_dpiScale) - 4;
    int bottom = m_winPos.y + static_cast<int>((m_layout.cardY + m_layout.cardHeight + m_layout.pointerHeight) * m_dpiScale) + 10;
    if (m_layout.pointerOnTop) {
        top -= static_cast<int>(m_layout.pointerHeight * m_dpiScale) + 10;
    }
    RECT r{ left, top, right, bottom };
    return PtInRect(&r, screenPt) != FALSE;
}

PopupWindow::HitTarget PopupWindow::hitTest(float dipX, float dipY) const {
    if (pointInRectF(dipX, dipY, m_layout.themeBtnRect))   return HitTarget::ThemeButton;
    if (pointInRectF(dipX, dipY, m_layout.startupBtnRect)) return HitTarget::StartupButton;
    if (pointInRectF(dipX, dipY, m_layout.refreshBtnRect)) return HitTarget::RefreshButton;
    return HitTarget::None;
}

LRESULT CALLBACK PopupWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    PopupWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<PopupWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->m_hwnd = hwnd;
    } else {
        self = reinterpret_cast<PopupWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (self) {
        return self->handleMessage(msg, wParam, lParam);
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT PopupWindow::handleMessage(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;

        case WM_TIMER:
            if (wParam == kTimerAnim) {
                onAnimTick();
                return 0;
            }
            break;

        case WM_MOUSEMOVE: {
            float dipX = GET_X_LPARAM(lParam) / m_dpiScale;
            float dipY = GET_Y_LPARAM(lParam) / m_dpiScale;
            HitTarget hit = hitTest(dipX, dipY);
            if (hit != m_hovered) {
                m_hovered = hit;
                redrawAndPresent(static_cast<BYTE>(std::clamp(m_alpha, 0.0f, 1.0f) * 255.0f));
            }
            TRACKMOUSEEVENT tme{ sizeof(tme), TME_LEAVE, m_hwnd, 0 };
            TrackMouseEvent(&tme);
            return 0;
        }

        case WM_MOUSELEAVE:
            if (m_hovered != HitTarget::None) {
                m_hovered = HitTarget::None;
                redrawAndPresent(static_cast<BYTE>(std::clamp(m_alpha, 0.0f, 1.0f) * 255.0f));
            }
            return 0;

        case WM_SETCURSOR:
            if (LOWORD(lParam) == HTCLIENT) {
                SetCursor(LoadCursorW(nullptr, m_hovered != HitTarget::None ? IDC_HAND : IDC_ARROW));
                return TRUE;
            }
            break;

        case WM_LBUTTONUP: {
            float dipX = GET_X_LPARAM(lParam) / m_dpiScale;
            float dipY = GET_Y_LPARAM(lParam) / m_dpiScale;
            HitTarget hit = hitTest(dipX, dipY);
            if (hit == HitTarget::ThemeButton && m_onToggleTheme) {
                m_onToggleTheme();
            } else if (hit == HitTarget::StartupButton && m_onToggleStartup) {
                m_onToggleStartup();
            } else if (hit == HitTarget::RefreshButton && m_onRefresh) {
                m_onRefresh();
            }
            return 0;
        }

        case WM_MOUSEWHEEL: {
            if (m_layout.eventsContentHeight > m_layout.eventsViewHeight) {
                int delta = GET_WHEEL_DELTA_WPARAM(wParam);
                float maxScroll = m_layout.eventsContentHeight - m_layout.eventsViewHeight;
                m_scrollY = std::clamp(m_scrollY - (delta / 120.0f) * 32.0f, 0.0f, maxScroll);
                redrawAndPresent(static_cast<BYTE>(std::clamp(m_alpha, 0.0f, 1.0f) * 255.0f));
            }
            return 0;
        }
    }
    return DefWindowProcW(m_hwnd, msg, wParam, lParam);
}

bool PopupWindow::renderToPng(const std::wstring& pngPath, float dpiScale) {
    if (!m_d2dFactory && !initGraphics()) return false;

    m_layout.pointerOnTop = false;
    m_layout.pointerOffsetX = 296.0f;
    computeLayout(dpiScale);

    UINT pxW = static_cast<UINT>(std::ceil(m_layout.totalWidth * dpiScale));
    UINT pxH = static_cast<UINT>(std::ceil(m_layout.totalHeight * dpiScale));

    IWICImagingFactory* wic = nullptr;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)))) {
        return false;
    }

    IWICBitmap* bmp = nullptr;
    bool ok = false;
    if (SUCCEEDED(wic->CreateBitmap(pxW, pxH, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &bmp))) {
        D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
            D2D1_RENDER_TARGET_TYPE_DEFAULT,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
            96.0f, 96.0f
        );
        ID2D1RenderTarget* rt = nullptr;
        if (SUCCEEDED(m_d2dFactory->CreateWicBitmapRenderTarget(bmp, props, &rt))) {
            rt->BeginDraw();
            renderCard(rt, dpiScale);
            rt->EndDraw();
            rt->Release();

            IWICStream* stream = nullptr;
            IWICBitmapEncoder* encoder = nullptr;
            IWICBitmapFrameEncode* frame = nullptr;
            if (SUCCEEDED(wic->CreateStream(&stream)) &&
                SUCCEEDED(stream->InitializeFromFilename(pngPath.c_str(), GENERIC_WRITE)) &&
                SUCCEEDED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) &&
                SUCCEEDED(encoder->Initialize(stream, WICBitmapEncoderNoCache)) &&
                SUCCEEDED(encoder->CreateNewFrame(&frame, nullptr)) &&
                SUCCEEDED(frame->Initialize(nullptr)) &&
                SUCCEEDED(frame->SetSize(pxW, pxH))) {
                WICPixelFormatGUID pf = GUID_WICPixelFormat32bppPBGRA;
                frame->SetPixelFormat(&pf);
                if (SUCCEEDED(frame->WriteSource(bmp, nullptr)) &&
                    SUCCEEDED(frame->Commit()) &&
                    SUCCEEDED(encoder->Commit())) {
                    ok = true;
                }
            }
            safeRelease(frame);
            safeRelease(encoder);
            safeRelease(stream);
        }
        bmp->Release();
    }
    wic->Release();
    return ok;
}
