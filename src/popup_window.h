#pragma once
#include "time_ir.h"
#include "settings.h"
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <functional>
#include <string>
#include <vector>

class PopupWindow {
public:
    PopupWindow();
    ~PopupWindow();

    bool create(HINSTANCE hInst);
    void destroy();

    HWND hwnd() const { return m_hwnd; }
    bool isVisible() const { return m_visible; }
    bool isCursorInside(POINT screenPt) const;

    void setCallbacks(
        std::function<void()> onToggleTheme,
        std::function<void()> onToggleStartup,
        std::function<void()> onRefresh
    );

    void setState(const DayViewData& data, bool isDark, bool startupEnabled);
    void showAnchoredTo(const RECT& anchorRect, HWND taskbarHwnd);
    void hideAnimated();
    void hideImmediate();

    // Renders the current popup card directly to a PNG file (for visual verification)
    bool renderToPng(const std::wstring& pngPath, float dpiScale = 1.5f);

private:
    enum class HitTarget {
        None,
        ThemeButton,
        StartupButton,
        RefreshButton
    };

    struct MeasuredEvent {
        IDWriteTextLayout* layout = nullptr;
        float height = 0.0f;
        bool isHoliday = false;
    };

    struct LayoutMetrics {
        float cardWidth = 356.0f;
        float cardHeight = 260.0f;
        float shadowLeft = 14.0f;
        float shadowRight = 14.0f;
        float shadowTop = 12.0f;
        float shadowBottom = 18.0f;
        float pointerHeight = 9.0f;
        float pointerWidth = 18.0f;
        bool pointerOnTop = false;
        float pointerOffsetX = 290.0f; // Relative to card left edge

        float cardX = 14.0f;
        float cardY = 12.0f;
        float totalWidth = 384.0f;
        float totalHeight = 299.0f;

        float divider1Y = 0.0f;
        float eventsTopY = 0.0f;
        float eventsViewHeight = 0.0f;
        float eventsContentHeight = 0.0f;
        float divider2Y = 0.0f;
        float footerTopY = 0.0f;
        float footerHeight = 48.0f;

        D2D1_RECT_F themeBtnRect{};
        D2D1_RECT_F startupBtnRect{};
        D2D1_RECT_F refreshBtnRect{};
    };

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT handleMessage(UINT msg, WPARAM wParam, LPARAM lParam);

    bool initGraphics();
    void releaseGraphics();
    void chooseBestPersianFont();
    void recreateTextFormats();
    void clearMeasuredEvents();

    void computeLayout(float dpiScale);
    bool ensureSurface(int pxWidth, int pxHeight);
    void renderCard(ID2D1RenderTarget* rt, float dpiScale);
    void redrawAndPresent(BYTE alpha);
    void updatePositionFromAnchor();

    HitTarget hitTest(float dipX, float dipY) const;
    void onAnimTick();

    HINSTANCE m_hInst = nullptr;
    HWND m_hwnd = nullptr;

    ID2D1Factory* m_d2dFactory = nullptr;
    IDWriteFactory* m_dwriteFactory = nullptr;
    ID2D1DCRenderTarget* m_dcTarget = nullptr;

    std::wstring m_fontFamily = L"Segoe UI";
    IDWriteTextFormat* m_fmtWeekday = nullptr;
    IDWriteTextFormat* m_fmtDate = nullptr;
    IDWriteTextFormat* m_fmtMonth = nullptr;
    IDWriteTextFormat* m_fmtBigDay = nullptr;
    IDWriteTextFormat* m_fmtBigDaySmall = nullptr;
    IDWriteTextFormat* m_fmtEvent = nullptr;
    IDWriteTextFormat* m_fmtFooter = nullptr;

    // Backing 32-bit premultiplied DIB for UpdateLayeredWindow
    HDC m_memDC = nullptr;
    HBITMAP m_dib = nullptr;
    HBITMAP m_oldBmp = nullptr;
    void* m_dibBits = nullptr;
    int m_surfW = 0;
    int m_surfH = 0;

    DayViewData m_data;
    bool m_isDark = false;
    bool m_startupEnabled = false;
    float m_dpiScale = 1.0f;
    float m_scrollY = 0.0f;
    LayoutMetrics m_layout;
    std::vector<MeasuredEvent> m_measuredEvents;

    RECT m_anchorRect{};
    HWND m_taskbarHwnd = nullptr;
    POINT m_winPos{ 0, 0 };
    bool m_visible = false;
    bool m_hiding = false;
    float m_alpha = 0.0f;
    ULONGLONG m_animStartTick = 0;
    HitTarget m_hovered = HitTarget::None;

    std::function<void()> m_onToggleTheme;
    std::function<void()> m_onToggleStartup;
    std::function<void()> m_onRefresh;

    static constexpr UINT_PTR kTimerAnim = 1;
};
