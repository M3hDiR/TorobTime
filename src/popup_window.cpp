#include "popup_window.h"
#include "calendar.h"
#include <wincodec.h>
#include <shellscalingapi.h>
#include <dwmapi.h>
#include <windowsx.h>
#include <algorithm>
#include <cmath>
#include <cstring>

#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "shcore.lib")
#pragma comment(lib, "dwmapi.lib")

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
    D2D1_COLOR_F tabTrackBg;
    D2D1_COLOR_F tabActiveBg;
    D2D1_COLOR_F tabActiveBorder;
    D2D1_COLOR_F todayRowBg;
    D2D1_COLOR_F rangeTrackBg;
    D2D1_COLOR_F scrollThumb;
    float shadowOpacity;
};

D2D1_COLOR_F rgb(uint8_t r, uint8_t g, uint8_t b, float a = 1.0f) {
    return D2D1::ColorF(r / 255.0f, g / 255.0f, b / 255.0f, a);
}

ThemePalette getPalette(VisualTheme theme, bool darkBackdrop) {
    if (theme == VisualTheme::LiquidGlass) {
        if (darkBackdrop) {
            // Apple Liquid Glass over dark/vivid wallpaper
            return ThemePalette{
                rgb(24,  28,  38,  0.42f), // cardBg tint
                rgb(255, 255, 255, 0.55f), // cardBorder
                rgb(255, 255, 255, 0.22f), // divider
                rgb(255, 255, 255, 0.98f), // textPrimary
                rgb(240, 245, 255, 0.86f), // textSecondary
                rgb(218, 226, 240, 0.68f), // textMuted
                rgb(112, 206, 255, 1.00f), // accent (luminous iOS sky-glass blue)
                rgb(255, 126, 118, 1.00f), // holiday
                rgb(255, 255, 255, 0.16f), // btnHoverBg
                rgb(255, 255, 255, 0.18f), // pillActiveBg
                rgb(255, 255, 255, 0.42f), // pillActiveBorder
                rgb(16,  20,  28,  0.34f), // tabTrackBg
                rgb(255, 255, 255, 0.24f), // tabActiveBg
                rgb(255, 255, 255, 0.52f), // tabActiveBorder
                rgb(255, 255, 255, 0.12f), // todayRowBg
                rgb(255, 255, 255, 0.22f), // rangeTrackBg
                rgb(255, 255, 255, 0.45f), // scrollThumb
                0.36f
            };
        } else {
            // Apple Liquid Glass over bright/light wallpaper
            return ThemePalette{
                rgb(255, 255, 255, 0.46f), // cardBg tint
                rgb(255, 255, 255, 0.82f), // cardBorder
                rgb(20,  28,  42,  0.14f), // divider
                rgb(18,  22,  30,  0.96f), // textPrimary
                rgb(36,  44,  58,  0.84f), // textSecondary
                rgb(68,  78,  96,  0.72f), // textMuted
                rgb(0,   113, 227, 1.00f), // accent (Apple vibrant sapphire)
                rgb(214, 48,  42,  1.00f), // holiday
                rgb(255, 255, 255, 0.42f), // btnHoverBg
                rgb(255, 255, 255, 0.54f), // pillActiveBg
                rgb(255, 255, 255, 0.86f), // pillActiveBorder
                rgb(20,  30,  48,  0.10f), // tabTrackBg
                rgb(255, 255, 255, 0.72f), // tabActiveBg
                rgb(255, 255, 255, 0.92f), // tabActiveBorder
                rgb(255, 255, 255, 0.34f), // todayRowBg
                rgb(20,  30,  48,  0.16f), // rangeTrackBg
                rgb(30,  40,  58,  0.34f), // scrollThumb
                0.20f
            };
        }
    }
    if (theme == VisualTheme::Light) {
        return ThemePalette{
            rgb(250, 248, 242),       // cardBg (#FAF8F2)
            rgb(228, 223, 212),       // cardBorder
            rgb(233, 229, 220),       // divider
            rgb(44,  41,  36),        // textPrimary
            rgb(74,  70,  63),        // textSecondary
            rgb(138, 132, 122),       // textMuted
            rgb(176, 124, 74),        // accent (#B07C4A)
            rgb(196, 69,  58),        // holiday
            rgb(239, 234, 223),       // btnHoverBg
            rgb(242, 232, 220),       // pillActiveBg
            rgb(209, 174, 138),       // pillActiveBorder
            rgb(238, 234, 225),       // tabTrackBg
            rgb(252, 250, 246),       // tabActiveBg
            rgb(220, 214, 202),       // tabActiveBorder
            rgb(243, 238, 229),       // todayRowBg
            rgb(229, 224, 214),       // rangeTrackBg
            rgb(186, 175, 160, 0.9f), // scrollThumb
            0.16f
        };
    } else {
        return ThemePalette{
            rgb(31,  30,  28),        // cardBg (#1F1E1C)
            rgb(56,  53,  48),        // cardBorder
            rgb(51,  48,  44),        // divider
            rgb(242, 239, 233),       // textPrimary
            rgb(206, 200, 190),       // textSecondary
            rgb(142, 136, 126),       // textMuted
            rgb(212, 161, 110),       // accent (#D4A16E)
            rgb(232, 113, 102),       // holiday
            rgb(47,  45,  41),        // btnHoverBg
            rgb(54,  44,  33),        // pillActiveBg
            rgb(138, 104, 68),        // pillActiveBorder
            rgb(43,  41,  37),        // tabTrackBg
            rgb(62,  58,  52),        // tabActiveBg
            rgb(84,  78,  70),        // tabActiveBorder
            rgb(40,  38,  34),        // todayRowBg
            rgb(58,  55,  50),        // rangeTrackBg
            rgb(108, 100, 90, 0.9f),  // scrollThumb
            0.34f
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

std::wstring formatTempFa(double tempC) {
    int rounded = static_cast<int>(std::lround(tempC));
    if (rounded < 0) {
        return L"\u200E-" + Calendar::toPersianInt(-rounded) + L"°\u200E";
    }
    return L"\u200E" + Calendar::toPersianInt(rounded) + L"°\u200E";
}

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

    float minTip = left + r + halfPW + 6.0f;
    float maxTip = right - r - halfPW - 6.0f;
    float tipX = std::clamp(pointerTipX, minTip, maxTip);

    sink->BeginFigure(D2D1::Point2F(left + r, top), D2D1_FIGURE_BEGIN_FILLED);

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

    sink->AddLine(D2D1::Point2F(right, bottom - r));
    sink->AddArc(D2D1::ArcSegment(
        D2D1::Point2F(right - r, bottom),
        D2D1::SizeF(r, r), 0.0f, D2D1_SWEEP_DIRECTION_CLOCKWISE, D2D1_ARC_SIZE_SMALL
    ));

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

void drawMoonIcon(ID2D1RenderTarget* rt, ID2D1Brush* brush, float cx, float cy, float radius) {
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

void drawGlassDropletIcon(ID2D1RenderTarget* rt, ID2D1Brush* brush, float cx, float cy, float radius) {
    ID2D1Factory* factory = nullptr;
    rt->GetFactory(&factory);
    if (!factory) return;

    ID2D1PathGeometry* geo = nullptr;
    if (SUCCEEDED(factory->CreatePathGeometry(&geo)) && geo) {
        ID2D1GeometrySink* sink = nullptr;
        if (SUCCEEDED(geo->Open(&sink)) && sink) {
            float r = radius;
            D2D1_POINT_2F topPt = D2D1::Point2F(cx, cy - r * 1.10f);
            D2D1_POINT_2F rightPt = D2D1::Point2F(cx + r * 0.78f, cy + r * 0.25f);
            D2D1_POINT_2F leftPt = D2D1::Point2F(cx - r * 0.78f, cy + r * 0.25f);
            sink->BeginFigure(topPt, D2D1_FIGURE_BEGIN_FILLED);
            sink->AddBezier(D2D1::BezierSegment(
                D2D1::Point2F(cx + r * 0.35f, cy - r * 0.55f),
                D2D1::Point2F(cx + r * 0.84f, cy - r * 0.10f),
                rightPt
            ));
            sink->AddArc(D2D1::ArcSegment(
                leftPt, D2D1::SizeF(r * 0.78f, r * 0.78f),
                0.0f, D2D1_SWEEP_DIRECTION_CLOCKWISE, D2D1_ARC_SIZE_SMALL
            ));
            sink->AddBezier(D2D1::BezierSegment(
                D2D1::Point2F(cx - r * 0.84f, cy - r * 0.10f),
                D2D1::Point2F(cx - r * 0.35f, cy - r * 0.55f),
                topPt
            ));
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            sink->Close();
            sink->Release();
            rt->DrawGeometry(geo, brush, 1.45f);

            // Inner specular glint dot inside the droplet
            rt->FillEllipse(
                D2D1::Ellipse(D2D1::Point2F(cx - r * 0.22f, cy + r * 0.22f), r * 0.18f, r * 0.26f),
                brush
            );
        }
        geo->Release();
    }
    factory->Release();
}

// Fast O(1)-per-pixel separable box blur (3 passes approximate Gaussian blur smoothly)
void boxBlurChannel(const std::vector<uint8_t>& src, std::vector<uint8_t>& tmp, std::vector<uint8_t>& dst, int w, int h, int radius) {
    if (radius < 1 || w <= 0 || h <= 0) {
        dst = src;
        return;
    }
    const int win = 2 * radius + 1;
    // Horizontal pass
    for (int y = 0; y < h; ++y) {
        const uint8_t* row = &src[y * w * 4];
        uint8_t* out = &tmp[y * w * 4];
        int sumB = 0, sumG = 0, sumR = 0;
        for (int k = -radius; k <= radius; ++k) {
            int cx = std::clamp(k, 0, w - 1) * 4;
            sumB += row[cx + 0];
            sumG += row[cx + 1];
            sumR += row[cx + 2];
        }
        for (int x = 0; x < w; ++x) {
            out[x * 4 + 0] = static_cast<uint8_t>(sumB / win);
            out[x * 4 + 1] = static_cast<uint8_t>(sumG / win);
            out[x * 4 + 2] = static_cast<uint8_t>(sumR / win);
            out[x * 4 + 3] = 255;

            int xSub = std::clamp(x - radius, 0, w - 1) * 4;
            int xAdd = std::clamp(x + radius + 1, 0, w - 1) * 4;
            sumB += row[xAdd + 0] - row[xSub + 0];
            sumG += row[xAdd + 1] - row[xSub + 1];
            sumR += row[xAdd + 2] - row[xSub + 2];
        }
    }
    // Vertical pass
    for (int x = 0; x < w; ++x) {
        int sumB = 0, sumG = 0, sumR = 0;
        for (int k = -radius; k <= radius; ++k) {
            int cy = std::clamp(k, 0, h - 1);
            int idx = (cy * w + x) * 4;
            sumB += tmp[idx + 0];
            sumG += tmp[idx + 1];
            sumR += tmp[idx + 2];
        }
        for (int y = 0; y < h; ++y) {
            int oidx = (y * w + x) * 4;
            dst[oidx + 0] = static_cast<uint8_t>(sumB / win);
            dst[oidx + 1] = static_cast<uint8_t>(sumG / win);
            dst[oidx + 2] = static_cast<uint8_t>(sumR / win);
            dst[oidx + 3] = 255;

            int ySub = std::clamp(y - radius, 0, h - 1);
            int yAdd = std::clamp(y + radius + 1, 0, h - 1);
            int iSub = (ySub * w + x) * 4;
            int iAdd = (yAdd * w + x) * 4;
            sumB += tmp[iAdd + 0] - tmp[iSub + 0];
            sumG += tmp[iAdd + 1] - tmp[iSub + 1];
            sumR += tmp[iAdd + 2] - tmp[iSub + 2];
        }
    }
}

void drawSunIcon(ID2D1RenderTarget* rt, ID2D1Brush* brush, float cx, float cy, float radius, float rayStroke = 1.4f) {
    float coreR = radius * 0.48f;
    rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), coreR, coreR), brush);
    float innerR = radius * 0.72f;
    float outerR = radius * 1.02f;
    for (int i = 0; i < 8; ++i) {
        float ang = i * 3.14159265f / 4.0f;
        float cs = std::cos(ang);
        float sn = std::sin(ang);
        rt->DrawLine(
            D2D1::Point2F(cx + cs * innerR, cy + sn * innerR),
            D2D1::Point2F(cx + cs * outerR, cy + sn * outerR),
            brush, rayStroke
        );
    }
}

void drawCloudShape(ID2D1RenderTarget* rt, ID2D1Brush* brush, float cx, float cy, float s) {
    // Cozy balanced cloud composed of 3 circles + rounded base
    rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx - s * 0.26f, cy + s * 0.06f), s * 0.23f, s * 0.23f), brush);
    rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx + s * 0.27f, cy + s * 0.09f), s * 0.20f, s * 0.20f), brush);
    rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx - s * 0.01f, cy - s * 0.07f), s * 0.28f, s * 0.27f), brush);
    rt->FillRoundedRectangle(
        D2D1::RoundedRect(D2D1::RectF(cx - s * 0.36f, cy + s * 0.05f, cx + s * 0.36f, cy + s * 0.29f), s * 0.12f, s * 0.12f),
        brush
    );
}

void drawWeatherIcon(ID2D1RenderTarget* rt, WeatherIconKind kind, float cx, float cy, float size, bool isDark) {
    ID2D1SolidColorBrush* sunBrush = nullptr;
    ID2D1SolidColorBrush* moonBrush = nullptr;
    ID2D1SolidColorBrush* cloudBrush = nullptr;
    ID2D1SolidColorBrush* cloudBackBrush = nullptr;
    ID2D1SolidColorBrush* rainBrush = nullptr;
    ID2D1SolidColorBrush* snowBrush = nullptr;
    ID2D1SolidColorBrush* boltBrush = nullptr;
    ID2D1SolidColorBrush* fogBrush = nullptr;

    rt->CreateSolidColorBrush(isDark ? rgb(245, 190, 78)  : rgb(232, 162, 42),  &sunBrush);
    rt->CreateSolidColorBrush(isDark ? rgb(216, 184, 118) : rgb(176, 134, 72),  &moonBrush);
    rt->CreateSolidColorBrush(isDark ? rgb(198, 206, 216) : rgb(156, 166, 178), &cloudBrush);
    rt->CreateSolidColorBrush(isDark ? rgb(146, 155, 166) : rgb(186, 195, 206), &cloudBackBrush);
    rt->CreateSolidColorBrush(isDark ? rgb(104, 178, 248) : rgb(62,  140, 218), &rainBrush);
    rt->CreateSolidColorBrush(isDark ? rgb(174, 218, 255) : rgb(102, 174, 232), &snowBrush);
    rt->CreateSolidColorBrush(isDark ? rgb(252, 206, 74)  : rgb(232, 168, 26),  &boltBrush);
    rt->CreateSolidColorBrush(isDark ? rgb(164, 172, 182) : rgb(148, 156, 166), &fogBrush);

    float stroke = std::max(1.25f, size * 0.062f);

    switch (kind) {
        case WeatherIconKind::Sun:
            if (sunBrush) drawSunIcon(rt, sunBrush, cx, cy, size * 0.42f, stroke);
            break;

        case WeatherIconKind::Moon:
            if (moonBrush) drawMoonIcon(rt, moonBrush, cx, cy, size * 0.36f);
            break;

        case WeatherIconKind::PartlyCloudyDay:
            if (sunBrush) drawSunIcon(rt, sunBrush, cx + size * 0.16f, cy - size * 0.14f, size * 0.28f, stroke * 0.85f);
            if (cloudBrush) drawCloudShape(rt, cloudBrush, cx - size * 0.05f, cy + size * 0.10f, size * 0.86f);
            break;

        case WeatherIconKind::PartlyCloudyNight:
            if (moonBrush) drawMoonIcon(rt, moonBrush, cx + size * 0.17f, cy - size * 0.14f, size * 0.24f);
            if (cloudBrush) drawCloudShape(rt, cloudBrush, cx - size * 0.05f, cy + size * 0.10f, size * 0.86f);
            break;

        case WeatherIconKind::Cloudy:
            if (cloudBackBrush) drawCloudShape(rt, cloudBackBrush, cx + size * 0.12f, cy - size * 0.09f, size * 0.72f);
            if (cloudBrush) drawCloudShape(rt, cloudBrush, cx - size * 0.05f, cy + size * 0.08f, size * 0.88f);
            break;

        case WeatherIconKind::Fog:
            if (cloudBrush) drawCloudShape(rt, cloudBrush, cx, cy - size * 0.09f, size * 0.80f);
            if (fogBrush) {
                float y1 = cy + size * 0.24f;
                float y2 = cy + size * 0.37f;
                rt->DrawLine(D2D1::Point2F(cx - size * 0.32f, y1), D2D1::Point2F(cx + size * 0.32f, y1), fogBrush, stroke);
                rt->DrawLine(D2D1::Point2F(cx - size * 0.22f, y2), D2D1::Point2F(cx + size * 0.24f, y2), fogBrush, stroke);
            }
            break;

        case WeatherIconKind::Drizzle:
            if (cloudBrush) drawCloudShape(rt, cloudBrush, cx, cy - size * 0.10f, size * 0.84f);
            if (rainBrush) {
                float r = std::max(1.2f, size * 0.048f);
                rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx - size * 0.18f, cy + size * 0.27f), r, r * 1.3f), rainBrush);
                rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx + size * 0.02f, cy + size * 0.33f), r, r * 1.3f), rainBrush);
                rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx + size * 0.20f, cy + size * 0.27f), r, r * 1.3f), rainBrush);
            }
            break;

        case WeatherIconKind::Rain:
            if (cloudBrush) drawCloudShape(rt, cloudBrush, cx, cy - size * 0.12f, size * 0.86f);
            if (rainBrush) {
                float xs[3] = { -0.20f, 0.0f, 0.20f };
                float ys[3] = { 0.22f, 0.26f, 0.22f };
                for (int i = 0; i < 3; ++i) {
                    float x0 = cx + size * xs[i];
                    float y0 = cy + size * ys[i];
                    rt->DrawLine(D2D1::Point2F(x0, y0), D2D1::Point2F(x0 - size * 0.07f, y0 + size * 0.18f), rainBrush, stroke);
                }
            }
            break;

        case WeatherIconKind::Snow:
            if (cloudBrush) drawCloudShape(rt, cloudBrush, cx, cy - size * 0.12f, size * 0.84f);
            if (snowBrush) {
                float r = std::max(1.4f, size * 0.055f);
                rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx - size * 0.20f, cy + size * 0.26f), r, r), snowBrush);
                rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx,                 cy + size * 0.34f), r, r), snowBrush);
                rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx + size * 0.20f, cy + size * 0.26f), r, r), snowBrush);
            }
            break;

        case WeatherIconKind::Storm:
            if (cloudBrush) drawCloudShape(rt, cloudBrush, cx, cy - size * 0.13f, size * 0.86f);
            if (boltBrush) {
                float bx = cx;
                float by = cy + size * 0.12f;
                rt->DrawLine(D2D1::Point2F(bx + size * 0.05f, by), D2D1::Point2F(bx - size * 0.07f, by + size * 0.15f), boltBrush, stroke * 1.15f);
                rt->DrawLine(D2D1::Point2F(bx - size * 0.07f, by + size * 0.15f), D2D1::Point2F(bx + size * 0.04f, by + size * 0.15f), boltBrush, stroke * 1.15f);
                rt->DrawLine(D2D1::Point2F(bx + size * 0.04f, by + size * 0.15f), D2D1::Point2F(bx - size * 0.06f, by + size * 0.32f), boltBrush, stroke * 1.15f);
            }
            if (rainBrush) {
                rt->DrawLine(D2D1::Point2F(cx - size * 0.23f, cy + size * 0.22f), D2D1::Point2F(cx - size * 0.29f, cy + size * 0.36f), rainBrush, stroke * 0.9f);
                rt->DrawLine(D2D1::Point2F(cx + size * 0.23f, cy + size * 0.22f), D2D1::Point2F(cx + size * 0.17f, cy + size * 0.36f), rainBrush, stroke * 0.9f);
            }
            break;
    }

    safeRelease(sunBrush);
    safeRelease(moonBrush);
    safeRelease(cloudBrush);
    safeRelease(cloudBackBrush);
    safeRelease(rainBrush);
    safeRelease(snowBrush);
    safeRelease(boltBrush);
    safeRelease(fogBrush);
}

void drawCheckBoxIcon(ID2D1RenderTarget* rt, ID2D1Brush* accentBrush, ID2D1Brush* mutedBrush, float cx, float cy, float size, bool checked) {
    float half = size * 0.5f;
    D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(
        D2D1::RectF(cx - half, cy - half, cx + half, cy + half),
        3.2f, 3.2f
    );
    if (checked) {
        rt->FillRoundedRectangle(rr, accentBrush);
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

void drawChevronIcon(ID2D1RenderTarget* rt, ID2D1Brush* brush, float cx, float cy, float size, bool pointRight) {
    float dx = pointRight ? size * 0.34f : -size * 0.34f;
    float dy = size * 0.48f;
    rt->DrawLine(
        D2D1::Point2F(cx - dx, cy - dy),
        D2D1::Point2F(cx + dx, cy),
        brush, 1.55f
    );
    rt->DrawLine(
        D2D1::Point2F(cx + dx, cy),
        D2D1::Point2F(cx - dx, cy + dy),
        brush, 1.55f
    );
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
    safeRelease(m_fmtTab);
    safeRelease(m_fmtBigTemp);
    safeRelease(m_fmtSmall);
    safeRelease(m_fmtSmallBold);
    safeRelease(m_fmtSmallCenter);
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
    safeRelease(m_fmtTab);
    safeRelease(m_fmtBigTemp);
    safeRelease(m_fmtSmall);
    safeRelease(m_fmtSmallBold);
    safeRelease(m_fmtSmallCenter);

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

    m_fmtWeekday     = makeFmt(18.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_TEXT_ALIGNMENT_LEADING, true);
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

    m_fmtFooter      = makeFmt(12.2f, DWRITE_FONT_WEIGHT_MEDIUM,    DWRITE_TEXT_ALIGNMENT_CENTER,  true);
    m_fmtTab         = makeFmt(11.6f, DWRITE_FONT_WEIGHT_MEDIUM,    DWRITE_TEXT_ALIGNMENT_CENTER,  true);
    m_fmtBigTemp     = makeFmt(38.0f, DWRITE_FONT_WEIGHT_BOLD,      DWRITE_TEXT_ALIGNMENT_LEADING, true);
    m_fmtSmall       = makeFmt(11.8f, DWRITE_FONT_WEIGHT_NORMAL,    DWRITE_TEXT_ALIGNMENT_LEADING, true);
    m_fmtSmallBold   = makeFmt(12.2f, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_TEXT_ALIGNMENT_LEADING, true);
    m_fmtSmallCenter = makeFmt(11.8f, DWRITE_FONT_WEIGHT_MEDIUM,    DWRITE_TEXT_ALIGNMENT_CENTER,  true);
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
    std::function<void()> onRefresh,
    std::function<void(POINT screenPt)> onSelectCity,
    std::function<void(PopupTab)> onTabChanged,
    std::function<void(int dayDelta)> onDayNavigate
) {
    m_onToggleTheme = std::move(onToggleTheme);
    m_onToggleStartup = std::move(onToggleStartup);
    m_onRefresh = std::move(onRefresh);
    m_onSelectCity = std::move(onSelectCity);
    m_onTabChanged = std::move(onTabChanged);
    m_onDayNavigate = std::move(onDayNavigate);
}

void PopupWindow::setActiveTab(PopupTab tab) {
    if (m_activeTab == tab) return;
    m_activeTab = tab;
    m_scrollY = 0.0f;
    if (m_visible && m_hwnd) {
        updatePositionFromAnchor();
        redrawAndPresent(static_cast<BYTE>(std::clamp(m_alpha, 0.0f, 1.0f) * 255.0f));
    }
}

void PopupWindow::setSelectedHolidayMonth(int month) {
    if (month < 1 || month > 12) return;
    if (m_selectedHolidayMonth == month) return;
    m_selectedHolidayMonth = month;
    m_scrollY = 0.0f;
    if (m_visible && m_hwnd) {
        updatePositionFromAnchor();
        redrawAndPresent(static_cast<BYTE>(std::clamp(m_alpha, 0.0f, 1.0f) * 255.0f));
    }
}

bool PopupWindow::isEffectiveDark() const {
    if (m_theme == VisualTheme::Dark) return true;
    if (m_theme == VisualTheme::Light) return false;
    return m_backdropLuma < 0.50f;
}

void PopupWindow::setState(
    const DayViewData& data,
    const AnnualHolidaysData& annual,
    const WeatherViewData& weather,
    VisualTheme theme,
    bool startupEnabled,
    bool showHijri
) {
    bool dayChanged = (m_data.info.jalali.day != data.info.jalali.day ||
                       m_data.info.jalali.month != data.info.jalali.month ||
                       m_data.events.size() != data.events.size());
    bool switchedToGlass = (theme == VisualTheme::LiquidGlass && m_theme != VisualTheme::LiquidGlass);
    m_data = data;
    m_annual = annual;
    m_weather = weather;
    m_theme = theme;
    m_startupEnabled = startupEnabled;
    m_showHijri = showHijri;
    if (m_selectedHolidayMonth < 1 || m_selectedHolidayMonth > 12) {
        int curM = Calendar::getLocalToday().jalali.month;
        m_selectedHolidayMonth = (curM >= 1 && curM <= 12) ? curM : 1;
    }
    if (dayChanged && m_activeTab == PopupTab::Calendar) {
        m_scrollY = 0.0f;
    }

    if (m_visible && m_hwnd) {
        updatePositionFromAnchor();
        if (switchedToGlass || (m_theme == VisualTheme::LiquidGlass && !m_hasBackdrop)) {
            ShowWindow(m_hwnd, SW_HIDE);
            DwmFlush();
            captureDesktopBackdrop();
            redrawAndPresent(static_cast<BYTE>(std::clamp(m_alpha, 0.0f, 1.0f) * 255.0f));
            SetWindowPos(m_hwnd, HWND_TOPMOST, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        } else {
            redrawAndPresent(static_cast<BYTE>(std::clamp(m_alpha, 0.0f, 1.0f) * 255.0f));
        }
    }
}

void PopupWindow::computeLayout(float dpiScale) {
    m_dpiScale = dpiScale;
    clearMeasuredEvents();

    LayoutMetrics& L = m_layout;
    L.cardWidth = 368.0f;
    L.shadowLeft = 14.0f;
    L.shadowRight = 14.0f;
    L.shadowTop = L.pointerOnTop ? 18.0f : 12.0f;
    L.shadowBottom = L.pointerOnTop ? 14.0f : 18.0f;
    L.pointerHeight = 9.0f;
    L.pointerWidth = 18.0f;

    L.cardX = L.shadowLeft;
    L.cardY = L.shadowTop + (L.pointerOnTop ? L.pointerHeight : 0.0f);

    const float padX = 22.0f;

    // Top-left 3-tab segmented switcher pill (RTL order: تقویم | تعطیلات | آب‌وهوا)
    float pillW = 186.0f;
    float pillH = 26.0f;
    L.tabPillRect = D2D1::RectF(
        L.cardX + padX - 2.0f,
        L.cardY + 17.0f,
        L.cardX + padX - 2.0f + pillW,
        L.cardY + 17.0f + pillH
    );
    float segW = pillW / 3.0f;
    // Leftmost = Weather, Middle = Holidays, Rightmost = Calendar
    L.tabWeatherRect  = D2D1::RectF(L.tabPillRect.left,              L.tabPillRect.top, L.tabPillRect.left + segW,        L.tabPillRect.bottom);
    L.tabHolidaysRect = D2D1::RectF(L.tabPillRect.left + segW,       L.tabPillRect.top, L.tabPillRect.left + segW * 2.0f, L.tabPillRect.bottom);
    L.tabCalRect      = D2D1::RectF(L.tabPillRect.left + segW * 2.0f,L.tabPillRect.top, L.tabPillRect.right,              L.tabPillRect.bottom);

    // City selector button (active only in Weather tab, top-right)
    L.cityBtnRect = D2D1::RectF(
        L.cardX + L.cardWidth - padX - 116.0f,
        L.cardY + 15.0f,
        L.cardX + L.cardWidth - padX + 4.0f,
        L.cardY + 45.0f
    );

    if (m_activeTab == PopupTab::Calendar) {
        // Variable-height Events section on TOP (so changing days grows/shrinks upward)
        // and fixed-height Date + Yesterday/Today/Tomorrow section on BOTTOM (buttons stay locked in place!).
        const float topBarHeight = 52.0f;
        L.bodyTopY = L.cardY + topBarHeight;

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
        } else if (m_data.isOutsideSyncedMonth) {
            items.push_back({ L"مناسبت‌ها فقط برای ماه جاری همگام‌سازی شده‌اند.", false });
        } else if (m_data.hasSyncedDataForToday) {
            items.push_back({
                m_data.dayOffset == 0 ? L"مناسبتی برای امروز ثبت نشده است." : L"مناسبتی برای این روز ثبت نشده است.",
                false
            });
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
            m_measuredEvents.push_back({ tl, h, items[i].second, 0, L"" });
            contentH += h;
            if (i + 1 < items.size()) contentH += itemGap;
        }

        L.bodyContentHeight = contentH;
        L.bodyViewHeight = std::clamp(contentH, 42.0f, 200.0f);

        L.divider1Y = L.bodyTopY + L.bodyViewHeight + 13.0f;
        L.calInfoTopY = L.divider1Y + 10.0f;

        // Fixed-height bottom calendar date info + Yesterday/Today/Tomorrow navigation strip
        const float calInfoHeight = m_showHijri ? 162.0f : 136.0f;
        float navY = L.calInfoTopY + (m_showHijri ? 126.0f : 100.0f);
        float navH = 27.0f;
        float sideBtnW = 76.0f;
        L.prevDayBtnRect = D2D1::RectF(
            L.cardX + L.cardWidth - padX - sideBtnW + 4.0f,
            navY,
            L.cardX + L.cardWidth - padX + 4.0f,
            navY + navH
        );
        L.nextDayBtnRect = D2D1::RectF(
            L.cardX + padX - 4.0f,
            navY,
            L.cardX + padX - 4.0f + sideBtnW,
            navY + navH
        );
        float centerX = L.cardX + L.cardWidth * 0.5f;
        float todayW = 104.0f;
        L.todayBtnRect = D2D1::RectF(
            centerX - todayW * 0.5f,
            navY,
            centerX + todayW * 0.5f,
            navY + navH
        );

        L.divider2Y = L.calInfoTopY + calInfoHeight;
    } else if (m_activeTab == PopupTab::Holidays) {
        // 2x6 compact month picker grid (RTL: Farvardin at top-right -> Esfand at bottom-left)
        const float gridLeft = L.cardX + padX;
        const float gridW = L.cardWidth - padX * 2.0f;
        const float gapX = 4.0f;
        const float gapY = 5.0f;
        const float cellW = (gridW - gapX * 5.0f) / 6.0f;
        const float cellH = 26.0f;
        const float gridTop = L.cardY + 54.0f;

        for (int m = 0; m < 12; ++m) {
            int row = m / 6;
            int colRtl = m % 6;        // 0 = rightmost (Farvardin/Mehr) .. 5 = leftmost (Shahrivar/Esfand)
            int colLtr = 5 - colRtl;
            float rx = gridLeft + colLtr * (cellW + gapX);
            float ry = gridTop + row * (cellH + gapY);
            L.monthBtnRects[m] = D2D1::RectF(rx, ry, rx + cellW, ry + cellH);
        }

        L.divider1Y = gridTop + cellH * 2.0f + gapY + 11.0f;
        L.bodyTopY = L.divider1Y + 34.0f; // leaves 34 DIP for selected month title + holiday count

        // Measure holidays for the selected month
        int selMonth = (m_selectedHolidayMonth >= 1 && m_selectedHolidayMonth <= 12) ? m_selectedHolidayMonth : 1;
        const float badgeCol = 40.0f;
        const float textMaxW = L.cardWidth - padX * 2.0f - badgeCol;

        float contentH = 0.0f;
        const float itemGap = 6.0f;
        for (const auto& ev : m_annual.holidays) {
            if (ev.jalaliMonth != selMonth) continue;
            IDWriteTextLayout* tl = nullptr;
            std::wstring titleFa = Calendar::toPersianDigits(ev.title);
            if (m_dwriteFactory && m_fmtEvent) {
                m_dwriteFactory->CreateTextLayout(
                    titleFa.c_str(),
                    static_cast<UINT32>(titleFa.size()),
                    m_fmtEvent,
                    textMaxW,
                    200.0f,
                    &tl
                );
            }
            float th = 19.0f;
            if (tl) {
                DWRITE_TEXT_METRICS tm{};
                if (SUCCEEDED(tl->GetMetrics(&tm))) {
                    th = std::ceil(tm.height);
                }
            }
            float rowH = std::max(36.0f, th + 14.0f);
            std::wstring wd = ev.dayTitle;
            if (wd.empty()) {
                int64_t jdn = Calendar::jalaliToJdn(ev.jalaliYear, ev.jalaliMonth, ev.jalaliDay);
                wd = Calendar::getPersianWeekday(static_cast<int>(((jdn + 1) % 7 + 7) % 7));
            }
            std::wstring sub = wd + L" " + Calendar::toPersianInt(ev.jalaliDay) + L" " + Calendar::getJalaliMonthName(ev.jalaliMonth);
            m_measuredEvents.push_back({ tl, rowH, true, ev.jalaliDay, sub });
            contentH += rowH + itemGap;
        }
        if (contentH > itemGap) contentH -= itemGap;

        // Fixed viewport height (196 DIP) so switching between months NEVER jumps any button
        // and months with up to 4 holidays (Khordad, Mordad, Esfand) fit without scrolling!
        L.bodyContentHeight = contentH;
        L.bodyViewHeight = 196.0f;
        L.divider2Y = L.bodyTopY + L.bodyViewHeight + 10.0f;
    } else {
        // Weather tab: Current weather hero + 8-day forecast (today through next week)
        const float headerHeight = 132.0f;
        L.divider1Y = L.cardY + headerHeight;
        L.bodyTopY = L.divider1Y + 10.0f;

        if (m_weather.valid && !m_weather.daily.empty()) {
            size_t rows = std::min<size_t>(m_weather.daily.size(), 8);
            L.bodyContentHeight = rows * 28.0f;
            L.bodyViewHeight = L.bodyContentHeight;
        } else {
            L.bodyContentHeight = 64.0f;
            L.bodyViewHeight = 64.0f;
        }
        L.divider2Y = L.bodyTopY + L.bodyViewHeight + 10.0f;
    }

    float maxScroll = std::max(0.0f, L.bodyContentHeight - L.bodyViewHeight);
    m_scrollY = std::clamp(m_scrollY, 0.0f, maxScroll);

    L.footerTopY = L.divider2Y;
    L.footerHeight = 48.0f;

    L.cardHeight = (L.footerTopY + L.footerHeight) - L.cardY;
    L.totalWidth = L.shadowLeft + L.cardWidth + L.shadowRight;
    L.totalHeight = L.shadowTop + L.cardHeight + L.pointerHeight + L.shadowBottom;

    // Interactive footer buttons
    float btnH = 28.0f;
    float btnY = L.footerTopY + (L.footerHeight - btnH) * 0.5f;

    float themeW = 100.0f;
    L.themeBtnRect = D2D1::RectF(
        L.cardX + L.cardWidth - padX - themeW + 6.0f,
        btnY,
        L.cardX + L.cardWidth - padX + 6.0f,
        btnY + btnH
    );

    float startupW = 122.0f;
    L.startupBtnRect = D2D1::RectF(
        L.cardX + padX - 6.0f,
        btnY,
        L.cardX + padX - 6.0f + startupW,
        btnY + btnH
    );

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

    m_layout.pointerOnTop = (m_anchorRect.top < (mon.top + mon.bottom) / 2);

    computeLayout(scale);

    int pxTotalW = static_cast<int>(std::ceil(m_layout.totalWidth * scale));
    int pxTotalH = static_cast<int>(std::ceil(m_layout.totalHeight * scale));
    int pxCardW  = static_cast<int>(std::round(m_layout.cardWidth * scale));
    int pxShadowL = static_cast<int>(std::round(m_layout.shadowLeft * scale));
    int pxShadowT = static_cast<int>(std::round(m_layout.shadowTop * scale));
    int pxShadowB = static_cast<int>(std::round(m_layout.shadowBottom * scale));

    int margin = static_cast<int>(std::round(10.0f * scale));
    int cardLeftPx = m_anchorRect.right - pxCardW + static_cast<int>(std::round(4.0f * scale));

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
        int tipY = m_anchorRect.top - gapPx;
        winY = tipY - (pxTotalH - pxShadowB);
    } else {
        int tipY = m_anchorRect.bottom + gapPx;
        winY = tipY - pxShadowT;
    }

    if (winY < mon.top) winY = mon.top;
    if (winY + pxTotalH > mon.bottom) winY = mon.bottom - pxTotalH;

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
    bmi.bmiHeader.biHeight = -pxHeight;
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

void PopupWindow::captureDesktopBackdrop() {
    m_hasBackdrop = false;
    int extraTop = static_cast<int>(std::ceil(260.0f * m_dpiScale));
    int extraSide = static_cast<int>(std::ceil(24.0f * m_dpiScale));

    int capX = m_winPos.x - extraSide;
    int capY = m_winPos.y - extraTop;
    int capW = m_surfW + extraSide * 2;
    int capH = m_surfH + extraTop + static_cast<int>(std::ceil(40.0f * m_dpiScale));
    if (capW <= 0 || capH <= 0) return;

    HDC screenDC = GetDC(nullptr);
    if (!screenDC) return;
    HDC memDC = CreateCompatibleDC(screenDC);
    if (!memDC) {
        ReleaseDC(nullptr, screenDC);
        return;
    }

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = capW;
    bmi.bmiHeader.biHeight = -capH;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(memDC, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (bmp && bits) {
        HBITMAP old = static_cast<HBITMAP>(SelectObject(memDC, bmp));
        if (BitBlt(memDC, 0, 0, capW, capH, screenDC, capX, capY, SRCCOPY)) {
            m_backdropW = capW;
            m_backdropH = capH;
            m_backdropOrigin = { capX, capY };
            m_backdropBgra.resize(static_cast<size_t>(capW) * capH * 4);
            std::memcpy(m_backdropBgra.data(), bits, m_backdropBgra.size());
            m_hasBackdrop = true;
        }
        SelectObject(memDC, old);
        DeleteObject(bmp);
    }

    DeleteDC(memDC);
    ReleaseDC(nullptr, screenDC);
}

void PopupWindow::generateSyntheticBackdrop(int pxW, int pxH, bool darkWallpaper) {
    m_backdropW = pxW;
    m_backdropH = pxH;
    m_backdropOrigin = { 0, 0 };
    m_winPos = { 0, 0 };
    m_backdropBgra.resize(static_cast<size_t>(pxW) * pxH * 4);

    // Rich macOS/iOS-style layered flowing color waves so Liquid Glass blur + refraction shines!
    for (int y = 0; y < pxH; ++y) {
        float ny = static_cast<float>(y) / std::max(1, pxH - 1);
        for (int x = 0; x < pxW; ++x) {
            float nx = static_cast<float>(x) / std::max(1, pxW - 1);
            float wave1 = 0.5f + 0.5f * std::sin(nx * 4.2f + ny * 2.6f);
            float wave2 = 0.5f + 0.5f * std::cos(nx * 2.8f - ny * 4.0f + 0.9f);
            float spot  = std::exp(-((nx - 0.72f) * (nx - 0.72f) + (ny - 0.28f) * (ny - 0.28f)) * 7.5f);
            float spot2 = std::exp(-((nx - 0.24f) * (nx - 0.24f) + (ny - 0.74f) * (ny - 0.74f)) * 6.5f);

            float r, g, b;
            if (darkWallpaper) {
                // Deep sapphire / indigo / violet / warm coral aurora (iOS 26 dark wallpaper style)
                r = 22.0f + wave1 * 48.0f + spot * 175.0f + spot2 * 30.0f;
                g = 34.0f + wave2 * 64.0f + spot * 68.0f  + spot2 * 138.0f;
                b = 76.0f + wave1 * 95.0f + spot * 128.0f + spot2 * 155.0f;
            } else {
                // Luminous pastel sky / cyan / peach / lavender (iOS 26 light wallpaper style)
                r = 192.0f + wave1 * 46.0f + spot * 48.0f - spot2 * 26.0f;
                g = 212.0f + wave2 * 32.0f - spot * 18.0f + spot2 * 24.0f;
                b = 238.0f - wave1 * 18.0f + spot2 * 16.0f;
            }
            size_t idx = (static_cast<size_t>(y) * pxW + x) * 4;
            m_backdropBgra[idx + 0] = static_cast<uint8_t>(std::clamp(b, 0.0f, 255.0f));
            m_backdropBgra[idx + 1] = static_cast<uint8_t>(std::clamp(g, 0.0f, 255.0f));
            m_backdropBgra[idx + 2] = static_cast<uint8_t>(std::clamp(r, 0.0f, 255.0f));
            m_backdropBgra[idx + 3] = 255;
        }
    }
    m_hasBackdrop = true;
}

ID2D1Bitmap* PopupWindow::buildLiquidGlassBitmap(ID2D1RenderTarget* rt, float dpiScale) {
    if (!rt || !m_hasBackdrop || m_backdropW <= 0 || m_backdropH <= 0) return nullptr;

    int pxW = static_cast<int>(std::ceil(m_layout.totalWidth * dpiScale));
    int pxH = static_cast<int>(std::ceil(m_layout.totalHeight * dpiScale));
    if (pxW <= 0 || pxH <= 0) return nullptr;

    // Work at 1/2 resolution for super smooth & fast (<0.5ms) 3-pass frosted blur + refraction
    const int bw = std::max(32, pxW / 2);
    const int bh = std::max(32, pxH / 2);
    const int offX = m_winPos.x - m_backdropOrigin.x;
    const int offY = m_winPos.y - m_backdropOrigin.y;

    std::vector<uint8_t> bufA(static_cast<size_t>(bw) * bh * 4);
    std::vector<uint8_t> bufB(static_cast<size_t>(bw) * bh * 4);
    std::vector<uint8_t> tmp(static_cast<size_t>(bw) * bh * 4);

    // 1. Sample aligned region from desktop backdrop & apply Vibrancy saturation boost (1.40x)
    double lumaSum = 0.0;
    int lumaCount = 0;

    float cardL = (m_layout.cardX / m_layout.totalWidth) * bw;
    float cardR = ((m_layout.cardX + m_layout.cardWidth) / m_layout.totalWidth) * bw;
    float cardT = (m_layout.cardY / m_layout.totalHeight) * bh;
    float cardB = ((m_layout.cardY + m_layout.cardHeight) / m_layout.totalHeight) * bh;

    for (int y = 0; y < bh; ++y) {
        int sy = std::clamp(offY + (y * pxH) / bh, 0, m_backdropH - 1);
        for (int x = 0; x < bw; ++x) {
            int sx = std::clamp(offX + (x * pxW) / bw, 0, m_backdropW - 1);
            size_t sidx = (static_cast<size_t>(sy) * m_backdropW + sx) * 4;
            float b = m_backdropBgra[sidx + 0];
            float g = m_backdropBgra[sidx + 1];
            float r = m_backdropBgra[sidx + 2];

            float luma = 0.299f * r + 0.587f * g + 0.114f * b;
            if (x >= cardL && x <= cardR && y >= cardT && y <= cardB) {
                lumaSum += luma;
                ++lumaCount;
            }

            // Vibrancy boost
            const float sat = 1.38f;
            r = std::clamp(luma + (r - luma) * sat, 0.0f, 255.0f);
            g = std::clamp(luma + (g - luma) * sat, 0.0f, 255.0f);
            b = std::clamp(luma + (b - luma) * sat, 0.0f, 255.0f);

            size_t didx = (static_cast<size_t>(y) * bw + x) * 4;
            bufA[didx + 0] = static_cast<uint8_t>(b);
            bufA[didx + 1] = static_cast<uint8_t>(g);
            bufA[didx + 2] = static_cast<uint8_t>(r);
            bufA[didx + 3] = 255;
        }
    }

    if (lumaCount > 0) {
        m_backdropLuma = static_cast<float>((lumaSum / lumaCount) / 255.0);
    }

    // 2. 3-pass separable box blur (equivalent to smooth ~14 DIP Gaussian frosted glass)
    int blurRad = std::clamp(static_cast<int>(std::round(7.5f * dpiScale)), 4, 18);
    boxBlurChannel(bufA, tmp, bufB, bw, bh, blurRad);
    boxBlurChannel(bufB, tmp, bufA, bw, bh, blurRad);
    boxBlurChannel(bufA, tmp, bufB, bw, bh, blurRad);

    // 3. Curved Liquid Glass Rim Refraction + Chromatic Micro-Dispersion
    float cx = (cardL + cardR) * 0.5f;
    float cy = (cardT + cardB) * 0.5f;
    float halfW = (cardR - cardL) * 0.5f;
    float halfH = (cardB - cardT) * 0.5f;
    float rad = (16.0f / m_layout.totalWidth) * bw;
    float rimW = std::max(6.0f, (18.0f / m_layout.totalWidth) * bw);

    auto sampleChannel = [&](float fx, float fy, int ch) -> float {
        int ix = std::clamp(static_cast<int>(fx), 0, bw - 1);
        int iy = std::clamp(static_cast<int>(fy), 0, bh - 1);
        return static_cast<float>(bufB[(static_cast<size_t>(iy) * bw + ix) * 4 + ch]);
    };

    for (int y = 0; y < bh; ++y) {
        for (int x = 0; x < bw; ++x) {
            // Rounded-box signed distance (negative inside card)
            float px = std::fabs(x - cx) - (halfW - rad);
            float py = std::fabs(y - cy) - (halfH - rad);
            float qx = std::max(px, 0.0f);
            float qy = std::max(py, 0.0f);
            float sdf = std::sqrt(qx * qx + qy * qy) + std::min(std::max(px, py), 0.0f) - rad;
            float distInside = -sdf; // >0 inside rounded card

            size_t didx = (static_cast<size_t>(y) * bw + x) * 4;
            if (distInside > 0.0f && distInside < rimW) {
                float f = 1.0f - (distInside / rimW);
                float f2 = f * f;

                // Outward edge normal approximation
                float nx = (x - cx) / std::max(1.0f, halfW);
                float ny = (y - cy) / std::max(1.0f, halfH);
                float len = std::sqrt(nx * nx + ny * ny);
                if (len > 0.001f) { nx /= len; ny /= len; }

                // Lens refraction warp pulls pixels inward along curved rim + chromatic dispersion
                float warp = f2 * 7.5f;
                float sx = x - nx * warp;
                float sy = y - ny * warp;
                float disp = f2 * 1.6f;

                float b = sampleChannel(sx - nx * disp, sy - ny * disp, 0);
                float g = sampleChannel(sx,             sy,             1);
                float r = sampleChannel(sx + nx * disp, sy + ny * disp, 2);

                // Subtle Fresnel glass meniscus brightness along top/left curve
                float topLeftBias = std::clamp((-nx * 0.45f - ny * 0.55f) * 0.5f + 0.5f, 0.0f, 1.0f);
                float glow = f2 * (14.0f + 26.0f * topLeftBias);

                bufA[didx + 0] = static_cast<uint8_t>(std::clamp(b + glow, 0.0f, 255.0f));
                bufA[didx + 1] = static_cast<uint8_t>(std::clamp(g + glow, 0.0f, 255.0f));
                bufA[didx + 2] = static_cast<uint8_t>(std::clamp(r + glow, 0.0f, 255.0f));
                bufA[didx + 3] = 255;
            } else {
                bufA[didx + 0] = bufB[didx + 0];
                bufA[didx + 1] = bufB[didx + 1];
                bufA[didx + 2] = bufB[didx + 2];
                bufA[didx + 3] = 255;
            }
        }
    }

    ID2D1Bitmap* bitmap = nullptr;
    D2D1_BITMAP_PROPERTIES bprops = D2D1::BitmapProperties(
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)
    );
    rt->CreateBitmap(D2D1::SizeU(static_cast<UINT32>(bw), static_cast<UINT32>(bh)), bufA.data(), bw * 4, &bprops, &bitmap);
    return bitmap;
}

void PopupWindow::renderCalendarBody(ID2D1RenderTarget* rt) {
    const bool isDark = isEffectiveDark();
    const ThemePalette pal = getPalette(m_theme, isDark);
    const LayoutMetrics& L = m_layout;
    const float padX = 22.0f;
    const float cardLeft = L.cardX;
    const float cardRight = L.cardX + L.cardWidth;

    ID2D1SolidColorBrush* primaryBrush = nullptr;
    ID2D1SolidColorBrush* secondaryBrush = nullptr;
    ID2D1SolidColorBrush* mutedBrush = nullptr;
    ID2D1SolidColorBrush* accentBrush = nullptr;
    ID2D1SolidColorBrush* holidayBrush = nullptr;
    ID2D1SolidColorBrush* hoverBrush = nullptr;
    ID2D1SolidColorBrush* pillBgBrush = nullptr;
    ID2D1SolidColorBrush* pillBorderBrush = nullptr;
    ID2D1SolidColorBrush* thumbBrush = nullptr;

    rt->CreateSolidColorBrush(pal.textPrimary, &primaryBrush);
    rt->CreateSolidColorBrush(pal.textSecondary, &secondaryBrush);
    rt->CreateSolidColorBrush(pal.textMuted, &mutedBrush);
    rt->CreateSolidColorBrush(pal.accent, &accentBrush);
    rt->CreateSolidColorBrush(pal.holiday, &holidayBrush);
    rt->CreateSolidColorBrush(pal.btnHoverBg, &hoverBrush);
    rt->CreateSolidColorBrush(pal.pillActiveBg, &pillBgBrush);
    rt->CreateSolidColorBrush(pal.pillActiveBorder, &pillBorderBrush);
    rt->CreateSolidColorBrush(pal.scrollThumb, &thumbBrush);

    const TodayCalendarInfo& info = m_data.info;

    // 1. TOP SECTION: Subtle "مناسبت‌ها" heading (top right, aligned with 3-tab switcher) + Events list
    if (m_fmtDate && mutedBrush) {
        const wchar_t* evHdr = L"مناسبت‌ها";
        D2D1_RECT_F rcEvHdr = D2D1::RectF(L.tabPillRect.right + 8.0f, L.cardY + 17.0f, cardRight - padX, L.cardY + 43.0f);
        rt->DrawTextW(evHdr, static_cast<UINT32>(wcslen(evHdr)), m_fmtDate, rcEvHdr, mutedBrush);
    }

    // Events list (clipped + scrollable, grows/shrinks upward)
    D2D1_RECT_F clipRc = D2D1::RectF(
        cardLeft + 12.0f,
        L.bodyTopY - 2.0f,
        cardRight - 12.0f,
        L.bodyTopY + L.bodyViewHeight + 2.0f
    );
    rt->PushAxisAlignedClip(clipRc, D2D1_ANTIALIAS_MODE_ALIASED);

    const float textX = cardLeft + padX;
    float curY = L.bodyTopY - m_scrollY;
    const bool hasRealEvents = !m_data.events.empty();

    for (size_t i = 0; i < m_measuredEvents.size(); ++i) {
        const auto& me = m_measuredEvents[i];
        if (curY + me.height >= L.bodyTopY - 6.0f && curY <= L.bodyTopY + L.bodyViewHeight + 6.0f) {
            if (hasRealEvents) {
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

    if (L.bodyContentHeight > L.bodyViewHeight + 1.0f && thumbBrush) {
        float trackX = cardLeft + 9.0f;
        float trackTop = L.bodyTopY + 2.0f;
        float trackH = L.bodyViewHeight - 4.0f;
        float thumbH = std::max(24.0f, trackH * (L.bodyViewHeight / L.bodyContentHeight));
        float maxScroll = L.bodyContentHeight - L.bodyViewHeight;
        float thumbTop = trackTop + (trackH - thumbH) * (m_scrollY / maxScroll);
        rt->FillRoundedRectangle(
            D2D1::RoundedRect(D2D1::RectF(trackX, thumbTop, trackX + 3.5f, thumbTop + thumbH), 1.8f, 1.8f),
            thumbBrush
        );
    }

    // 2. BOTTOM FIXED SECTION (anchored above Footer so date & navigation buttons never jump!)
    const float infoTop = L.calInfoTopY;

    std::wstring weekday = Calendar::getPersianWeekday(info.dayOfWeek);
    if (m_data.dayOffset == -1) {
        weekday += L" · دیروز";
    } else if (m_data.dayOffset == 1) {
        weekday += L" · فردا";
    } else if (m_data.dayOffset > 1) {
        weekday += L" · " + Calendar::toPersianInt(m_data.dayOffset) + L" روز بعد";
    } else if (m_data.dayOffset < -1) {
        weekday += L" · " + Calendar::toPersianInt(-m_data.dayOffset) + L" روز پیش";
    }
    if (m_fmtWeekday && primaryBrush) {
        D2D1_RECT_F rcDay = D2D1::RectF(cardLeft + padX, infoTop + 2.0f, cardRight - padX, infoTop + 34.0f);
        rt->DrawTextW(weekday.c_str(), static_cast<UINT32>(weekday.size()), m_fmtWeekday, rcDay, primaryBrush);
    }

    struct CalRow {
        std::wstring dateStr;
        std::wstring monthStr;
    };
    const CalRow rows[3] = {
        { Calendar::formatYMD(info.jalali),    Calendar::getJalaliMonthName(info.jalali.month) },
        { Calendar::formatYMD(info.gregorian), Calendar::getGregorianMonthNameFa(info.gregorian.month) },
        { Calendar::formatYMD(info.hijri),     Calendar::getHijriMonthNameFa(info.hijri.month) }
    };

    const float rowStartY = infoTop + 39.0f;
    const float rowStepY = 27.0f;
    const float dateColRight = cardRight - padX;
    const float dateColLeft = dateColRight - 102.0f;
    const float monthColRight = dateColLeft - 10.0f;
    const float monthColLeft = cardLeft + 104.0f;

    const int rowCount = m_showHijri ? 3 : 2;
    for (int i = 0; i < rowCount; ++i) {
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

    // Huge Persian Day Number on the left side (centered alongside 2 or 3 date rows)
    std::wstring bigDayStr = Calendar::toPersianInt(info.jalali.day);
    IDWriteTextFormat* bigFmt = (info.jalali.day >= 10) ? m_fmtBigDaySmall : m_fmtBigDay;
    ID2D1Brush* bigDayBrush = info.isHoliday ? holidayBrush : accentBrush;
    if (bigFmt && bigDayBrush) {
        float bigBottom = m_showHijri ? (infoTop + 118.0f) : (infoTop + 94.0f);
        D2D1_RECT_F rcBig = D2D1::RectF(cardLeft + 18.0f, infoTop + 32.0f, cardLeft + 106.0f, bigBottom);
        rt->DrawTextW(bigDayStr.c_str(), static_cast<UINT32>(bigDayStr.size()), bigFmt, rcBig, bigDayBrush);
    }

    // Day Navigation Strip: [ ‹ فردا ]   ( بازگشت به امروز )   [ دیروز › ]
    if (m_hovered == HitTarget::PrevDayButton && hoverBrush) {
        rt->FillRoundedRectangle(D2D1::RoundedRect(L.prevDayBtnRect, 8.0f, 8.0f), hoverBrush);
    }
    {
        ID2D1Brush* b = (m_hovered == HitTarget::PrevDayButton) ? accentBrush : secondaryBrush;
        float cy = (L.prevDayBtnRect.top + L.prevDayBtnRect.bottom) * 0.5f;
        if (b) {
            drawChevronIcon(rt, b, L.prevDayBtnRect.right - 11.0f, cy, 8.5f, true);
            std::wstring lbl = (m_data.dayOffset == 0) ? L"دیروز" : L"روز قبل";
            if (m_fmtTab) {
                D2D1_RECT_F rc = D2D1::RectF(L.prevDayBtnRect.left + 4.0f, L.prevDayBtnRect.top, L.prevDayBtnRect.right - 17.0f, L.prevDayBtnRect.bottom);
                rt->DrawTextW(lbl.c_str(), static_cast<UINT32>(lbl.size()), m_fmtTab, rc, b);
            }
        }
    }

    if (m_hovered == HitTarget::NextDayButton && hoverBrush) {
        rt->FillRoundedRectangle(D2D1::RoundedRect(L.nextDayBtnRect, 8.0f, 8.0f), hoverBrush);
    }
    {
        ID2D1Brush* b = (m_hovered == HitTarget::NextDayButton) ? accentBrush : secondaryBrush;
        float cy = (L.nextDayBtnRect.top + L.nextDayBtnRect.bottom) * 0.5f;
        if (b) {
            drawChevronIcon(rt, b, L.nextDayBtnRect.left + 11.0f, cy, 8.5f, false);
            std::wstring lbl = (m_data.dayOffset == 0) ? L"فردا" : L"روز بعد";
            if (m_fmtTab) {
                D2D1_RECT_F rc = D2D1::RectF(L.nextDayBtnRect.left + 17.0f, L.nextDayBtnRect.top, L.nextDayBtnRect.right - 4.0f, L.nextDayBtnRect.bottom);
                rt->DrawTextW(lbl.c_str(), static_cast<UINT32>(lbl.size()), m_fmtTab, rc, b);
            }
        }
    }

    if (m_data.dayOffset != 0) {
        if (m_hovered == HitTarget::TodayButton && hoverBrush) {
            rt->FillRoundedRectangle(D2D1::RoundedRect(L.todayBtnRect, 8.0f, 8.0f), hoverBrush);
        } else if (pillBgBrush) {
            rt->FillRoundedRectangle(D2D1::RoundedRect(L.todayBtnRect, 8.0f, 8.0f), pillBgBrush);
        }
        if (pillBorderBrush) {
            rt->DrawRoundedRectangle(D2D1::RoundedRect(L.todayBtnRect, 8.0f, 8.0f), pillBorderBrush, 0.9f);
        }
        if (m_fmtTab && accentBrush) {
            const wchar_t* lbl = L"بازگشت به امروز";
            rt->DrawTextW(lbl, static_cast<UINT32>(wcslen(lbl)), m_fmtTab, L.todayBtnRect, accentBrush);
        }
    }

    safeRelease(primaryBrush);
    safeRelease(secondaryBrush);
    safeRelease(mutedBrush);
    safeRelease(accentBrush);
    safeRelease(holidayBrush);
    safeRelease(hoverBrush);
    safeRelease(pillBgBrush);
    safeRelease(pillBorderBrush);
    safeRelease(thumbBrush);
}

void PopupWindow::renderHolidaysBody(ID2D1RenderTarget* rt) {
    const bool isDark = isEffectiveDark();
    const ThemePalette pal = getPalette(m_theme, isDark);
    const LayoutMetrics& L = m_layout;
    const float padX = 22.0f;
    const float cardLeft = L.cardX;
    const float cardRight = L.cardX + L.cardWidth;

    ID2D1SolidColorBrush* primaryBrush = nullptr;
    ID2D1SolidColorBrush* secondaryBrush = nullptr;
    ID2D1SolidColorBrush* mutedBrush = nullptr;
    ID2D1SolidColorBrush* accentBrush = nullptr;
    ID2D1SolidColorBrush* holidayBrush = nullptr;
    ID2D1SolidColorBrush* holidayBgBrush = nullptr;
    ID2D1SolidColorBrush* hoverBrush = nullptr;
    ID2D1SolidColorBrush* activeTextBrush = nullptr;
    ID2D1SolidColorBrush* thumbBrush = nullptr;

    rt->CreateSolidColorBrush(pal.textPrimary, &primaryBrush);
    rt->CreateSolidColorBrush(pal.textSecondary, &secondaryBrush);
    rt->CreateSolidColorBrush(pal.textMuted, &mutedBrush);
    rt->CreateSolidColorBrush(pal.accent, &accentBrush);
    rt->CreateSolidColorBrush(pal.holiday, &holidayBrush);
    rt->CreateSolidColorBrush(
        isDark ? rgb(232, 113, 102, 0.16f) : rgb(196, 69, 58, 0.11f),
        &holidayBgBrush
    );
    rt->CreateSolidColorBrush(pal.btnHoverBg, &hoverBrush);
    rt->CreateSolidColorBrush(
        isDark ? rgb(26, 24, 21) : rgb(255, 253, 249),
        &activeTextBrush
    );
    rt->CreateSolidColorBrush(pal.scrollThumb, &thumbBrush);

    // Top-right title: "تعطیلات ۱۴۰۵"
    int displayYear = (m_annual.jalaliYear > 0) ? m_annual.jalaliYear : Calendar::getLocalToday().jalali.year;
    std::wstring yrTitle = L"تعطیلات " + Calendar::toPersianInt(displayYear);
    if (m_fmtDate && primaryBrush) {
        D2D1_RECT_F rcTitle = D2D1::RectF(L.tabPillRect.right + 8.0f, L.cardY + 17.0f, cardRight - padX, L.cardY + 43.0f);
        rt->DrawTextW(yrTitle.c_str(), static_cast<UINT32>(yrTitle.size()), m_fmtDate, rcTitle, primaryBrush);
    }

    // Count holidays per month for indicator dots
    int monthCounts[12]{};
    for (const auto& ev : m_annual.holidays) {
        if (ev.jalaliMonth >= 1 && ev.jalaliMonth <= 12) {
            monthCounts[ev.jalaliMonth - 1]++;
        }
    }

    int selMonth = (m_selectedHolidayMonth >= 1 && m_selectedHolidayMonth <= 12) ? m_selectedHolidayMonth : 1;

    // 2x6 Persian month selector pills
    for (int m = 0; m < 12; ++m) {
        const D2D1_RECT_F& rc = L.monthBtnRects[m];
        bool isSelected = (m + 1 == selMonth);
        bool isHover = (m_hovered == HitTarget::HolidayMonth && m_hoveredMonthIdx == m);

        if (isSelected && accentBrush) {
            rt->FillRoundedRectangle(D2D1::RoundedRect(rc, 7.0f, 7.0f), accentBrush);
        } else if (isHover && hoverBrush) {
            rt->FillRoundedRectangle(D2D1::RoundedRect(rc, 7.0f, 7.0f), hoverBrush);
        }

        std::wstring mName = Calendar::getJalaliMonthName(m + 1);
        ID2D1Brush* txtBrush = isSelected ? activeTextBrush
            : (monthCounts[m] > 0 ? primaryBrush : mutedBrush);
        if (m_fmtTab && txtBrush) {
            rt->DrawTextW(mName.c_str(), static_cast<UINT32>(mName.size()), m_fmtTab, rc, txtBrush);
        }

        // Subtle crimson dot in top-left of unselected months that contain official holidays
        if (!isSelected && monthCounts[m] > 0 && holidayBrush) {
            rt->FillEllipse(
                D2D1::Ellipse(D2D1::Point2F(rc.left + 5.0f, rc.top + 5.0f), 2.1f, 2.1f),
                holidayBrush
            );
        }
    }

    // Selected month header + holiday count strip
    std::wstring selHeader = Calendar::getJalaliMonthName(selMonth) + L" " + Calendar::toPersianInt(displayYear);
    if (m_fmtSmallBold && primaryBrush) {
        D2D1_RECT_F rcMH = D2D1::RectF(cardLeft + padX + 110.0f, L.divider1Y + 7.0f, cardRight - padX, L.divider1Y + 29.0f);
        rt->DrawTextW(selHeader.c_str(), static_cast<UINT32>(selHeader.size()), m_fmtSmallBold, rcMH, primaryBrush);
    }

    int countInMonth = monthCounts[selMonth - 1];
    std::wstring countStr;
    if (!m_annual.valid) {
        countStr = (m_annual.syncState == SyncState::Syncing) ? L"در حال دریافت..." : L"آفلاین";
    } else if (countInMonth > 0) {
        countStr = Calendar::toPersianInt(countInMonth) + L" تعطیلی رسمی";
    } else {
        countStr = L"بدون تعطیلی رسمی";
    }
    if (m_fmtSmall && (countInMonth > 0 ? holidayBrush : mutedBrush)) {
        // Left-aligned count badge
        D2D1_RECT_F rcCnt = D2D1::RectF(cardLeft + padX, L.divider1Y + 7.0f, cardLeft + padX + 120.0f, L.divider1Y + 29.0f);
        m_fmtSmall->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
        rt->DrawTextW(countStr.c_str(), static_cast<UINT32>(countStr.size()), m_fmtSmall, rcCnt, countInMonth > 0 ? holidayBrush : mutedBrush);
        m_fmtSmall->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
    }

    // Scrollable Holidays list viewport
    D2D1_RECT_F clipRc = D2D1::RectF(
        cardLeft + 12.0f,
        L.bodyTopY - 2.0f,
        cardRight - 12.0f,
        L.bodyTopY + L.bodyViewHeight + 2.0f
    );
    rt->PushAxisAlignedClip(clipRc, D2D1_ANTIALIAS_MODE_ALIASED);

    if (!m_annual.valid) {
        std::wstring msg = (m_annual.syncState == SyncState::Syncing)
            ? L"در حال دریافت تعطیلات سالیانه از time.ir..."
            : L"تعطیلات سالیانه در دسترس نیست (اتصال اینترنت بررسی شود).";
        if (m_fmtSmallCenter && mutedBrush) {
            D2D1_RECT_F rcMsg = D2D1::RectF(cardLeft + padX, L.bodyTopY, cardRight - padX, L.bodyTopY + L.bodyViewHeight);
            rt->DrawTextW(msg.c_str(), static_cast<UINT32>(msg.size()), m_fmtSmallCenter, rcMsg, mutedBrush);
        }
    } else if (m_measuredEvents.empty()) {
        std::wstring msg = L"در ماه " + Calendar::getJalaliMonthName(selMonth) + L" تعطیلی رسمی (به‌جز جمعه‌ها) ثبت نشده است.";
        if (m_fmtSmallCenter && mutedBrush) {
            D2D1_RECT_F rcMsg = D2D1::RectF(cardLeft + padX, L.bodyTopY, cardRight - padX, L.bodyTopY + L.bodyViewHeight);
            rt->DrawTextW(msg.c_str(), static_cast<UINT32>(msg.size()), m_fmtSmallCenter, rcMsg, mutedBrush);
        }
    } else {
        float curY = L.bodyTopY - m_scrollY;
        const float badgeSize = 30.0f;
        const float badgeLeft = cardRight - padX - badgeSize;
        const float textX = cardLeft + padX;

        for (size_t i = 0; i < m_measuredEvents.size(); ++i) {
            const auto& me = m_measuredEvents[i];
            if (curY + me.height >= L.bodyTopY - 6.0f && curY <= L.bodyTopY + L.bodyViewHeight + 6.0f) {
                // Day number rounded crimson-tinted badge on the right
                D2D1_RECT_F badgeRc = D2D1::RectF(badgeLeft, curY + 3.0f, badgeLeft + badgeSize, curY + 3.0f + badgeSize);
                if (holidayBgBrush) {
                    rt->FillRoundedRectangle(D2D1::RoundedRect(badgeRc, 8.0f, 8.0f), holidayBgBrush);
                }
                std::wstring dayStr = Calendar::toPersianInt(me.dayNum);
                if (m_fmtDate && holidayBrush) {
                    m_fmtDate->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
                    rt->DrawTextW(dayStr.c_str(), static_cast<UINT32>(dayStr.size()), m_fmtDate, badgeRc, holidayBrush);
                    m_fmtDate->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
                }

                // Holiday title (RTL wrapped)
                if (me.layout && primaryBrush) {
                    rt->DrawTextLayout(D2D1::Point2F(textX, curY + 1.0f), me.layout, primaryBrush);
                }

                // Weekday + date subtitle below title
                if (m_fmtSmall && mutedBrush && !me.subtitle.empty()) {
                    D2D1_RECT_F subRc = D2D1::RectF(textX, curY + me.height - 15.0f, badgeLeft - 10.0f, curY + me.height);
                    rt->DrawTextW(me.subtitle.c_str(), static_cast<UINT32>(me.subtitle.size()), m_fmtSmall, subRc, mutedBrush);
                }
            }
            curY += me.height + 6.0f;
        }
    }

    rt->PopAxisAlignedClip();

    if (L.bodyContentHeight > L.bodyViewHeight + 1.0f && thumbBrush) {
        float trackX = cardLeft + 9.0f;
        float trackTop = L.bodyTopY + 2.0f;
        float trackH = L.bodyViewHeight - 4.0f;
        float thumbH = std::max(24.0f, trackH * (L.bodyViewHeight / L.bodyContentHeight));
        float maxScroll = L.bodyContentHeight - L.bodyViewHeight;
        float thumbTop = trackTop + (trackH - thumbH) * (m_scrollY / maxScroll);
        rt->FillRoundedRectangle(
            D2D1::RoundedRect(D2D1::RectF(trackX, thumbTop, trackX + 3.5f, thumbTop + thumbH), 1.8f, 1.8f),
            thumbBrush
        );
    }

    safeRelease(primaryBrush);
    safeRelease(secondaryBrush);
    safeRelease(mutedBrush);
    safeRelease(accentBrush);
    safeRelease(holidayBrush);
    safeRelease(holidayBgBrush);
    safeRelease(hoverBrush);
    safeRelease(activeTextBrush);
    safeRelease(thumbBrush);
}

void PopupWindow::renderWeatherBody(ID2D1RenderTarget* rt) {
    const bool isDark = isEffectiveDark();
    const ThemePalette pal = getPalette(m_theme, isDark);
    const LayoutMetrics& L = m_layout;
    const float padX = 22.0f;
    const float cardLeft = L.cardX;
    const float cardRight = L.cardX + L.cardWidth;

    ID2D1SolidColorBrush* primaryBrush = nullptr;
    ID2D1SolidColorBrush* secondaryBrush = nullptr;
    ID2D1SolidColorBrush* mutedBrush = nullptr;
    ID2D1SolidColorBrush* accentBrush = nullptr;
    ID2D1SolidColorBrush* hoverBrush = nullptr;
    ID2D1SolidColorBrush* todayRowBrush = nullptr;
    ID2D1SolidColorBrush* rangeTrackBrush = nullptr;

    rt->CreateSolidColorBrush(pal.textPrimary, &primaryBrush);
    rt->CreateSolidColorBrush(pal.textSecondary, &secondaryBrush);
    rt->CreateSolidColorBrush(pal.textMuted, &mutedBrush);
    rt->CreateSolidColorBrush(pal.accent, &accentBrush);
    rt->CreateSolidColorBrush(pal.btnHoverBg, &hoverBrush);
    rt->CreateSolidColorBrush(pal.todayRowBg, &todayRowBrush);
    rt->CreateSolidColorBrush(pal.rangeTrackBg, &rangeTrackBrush);

    // Clickable City Selector (top right)
    if (m_hovered == HitTarget::CityButton && hoverBrush) {
        rt->FillRoundedRectangle(D2D1::RoundedRect(L.cityBtnRect, 8.0f, 8.0f), hoverBrush);
    }
    std::wstring cityLabel = (m_weather.cityNameFa.empty() ? L"تهران" : m_weather.cityNameFa) + L" ▾";
    if (m_fmtWeekday && primaryBrush) {
        D2D1_RECT_F rcCity = D2D1::RectF(L.cityBtnRect.left + 4.0f, L.cityBtnRect.top, L.cityBtnRect.right - 4.0f, L.cityBtnRect.bottom);
        rt->DrawTextW(cityLabel.c_str(), static_cast<UINT32>(cityLabel.size()), m_fmtWeekday, rcCity, primaryBrush);
    }

    if (!m_weather.valid || m_weather.daily.empty()) {
        std::wstring msg = (m_weather.syncState == SyncState::Syncing)
            ? L"در حال دریافت اطلاعات آب‌وهوا از Open-Meteo..."
            : L"اطلاعات آب‌وهوا در دسترس نیست (اتصال اینترنت بررسی شود).";
        if (m_fmtSmallCenter && mutedBrush) {
            D2D1_RECT_F rcMsg = D2D1::RectF(cardLeft + padX, L.bodyTopY, cardRight - padX, L.bodyTopY + L.bodyViewHeight);
            rt->DrawTextW(msg.c_str(), static_cast<UINT32>(msg.size()), m_fmtSmallCenter, rcMsg, mutedBrush);
        }
        // Subtle placeholder icon in hero
        drawWeatherIcon(rt, WeatherIconKind::PartlyCloudyDay, cardLeft + 62.0f, L.cardY + 88.0f, 48.0f, isDark);
    } else {
        // HERO: Current Temperature + Condition + Details + Large Vector Weather Icon
        std::wstring tempStr = formatTempFa(m_weather.currentTemp);
        if (m_fmtBigTemp && accentBrush) {
            D2D1_RECT_F rcTemp = D2D1::RectF(cardRight - padX - 84.0f, L.cardY + 50.0f, cardRight - padX, L.cardY + 104.0f);
            rt->DrawTextW(tempStr.c_str(), static_cast<UINT32>(tempStr.size()), m_fmtBigTemp, rcTemp, accentBrush);
        }

        std::wstring condStr = Weather::getConditionFa(m_weather.currentCode, m_weather.isDay);
        if (m_fmtDate && primaryBrush) {
            D2D1_RECT_F rcCond = D2D1::RectF(cardLeft + 94.0f, L.cardY + 54.0f, cardRight - padX - 86.0f, L.cardY + 78.0f);
            rt->DrawTextW(condStr.c_str(), static_cast<UINT32>(condStr.size()), m_fmtDate, rcCond, primaryBrush);
        }

        // Apparent temp + Today min/max
        std::wstring hiLo = L"حس دما " + formatTempFa(m_weather.apparentTemp) +
                            L"  ·  رطوبت " + Calendar::toPersianInt(m_weather.humidity) + L"٪";
        if (m_fmtSmall && secondaryBrush) {
            D2D1_RECT_F rcSub1 = D2D1::RectF(cardLeft + 92.0f, L.cardY + 80.0f, cardRight - padX - 86.0f, L.cardY + 100.0f);
            rt->DrawTextW(hiLo.c_str(), static_cast<UINT32>(hiLo.size()), m_fmtSmall, rcSub1, secondaryBrush);
        }

        int windInt = static_cast<int>(std::lround(m_weather.windSpeed));
        std::wstring windLine = L"باد " + Calendar::toPersianInt(windInt) + L" کیلومتر/ساعت  ·  " +
                                L"امروز " + formatTempFa(m_weather.daily[0].tempMax) + L" / " + formatTempFa(m_weather.daily[0].tempMin);
        if (m_fmtSmall && mutedBrush) {
            D2D1_RECT_F rcSub2 = D2D1::RectF(cardLeft + 92.0f, L.cardY + 102.0f, cardRight - padX, L.cardY + 122.0f);
            rt->DrawTextW(windLine.c_str(), static_cast<UINT32>(windLine.size()), m_fmtSmall, rcSub2, mutedBrush);
        }

        // Large hero weather icon on the left
        WeatherIconKind heroKind = Weather::classifyIcon(m_weather.currentCode, m_weather.isDay);
        drawWeatherIcon(rt, heroKind, cardLeft + 54.0f, L.cardY + 86.0f, 52.0f, isDark);

        // 8-DAY FORECAST LIST (Today through next week)
        size_t rows = std::min<size_t>(m_weather.daily.size(), 8);
        double weekMin = m_weather.daily[0].tempMin;
        double weekMax = m_weather.daily[0].tempMax;
        for (size_t i = 0; i < rows; ++i) {
            weekMin = std::min(weekMin, m_weather.daily[i].tempMin);
            weekMax = std::max(weekMax, m_weather.daily[i].tempMax);
        }
        double span = std::max(1.0, weekMax - weekMin);

        const float rowH = 28.0f;
        for (size_t i = 0; i < rows; ++i) {
            const auto& item = m_weather.daily[i];
            float ry = L.bodyTopY + i * rowH;

            if (i == 0 && todayRowBrush) {
                rt->FillRoundedRectangle(
                    D2D1::RoundedRect(D2D1::RectF(cardLeft + 14.0f, ry + 1.0f, cardRight - 14.0f, ry + rowH - 1.0f), 7.0f, 7.0f),
                    todayRowBrush
                );
            }

            // Column 1 (Rightmost): Day label ("امروز" or Persian weekday)
            std::wstring dayLabel = (i == 0) ? L"امروز" : Calendar::getPersianWeekday(item.dayOfWeek);
            IDWriteTextFormat* dayFmt = (i == 0) ? m_fmtSmallBold : m_fmtSmall;
            ID2D1Brush* dayBrush = (item.dayOfWeek == 5) ? accentBrush : primaryBrush;
            D2D1_RECT_F rcDay = D2D1::RectF(cardRight - padX - 58.0f, ry, cardRight - padX, ry + rowH);
            if (dayFmt && dayBrush) {
                rt->DrawTextW(dayLabel.c_str(), static_cast<UINT32>(dayLabel.size()), dayFmt, rcDay, dayBrush);
            }

            // Column 2: Short Shamsi date (e.g., "۱۰ آذر")
            std::wstring shortDate = Calendar::toPersianInt(item.jalali.day) + L" " + Calendar::getJalaliMonthName(item.jalali.month);
            D2D1_RECT_F rcSDate = D2D1::RectF(rcDay.left - 54.0f, ry, rcDay.left - 4.0f, ry + rowH);
            if (m_fmtSmall && mutedBrush) {
                rt->DrawTextW(shortDate.c_str(), static_cast<UINT32>(shortDate.size()), m_fmtSmall, rcSDate, mutedBrush);
            }

            // Column 3: Crisp vector weather icon
            float iconCx = rcSDate.left - 16.0f;
            WeatherIconKind dayKind = Weather::classifyIcon(item.weatherCode, true);
            drawWeatherIcon(rt, dayKind, iconCx, ry + rowH * 0.5f, 19.0f, isDark);

            // Column 4: Short condition text ("بارانی", "آفتابی", ...)
            std::wstring shortCond = Weather::getShortConditionFa(item.weatherCode, true);
            D2D1_RECT_F rcCond = D2D1::RectF(iconCx - 76.0f, ry, iconCx - 14.0f, ry + rowH);
            if (m_fmtSmall && secondaryBrush) {
                rt->DrawTextW(shortCond.c_str(), static_cast<UINT32>(shortCond.size()), m_fmtSmall, rcCond, secondaryBrush);
            }

            // Column 5 (Leftmost): High temp + range pill + Low temp
            // Layout left-to-right: [lowTemp 28px] [bar 36px] [highTemp 28px]
            float leftStart = cardLeft + padX;
            D2D1_RECT_F rcMin = D2D1::RectF(leftStart, ry, leftStart + 28.0f, ry + rowH);
            float barLeft = rcMin.right + 3.0f;
            float barWidth = 34.0f;
            D2D1_RECT_F rcMax = D2D1::RectF(barLeft + barWidth + 3.0f, ry, barLeft + barWidth + 31.0f, ry + rowH);

            std::wstring minStr = formatTempFa(item.tempMin);
            std::wstring maxStr = formatTempFa(item.tempMax);
            if (m_fmtSmallCenter && mutedBrush) {
                rt->DrawTextW(minStr.c_str(), static_cast<UINT32>(minStr.size()), m_fmtSmallCenter, rcMin, mutedBrush);
            }
            if (m_fmtSmallCenter && primaryBrush) {
                rt->DrawTextW(maxStr.c_str(), static_cast<UINT32>(maxStr.size()), m_fmtSmallCenter, rcMax, primaryBrush);
            }

            // Temperature span bar
            float barY = ry + rowH * 0.5f - 2.0f;
            if (rangeTrackBrush) {
                rt->FillRoundedRectangle(
                    D2D1::RoundedRect(D2D1::RectF(barLeft, barY, barLeft + barWidth, barY + 4.0f), 2.0f, 2.0f),
                    rangeTrackBrush
                );
            }
            if (accentBrush) {
                float f0 = static_cast<float>((item.tempMin - weekMin) / span);
                float f1 = static_cast<float>((item.tempMax - weekMin) / span);
                float fillL = barLeft + f0 * barWidth;
                float fillR = std::max(fillL + 5.0f, barLeft + f1 * barWidth);
                fillR = std::min(fillR, barLeft + barWidth);
                rt->FillRoundedRectangle(
                    D2D1::RoundedRect(D2D1::RectF(fillL, barY, fillR, barY + 4.0f), 2.0f, 2.0f),
                    accentBrush
                );
            }
        }
    }

    safeRelease(primaryBrush);
    safeRelease(secondaryBrush);
    safeRelease(mutedBrush);
    safeRelease(accentBrush);
    safeRelease(hoverBrush);
    safeRelease(todayRowBrush);
    safeRelease(rangeTrackBrush);
}

void PopupWindow::renderCard(ID2D1RenderTarget* rt, float dpiScale) {
    const LayoutMetrics& L = m_layout;
    const bool isGlass = (m_theme == VisualTheme::LiquidGlass);

    // Build refracted glass backdrop bitmap first (also computes m_backdropLuma for adaptive contrast!)
    ID2D1Bitmap* glassBmp = nullptr;
    if (isGlass && m_hasBackdrop) {
        glassBmp = buildLiquidGlassBitmap(rt, dpiScale);
    }

    const bool effDark = isEffectiveDark();
    const ThemePalette pal = getPalette(m_theme, effDark);

    rt->SetTransform(D2D1::Matrix3x2F::Scale(dpiScale, dpiScale));
    rt->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    rt->Clear(D2D1::ColorF(0, 0, 0, 0));

    ID2D1PathGeometry* bubbleGeo = createBubbleGeometry(
        m_d2dFactory,
        L.cardX, L.cardY, L.cardWidth, L.cardHeight, 16.0f,
        L.pointerOnTop, L.cardX + L.pointerOffsetX, L.pointerWidth, L.pointerHeight
    );
    if (!bubbleGeo) {
        safeRelease(glassBmp);
        return;
    }

    // 1. Soft multi-ring drop shadow
    struct ShadowStep { float dy; float strokeW; float alphaMul; };
    const ShadowStep shadows[] = {
        { 5.0f, 12.0f, 0.14f },
        { 3.8f, 8.5f,  0.18f },
        { 2.6f, 5.5f,  0.22f },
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

    // 2. Card fill & border (Standard Solid OR Apple Liquid Glass optical stack!)
    ID2D1SolidColorBrush* bgBrush = nullptr;
    ID2D1SolidColorBrush* borderBrush = nullptr;
    ID2D1SolidColorBrush* divBrush = nullptr;
    ID2D1SolidColorBrush* secondaryBrush = nullptr;
    ID2D1SolidColorBrush* mutedBrush = nullptr;
    ID2D1SolidColorBrush* accentBrush = nullptr;
    ID2D1SolidColorBrush* hoverBrush = nullptr;
    ID2D1SolidColorBrush* pillBgBrush = nullptr;
    ID2D1SolidColorBrush* pillBorderBrush = nullptr;
    ID2D1SolidColorBrush* tabTrackBrush = nullptr;
    ID2D1SolidColorBrush* tabActiveBrush = nullptr;
    ID2D1SolidColorBrush* tabActiveBorderBrush = nullptr;

    rt->CreateSolidColorBrush(pal.cardBg, &bgBrush);
    rt->CreateSolidColorBrush(pal.cardBorder, &borderBrush);
    rt->CreateSolidColorBrush(pal.divider, &divBrush);
    rt->CreateSolidColorBrush(pal.textSecondary, &secondaryBrush);
    rt->CreateSolidColorBrush(pal.textMuted, &mutedBrush);
    rt->CreateSolidColorBrush(pal.accent, &accentBrush);
    rt->CreateSolidColorBrush(pal.btnHoverBg, &hoverBrush);
    rt->CreateSolidColorBrush(pal.pillActiveBg, &pillBgBrush);
    rt->CreateSolidColorBrush(pal.pillActiveBorder, &pillBorderBrush);
    rt->CreateSolidColorBrush(pal.tabTrackBg, &tabTrackBrush);
    rt->CreateSolidColorBrush(pal.tabActiveBg, &tabActiveBrush);
    rt->CreateSolidColorBrush(pal.tabActiveBorder, &tabActiveBorderBrush);

    if (isGlass) {
        // Clip refracted frosted backdrop + luminous specular sheen cleanly to bubbleGeo
        ID2D1Layer* glassLayer = nullptr;
        if (SUCCEEDED(rt->CreateLayer(nullptr, &glassLayer)) && glassLayer) {
            rt->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), bubbleGeo), glassLayer);

            if (glassBmp) {
                rt->DrawBitmap(
                    glassBmp,
                    D2D1::RectF(0.0f, 0.0f, L.totalWidth, L.totalHeight),
                    1.0f,
                    D2D1_BITMAP_INTERPOLATION_MODE_LINEAR
                );
            }

            // Translucent vertical glass tint gradient
            D2D1_GRADIENT_STOP tintStops[2]{};
            if (effDark) {
                tintStops[0] = { 0.0f, rgb(36, 42, 58, 0.36f) };
                tintStops[1] = { 1.0f, rgb(18, 22, 32, 0.50f) };
            } else {
                tintStops[0] = { 0.0f, rgb(255, 255, 255, 0.54f) };
                tintStops[1] = { 1.0f, rgb(242, 247, 255, 0.40f) };
            }
            ID2D1GradientStopCollection* tintColl = nullptr;
            if (SUCCEEDED(rt->CreateGradientStopCollection(tintStops, 2, &tintColl)) && tintColl) {
                ID2D1LinearGradientBrush* tintBrush = nullptr;
                if (SUCCEEDED(rt->CreateLinearGradientBrush(
                    D2D1::LinearGradientBrushProperties(
                        D2D1::Point2F(L.cardX, L.cardY),
                        D2D1::Point2F(L.cardX, L.cardY + L.cardHeight)
                    ), tintColl, &tintBrush)) && tintBrush) {
                    rt->FillRectangle(D2D1::RectF(0.0f, 0.0f, L.totalWidth, L.totalHeight), tintBrush);
                    tintBrush->Release();
                }
                tintColl->Release();
            }

            // Upper-left Liquid Glass specular sheen reflection
            D2D1_GRADIENT_STOP sheenStops[3]{
                { 0.0f, rgb(255, 255, 255, effDark ? 0.22f : 0.48f) },
                { 0.45f, rgb(235, 246, 255, effDark ? 0.07f : 0.18f) },
                { 1.0f, rgb(255, 255, 255, 0.0f) }
            };
            ID2D1GradientStopCollection* sheenColl = nullptr;
            if (SUCCEEDED(rt->CreateGradientStopCollection(sheenStops, 3, &sheenColl)) && sheenColl) {
                ID2D1RadialGradientBrush* sheenBrush = nullptr;
                if (SUCCEEDED(rt->CreateRadialGradientBrush(
                    D2D1::RadialGradientBrushProperties(
                        D2D1::Point2F(L.cardX + L.cardWidth * 0.25f, L.cardY - 10.0f),
                        D2D1::Point2F(0.0f, 0.0f),
                        L.cardWidth * 0.85f,
                        L.cardHeight * 0.55f
                    ), sheenColl, &sheenBrush)) && sheenBrush) {
                    rt->FillRectangle(D2D1::RectF(L.cardX, L.cardY, L.cardX + L.cardWidth, L.cardY + L.cardHeight), sheenBrush);
                    sheenBrush->Release();
                }
                sheenColl->Release();
            }

            // Subtle bottom counter-reflection rim glow
            D2D1_GRADIENT_STOP botStops[2]{
                { 0.0f, rgb(255, 255, 255, 0.0f) },
                { 1.0f, rgb(210, 236, 255, effDark ? 0.12f : 0.26f) }
            };
            ID2D1GradientStopCollection* botColl = nullptr;
            if (SUCCEEDED(rt->CreateGradientStopCollection(botStops, 2, &botColl)) && botColl) {
                ID2D1LinearGradientBrush* botBrush = nullptr;
                if (SUCCEEDED(rt->CreateLinearGradientBrush(
                    D2D1::LinearGradientBrushProperties(
                        D2D1::Point2F(L.cardX, L.cardY + L.cardHeight - 36.0f),
                        D2D1::Point2F(L.cardX, L.cardY + L.cardHeight + L.pointerHeight)
                    ), botColl, &botBrush)) && botBrush) {
                    rt->FillRectangle(D2D1::RectF(L.cardX, L.cardY + L.cardHeight - 36.0f, L.cardX + L.cardWidth, L.cardY + L.cardHeight + L.pointerHeight), botBrush);
                    botBrush->Release();
                }
                botColl->Release();
            }

            rt->PopLayer();
            glassLayer->Release();
        } else if (bgBrush) {
            rt->FillGeometry(bubbleGeo, bgBrush);
        }

        // Outer delicate dark contrast hairline + luminous Liquid Glass diagonal specular rim!
        ID2D1SolidColorBrush* outerDark = nullptr;
        if (SUCCEEDED(rt->CreateSolidColorBrush(rgb(0, 0, 0, effDark ? 0.30f : 0.12f), &outerDark)) && outerDark) {
            rt->DrawGeometry(bubbleGeo, outerDark, 1.8f);
            outerDark->Release();
        }

        D2D1_GRADIENT_STOP rimStops[4]{
            { 0.00f, rgb(255, 255, 255, effDark ? 0.82f : 0.96f) },
            { 0.38f, rgb(206, 234, 255, effDark ? 0.36f : 0.62f) },
            { 0.72f, rgb(255, 255, 255, effDark ? 0.18f : 0.42f) },
            { 1.00f, rgb(235, 246, 255, effDark ? 0.56f : 0.85f) }
        };
        ID2D1GradientStopCollection* rimColl = nullptr;
        if (SUCCEEDED(rt->CreateGradientStopCollection(rimStops, 4, &rimColl)) && rimColl) {
            ID2D1LinearGradientBrush* rimBrush = nullptr;
            if (SUCCEEDED(rt->CreateLinearGradientBrush(
                D2D1::LinearGradientBrushProperties(
                    D2D1::Point2F(L.cardX, L.cardY),
                    D2D1::Point2F(L.cardX + L.cardWidth, L.cardY + L.cardHeight)
                ), rimColl, &rimBrush)) && rimBrush) {
                rt->DrawGeometry(bubbleGeo, rimBrush, 1.25f);
                rimBrush->Release();
            }
            rimColl->Release();
        }
    } else {
        if (bgBrush) rt->FillGeometry(bubbleGeo, bgBrush);
        if (borderBrush) rt->DrawGeometry(bubbleGeo, borderBrush, 1.0f);
    }

    safeRelease(glassBmp);

    const float padX = 22.0f;
    const float cardLeft = L.cardX;
    const float cardRight = L.cardX + L.cardWidth;

    // 3. Top-left 3-Tab Segmented Switcher Pill: [ آب‌وهوا | تعطیلات | تقویم ]
    if (tabTrackBrush) {
        rt->FillRoundedRectangle(D2D1::RoundedRect(L.tabPillRect, 8.5f, 8.5f), tabTrackBrush);
    }
    D2D1_RECT_F activeTabRc = (m_activeTab == PopupTab::Calendar) ? L.tabCalRect
        : (m_activeTab == PopupTab::Holidays ? L.tabHolidaysRect : L.tabWeatherRect);
    D2D1_RECT_F insetActive = D2D1::RectF(activeTabRc.left + 2.0f, activeTabRc.top + 2.0f, activeTabRc.right - 2.0f, activeTabRc.bottom - 2.0f);
    if (tabActiveBrush) {
        rt->FillRoundedRectangle(D2D1::RoundedRect(insetActive, 7.0f, 7.0f), tabActiveBrush);
    }
    if (tabActiveBorderBrush) {
        rt->DrawRoundedRectangle(D2D1::RoundedRect(insetActive, 7.0f, 7.0f), tabActiveBorderBrush, 0.8f);
    }
    if (m_fmtTab) {
        ID2D1Brush* calBrush = (m_activeTab == PopupTab::Calendar) ? accentBrush
            : (m_hovered == HitTarget::TabCalendar ? secondaryBrush : mutedBrush);
        ID2D1Brush* holBrush = (m_activeTab == PopupTab::Holidays) ? accentBrush
            : (m_hovered == HitTarget::TabHolidays ? secondaryBrush : mutedBrush);
        ID2D1Brush* weaBrush = (m_activeTab == PopupTab::Weather) ? accentBrush
            : (m_hovered == HitTarget::TabWeather ? secondaryBrush : mutedBrush);
        if (calBrush) {
            rt->DrawTextW(L"تقویم", 5, m_fmtTab, L.tabCalRect, calBrush);
        }
        if (holBrush) {
            rt->DrawTextW(L"تعطیلات", 7, m_fmtTab, L.tabHolidaysRect, holBrush);
        }
        if (weaBrush) {
            rt->DrawTextW(L"آب‌وهوا", 7, m_fmtTab, L.tabWeatherRect, weaBrush);
        }
    }

    // 4. Divider #1
    if (divBrush) {
        rt->DrawLine(
            D2D1::Point2F(cardLeft + padX, L.divider1Y),
            D2D1::Point2F(cardRight - padX, L.divider1Y),
            divBrush, 1.0f
        );
    }

    // 5. Render Active View (Calendar, Holidays, or Weather)
    if (m_activeTab == PopupTab::Calendar) {
        renderCalendarBody(rt);
    } else if (m_activeTab == PopupTab::Holidays) {
        renderHolidaysBody(rt);
    } else {
        renderWeatherBody(rt);
    }

    // 6. Divider #2
    if (divBrush) {
        rt->DrawLine(
            D2D1::Point2F(cardLeft + padX, L.divider2Y),
            D2D1::Point2F(cardRight - padX, L.divider2Y),
            divBrush, 1.0f
        );
    }

    // 7. FOOTER BAR: Theme toggle (right: Light -> Dark -> Liquid Glass -> Light), Startup toggle (left), Refresh icon
    if (m_hovered == HitTarget::ThemeButton && hoverBrush) {
        rt->FillRoundedRectangle(D2D1::RoundedRect(L.themeBtnRect, 8.0f, 8.0f), hoverBrush);
    }
    {
        // Shows the next theme in the cycle so clicking is always crystal clear
        std::wstring themeLabel = (m_theme == VisualTheme::Light) ? L"تم تاریک"
            : (m_theme == VisualTheme::Dark ? L"تم شیشه‌ای" : L"تم روشن");
        float iconCx = L.themeBtnRect.right - 14.0f;
        float iconCy = (L.themeBtnRect.top + L.themeBtnRect.bottom) * 0.5f;
        if (accentBrush) {
            if (m_theme == VisualTheme::Light) {
                drawMoonIcon(rt, accentBrush, iconCx, iconCy, 5.8f);
            } else if (m_theme == VisualTheme::Dark) {
                drawGlassDropletIcon(rt, accentBrush, iconCx, iconCy, 5.8f);
            } else {
                drawSunIcon(rt, accentBrush, iconCx, iconCy, 6.2f);
            }
            if (m_fmtFooter) {
                D2D1_RECT_F rcLbl = D2D1::RectF(L.themeBtnRect.left + 4.0f, L.themeBtnRect.top, iconCx - 9.0f, L.themeBtnRect.bottom);
                rt->DrawTextW(themeLabel.c_str(), static_cast<UINT32>(themeLabel.size()), m_fmtFooter, rcLbl, accentBrush);
            }
        }
    }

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

    if (m_hovered == HitTarget::RefreshButton && hoverBrush) {
        rt->FillRoundedRectangle(D2D1::RoundedRect(L.refreshBtnRect, 8.0f, 8.0f), hoverBrush);
    }
    {
        float cx = (L.refreshBtnRect.left + L.refreshBtnRect.right) * 0.5f;
        float cy = (L.refreshBtnRect.top + L.refreshBtnRect.bottom) * 0.5f;
        bool syncing = (m_data.syncState == SyncState::Syncing ||
                        m_annual.syncState == SyncState::Syncing ||
                        m_weather.syncState == SyncState::Syncing);
        ID2D1Brush* refBrush = (m_hovered == HitTarget::RefreshButton || syncing) ? accentBrush : mutedBrush;
        if (refBrush) {
            drawRefreshIcon(rt, refBrush, cx, cy, 5.5f);
        }
    }

    safeRelease(bgBrush);
    safeRelease(borderBrush);
    safeRelease(divBrush);
    safeRelease(secondaryBrush);
    safeRelease(mutedBrush);
    safeRelease(accentBrush);
    safeRelease(hoverBrush);
    safeRelease(pillBgBrush);
    safeRelease(pillBorderBrush);
    safeRelease(tabTrackBrush);
    safeRelease(tabActiveBrush);
    safeRelease(tabActiveBorderBrush);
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
        if (m_theme == VisualTheme::LiquidGlass) {
            captureDesktopBackdrop();
        }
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
    m_hasBackdrop = false;
    m_alpha = 0.0f;
    m_hovered = HitTarget::None;
}

void PopupWindow::onAnimTick() {
    ULONGLONG elapsed = GetTickCount64() - m_animStartTick;
    if (!m_hiding) {
        float t = std::min(1.0f, elapsed / 135.0f);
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

PopupWindow::HitTarget PopupWindow::hitTest(float dipX, float dipY, int& outMonthIdx) const {
    outMonthIdx = -1;
    if (pointInRectF(dipX, dipY, m_layout.tabCalRect))      return HitTarget::TabCalendar;
    if (pointInRectF(dipX, dipY, m_layout.tabHolidaysRect)) return HitTarget::TabHolidays;
    if (pointInRectF(dipX, dipY, m_layout.tabWeatherRect))  return HitTarget::TabWeather;
    if (m_activeTab == PopupTab::Calendar) {
        if (pointInRectF(dipX, dipY, m_layout.prevDayBtnRect)) return HitTarget::PrevDayButton;
        if (pointInRectF(dipX, dipY, m_layout.nextDayBtnRect)) return HitTarget::NextDayButton;
        if (m_data.dayOffset != 0 && pointInRectF(dipX, dipY, m_layout.todayBtnRect)) {
            return HitTarget::TodayButton;
        }
    }
    if (m_activeTab == PopupTab::Holidays) {
        for (int m = 0; m < 12; ++m) {
            if (pointInRectF(dipX, dipY, m_layout.monthBtnRects[m])) {
                outMonthIdx = m;
                return HitTarget::HolidayMonth;
            }
        }
    }
    if (m_activeTab == PopupTab::Weather && pointInRectF(dipX, dipY, m_layout.cityBtnRect)) {
        return HitTarget::CityButton;
    }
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
            int monthIdx = -1;
            HitTarget hit = hitTest(dipX, dipY, monthIdx);
            if (hit != m_hovered || monthIdx != m_hoveredMonthIdx) {
                m_hovered = hit;
                m_hoveredMonthIdx = monthIdx;
                redrawAndPresent(static_cast<BYTE>(std::clamp(m_alpha, 0.0f, 1.0f) * 255.0f));
            }
            TRACKMOUSEEVENT tme{ sizeof(tme), TME_LEAVE, m_hwnd, 0 };
            TrackMouseEvent(&tme);
            return 0;
        }

        case WM_MOUSELEAVE:
            if (m_hovered != HitTarget::None || m_hoveredMonthIdx != -1) {
                m_hovered = HitTarget::None;
                m_hoveredMonthIdx = -1;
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
            int monthIdx = -1;
            HitTarget hit = hitTest(dipX, dipY, monthIdx);
            if (hit == HitTarget::TabCalendar) {
                setActiveTab(PopupTab::Calendar);
                if (m_onTabChanged) m_onTabChanged(PopupTab::Calendar);
            } else if (hit == HitTarget::TabHolidays) {
                setActiveTab(PopupTab::Holidays);
                if (m_onTabChanged) m_onTabChanged(PopupTab::Holidays);
            } else if (hit == HitTarget::TabWeather) {
                setActiveTab(PopupTab::Weather);
                if (m_onTabChanged) m_onTabChanged(PopupTab::Weather);
            } else if (hit == HitTarget::HolidayMonth && monthIdx >= 0 && monthIdx < 12) {
                setSelectedHolidayMonth(monthIdx + 1);
            } else if (hit == HitTarget::PrevDayButton && m_onDayNavigate) {
                m_onDayNavigate(-1);
            } else if (hit == HitTarget::NextDayButton && m_onDayNavigate) {
                m_onDayNavigate(+1);
            } else if (hit == HitTarget::TodayButton && m_onDayNavigate) {
                m_onDayNavigate(0);
            } else if (hit == HitTarget::CityButton && m_onSelectCity) {
                POINT pt{
                    m_winPos.x + static_cast<int>(m_layout.cityBtnRect.right * m_dpiScale),
                    m_winPos.y + static_cast<int>(m_layout.cityBtnRect.bottom * m_dpiScale)
                };
                m_onSelectCity(pt);
            } else if (hit == HitTarget::ThemeButton && m_onToggleTheme) {
                m_onToggleTheme();
            } else if (hit == HitTarget::StartupButton && m_onToggleStartup) {
                m_onToggleStartup();
            } else if (hit == HitTarget::RefreshButton && m_onRefresh) {
                m_onRefresh();
            }
            return 0;
        }

        case WM_MOUSEWHEEL: {
            if (m_layout.bodyContentHeight > m_layout.bodyViewHeight) {
                int delta = GET_WHEEL_DELTA_WPARAM(wParam);
                float maxScroll = m_layout.bodyContentHeight - m_layout.bodyViewHeight;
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
    m_layout.pointerOffsetX = 300.0f;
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

bool PopupWindow::renderGlassPreviewToPng(const std::wstring& pngPath, bool darkWallpaper, float dpiScale) {
    if (!m_d2dFactory && !initGraphics()) return false;

    m_theme = VisualTheme::LiquidGlass;
    m_layout.pointerOnTop = false;
    m_layout.pointerOffsetX = 304.0f;
    computeLayout(dpiScale);

    UINT pxW = static_cast<UINT>(std::ceil(m_layout.totalWidth * dpiScale));
    UINT pxH = static_cast<UINT>(std::ceil(m_layout.totalHeight * dpiScale));

    generateSyntheticBackdrop(static_cast<int>(pxW), static_cast<int>(pxH), darkWallpaper);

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
            // Render the popup card into an offscreen bitmap, then composite over the synthetic wallpaper!
            IWICBitmap* cardBmp = nullptr;
            if (SUCCEEDED(wic->CreateBitmap(pxW, pxH, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &cardBmp))) {
                ID2D1RenderTarget* cardRt = nullptr;
                if (SUCCEEDED(m_d2dFactory->CreateWicBitmapRenderTarget(cardBmp, props, &cardRt))) {
                    cardRt->BeginDraw();
                    renderCard(cardRt, dpiScale);
                    cardRt->EndDraw();
                    cardRt->Release();
                }

                // Draw synthetic wallpaper first, then composite the Liquid Glass popup on top!
                ID2D1Bitmap* wallD2d = nullptr;
                ID2D1Bitmap* cardD2d = nullptr;
                D2D1_BITMAP_PROPERTIES bprops = D2D1::BitmapProperties(
                    D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)
                );
                rt->CreateBitmap(D2D1::SizeU(pxW, pxH), m_backdropBgra.data(), pxW * 4, &bprops, &wallD2d);
                rt->CreateBitmapFromWicBitmap(cardBmp, &cardD2d);

                rt->BeginDraw();
                if (wallD2d) rt->DrawBitmap(wallD2d, D2D1::RectF(0, 0, static_cast<float>(pxW), static_cast<float>(pxH)));
                if (cardD2d) rt->DrawBitmap(cardD2d, D2D1::RectF(0, 0, static_cast<float>(pxW), static_cast<float>(pxH)));
                rt->EndDraw();

                safeRelease(wallD2d);
                safeRelease(cardD2d);
                cardBmp->Release();
            }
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
