#pragma once
#include "time_ir.h"
#include "weather.h"
#include "settings.h"
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <functional>
#include <string>
#include <vector>

enum class PopupTab {
    Calendar = 0,
    Holidays = 1,
    Weather  = 2
};

class PopupWindow {
public:
    PopupWindow();
    ~PopupWindow();

    bool create(HINSTANCE hInst);
    void destroy();

    HWND hwnd() const { return m_hwnd; }
    bool isVisible() const { return m_visible; }
    bool isCursorInside(POINT screenPt) const;
    PopupTab activeTab() const { return m_activeTab; }
    void setActiveTab(PopupTab tab);

    void setCallbacks(
        std::function<void()> onToggleTheme,
        std::function<void()> onToggleStartup,
        std::function<void()> onRefresh,
        std::function<void(POINT screenPt)> onSelectCity,
        std::function<void(PopupTab)> onTabChanged,
        std::function<void(int dayDelta)> onDayNavigate
    );

    void setState(
        const DayViewData& data,
        const AnnualHolidaysData& annual,
        const WeatherViewData& weather,
        VisualTheme theme,
        bool startupEnabled,
        bool showHijri
    );
    void setSelectedHolidayMonth(int month);
    void showAnchoredTo(const RECT& anchorRect, HWND taskbarHwnd);
    void hideAnimated();
    void hideImmediate();

    // Renders the current popup card directly to a PNG file (for visual verification)
    bool renderToPng(const std::wstring& pngPath, float dpiScale = 1.5f);
    // Renders Liquid Glass card composited over a synthetic colorful wallpaper backdrop
    bool renderGlassPreviewToPng(const std::wstring& pngPath, bool darkWallpaper, float dpiScale = 2.0f);

private:
    enum class HitTarget {
        None,
        TabCalendar,
        TabHolidays,
        TabWeather,
        HolidayMonth,
        CityButton,
        PrevDayButton,
        NextDayButton,
        TodayButton,
        ThemeButton,
        StartupButton,
        RefreshButton
    };

    struct MeasuredEvent {
        IDWriteTextLayout* layout = nullptr;
        float height = 0.0f;
        bool isHoliday = false;
        int dayNum = 0;
        std::wstring subtitle;
    };

    struct LayoutMetrics {
        float cardWidth = 368.0f;
        float cardHeight = 260.0f;
        float shadowLeft = 14.0f;
        float shadowRight = 14.0f;
        float shadowTop = 12.0f;
        float shadowBottom = 18.0f;
        float pointerHeight = 9.0f;
        float pointerWidth = 18.0f;
        bool pointerOnTop = false;
        float pointerOffsetX = 296.0f; // Relative to card left edge

        float cardX = 14.0f;
        float cardY = 12.0f;
        float totalWidth = 390.0f;
        float totalHeight = 299.0f;

        float divider1Y = 0.0f;
        float bodyTopY = 0.0f;
        float bodyViewHeight = 0.0f;
        float bodyContentHeight = 0.0f;
        float calInfoTopY = 0.0f;
        float divider2Y = 0.0f;
        float footerTopY = 0.0f;
        float footerHeight = 48.0f;

        D2D1_RECT_F tabPillRect{};
        D2D1_RECT_F tabCalRect{};
        D2D1_RECT_F tabHolidaysRect{};
        D2D1_RECT_F tabWeatherRect{};
        D2D1_RECT_F monthBtnRects[12]{};
        D2D1_RECT_F cityBtnRect{};
        D2D1_RECT_F prevDayBtnRect{};
        D2D1_RECT_F nextDayBtnRect{};
        D2D1_RECT_F todayBtnRect{};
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
    void captureDesktopBackdrop();
    void generateSyntheticBackdrop(int pxW, int pxH, bool darkWallpaper);
    ID2D1Bitmap* buildLiquidGlassBitmap(ID2D1RenderTarget* rt, float dpiScale);
    bool isEffectiveDark() const;
    void renderCard(ID2D1RenderTarget* rt, float dpiScale);
    void renderCalendarBody(ID2D1RenderTarget* rt);
    void renderHolidaysBody(ID2D1RenderTarget* rt);
    void renderWeatherBody(ID2D1RenderTarget* rt);
    void redrawAndPresent(BYTE alpha);
    void updatePositionFromAnchor();

    HitTarget hitTest(float dipX, float dipY, int& outMonthIdx) const;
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
    IDWriteTextFormat* m_fmtTab = nullptr;
    IDWriteTextFormat* m_fmtBigTemp = nullptr;
    IDWriteTextFormat* m_fmtSmall = nullptr;
    IDWriteTextFormat* m_fmtSmallBold = nullptr;
    IDWriteTextFormat* m_fmtSmallCenter = nullptr;

    // Backing 32-bit premultiplied DIB for UpdateLayeredWindow
    HDC m_memDC = nullptr;
    HBITMAP m_dib = nullptr;
    HBITMAP m_oldBmp = nullptr;
    void* m_dibBits = nullptr;
    int m_surfW = 0;
    int m_surfH = 0;

    DayViewData m_data;
    AnnualHolidaysData m_annual;
    WeatherViewData m_weather;
    PopupTab m_activeTab = PopupTab::Calendar;
    int m_selectedHolidayMonth = 0; // 1..12 (0 = auto current month)
    int m_hoveredMonthIdx = -1;     // 0..11
    VisualTheme m_theme = VisualTheme::Light;
    bool m_startupEnabled = false;
    bool m_showHijri = false;

    // Captured desktop backdrop for Liquid Glass refraction/blur
    std::vector<uint8_t> m_backdropBgra;
    int m_backdropW = 0;
    int m_backdropH = 0;
    POINT m_backdropOrigin{ 0, 0 };
    bool m_hasBackdrop = false;
    float m_backdropLuma = 0.25f;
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
    std::function<void(POINT screenPt)> m_onSelectCity;
    std::function<void(PopupTab)> m_onTabChanged;
    std::function<void(int dayDelta)> m_onDayNavigate;

    static constexpr UINT_PTR kTimerAnim = 1;
};
