#include "calendar.h"
#include <windows.h>
#include <cmath>

namespace Calendar {

int64_t gregorianToJdn(int gy, int gm, int gd) {
    int64_t a = (14 - gm) / 12;
    int64_t y = static_cast<int64_t>(gy) + 4800 - a;
    int64_t m = static_cast<int64_t>(gm) + 12 * a - 3;
    return gd + (153 * m + 2) / 5 + 365 * y + y / 4 - y / 100 + y / 400 - 32045;
}

YMD jdnToGregorian(int64_t jdn) {
    int64_t a = jdn + 32044;
    int64_t b = (4 * a + 3) / 146097;
    int64_t c = a - (146097 * b) / 4;
    int64_t d = (4 * c + 3) / 1461;
    int64_t e = c - (1461 * d) / 4;
    int64_t m = (5 * e + 2) / 153;
    YMD out;
    out.day = static_cast<int>(e - (153 * m + 2) / 5 + 1);
    out.month = static_cast<int>(m + 3 - 12 * (m / 10));
    out.year = static_cast<int>(100 * b + d - 4800 + (m / 10));
    return out;
}

// Accurate Iranian Jalali calendar (Birashk / Kazimierz Borkowski 33-year & 2820-year cycle)
// Matches official Iranian calendar (time.ir) for 1178..1633+ SH (including 1403 leap, 1404..1407 normal, 1408 leap)
static void jalCal(int jy, int& gy, int& march, int& leap) {
    static const int breaks[] = {
        -61, 9, 38, 199, 426, 686, 756, 818, 1111, 1181,
        1210, 1635, 2060, 2097, 2192, 2262, 2324, 2394, 2456, 3178
    };
    const int bl = sizeof(breaks) / sizeof(breaks[0]);
    gy = jy + 621;
    int leapJ = -14;
    int jp = breaks[0];
    int jump = 0;

    for (int i = 1; i < bl; ++i) {
        int jm = breaks[i];
        jump = jm - jp;
        if (jy < jm) {
            break;
        }
        leapJ += (jump / 33) * 8 + ((jump % 33) / 4);
        jp = jm;
    }

    int n = jy - jp;
    leapJ += (n / 33) * 8 + (((n % 33) + 3) / 4);
    if ((jump % 33) == 4 && (jump - n) == 4) {
        leapJ += 1;
    }

    int leapG = (gy / 4) - (((gy / 100) + 1) * 3) / 4 - 150;
    march = 20 + leapJ - leapG;

    if (jump - n < 6) {
        n = n - jump + ((jump + 4) / 33) * 33;
    }
    leap = ((((n + 1) % 33) - 1) % 4);
    if (leap == -1) {
        leap = 4;
    }
}

bool isJalaliLeap(int jy) {
    int gy = 0, march = 0, leap = 0;
    jalCal(jy, gy, march, leap);
    return leap == 0;
}

int jalaliMonthLength(int jy, int jm) {
    if (jm <= 6) return 31;
    if (jm <= 11) return 30;
    return isJalaliLeap(jy) ? 30 : 29;
}

int64_t jalaliToJdn(int jy, int jm, int jd) {
    int gy = 0, march = 0, leap = 0;
    jalCal(jy, gy, march, leap);
    int64_t jdn1f = gregorianToJdn(gy, 3, march);
    int64_t daysBeforeMonth = (jm <= 6) ? (jm - 1) * 31 : (6 * 31 + (jm - 7) * 30);
    return jdn1f + daysBeforeMonth + (jd - 1);
}

YMD jdnToJalali(int64_t jdn) {
    YMD g = jdnToGregorian(jdn);
    int jy = g.year - 621;
    int gy = 0, march = 0, leap = 0;
    jalCal(jy, gy, march, leap);
    int64_t jdn1f = gregorianToJdn(gy, 3, march);
    int64_t k = jdn - jdn1f;

    if (k >= 0) {
        if (k <= 185) {
            return { jy, static_cast<int>(1 + k / 31), static_cast<int>((k % 31) + 1) };
        }
        k -= 186;
        return { jy, static_cast<int>(7 + k / 30), static_cast<int>((k % 30) + 1) };
    } else {
        jy -= 1;
        jalCal(jy, gy, march, leap);
        k += 179;
        if (leap == 1) k += 1;
        // Recompute cleanly from previous year's Farvardin 1
        jdn1f = gregorianToJdn(gy, 3, march);
        k = jdn - jdn1f;
        if (k <= 185) {
            return { jy, static_cast<int>(1 + k / 31), static_cast<int>((k % 31) + 1) };
        }
        k -= 186;
        return { jy, static_cast<int>(7 + k / 30), static_cast<int>((k % 30) + 1) };
    }
}

YMD jdnToHijri(int64_t jdn, int dayOffset) {
    int64_t l = (jdn + dayOffset) - 1948440 + 10632;
    int64_t n = (l - 1) / 10631;
    l = l - 10631 * n + 354;
    int64_t j = ((10985 - l) / 5316) * ((50 * l) / 17719) + (l / 5670) * ((43 * l) / 15238);
    l = l - ((30 - j) / 15) * ((17719 * j) / 50) - (j / 16) * ((15238 * j) / 43) + 29;
    int m = static_cast<int>((24 * l) / 709);
    int d = static_cast<int>(l - (709 * m) / 24);
    int y = static_cast<int>(30 * n + j - 30);
    return { y, m, d };
}

TodayCalendarInfo getLocalDateWithOffset(int dayOffset, int hijriOffset) {
    SYSTEMTIME st{};
    GetLocalTime(&st);

    int64_t jdn = gregorianToJdn(st.wYear, st.wMonth, st.wDay) + static_cast<int64_t>(dayOffset);

    TodayCalendarInfo info{};
    info.gregorian = jdnToGregorian(jdn);
    info.dayOfWeek = static_cast<int>(((jdn + 1) % 7 + 7) % 7); // 0=Sun..6=Sat
    info.isWeekend = (info.dayOfWeek == 5); // Friday in Iran
    info.jalali = jdnToJalali(jdn);
    info.hijri = jdnToHijri(jdn, hijriOffset);
    return info;
}

TodayCalendarInfo getLocalToday(int hijriOffset) {
    return getLocalDateWithOffset(0, hijriOffset);
}

std::wstring toPersianDigits(const std::wstring& input) {
    std::wstring out = input;
    for (wchar_t& ch : out) {
        if (ch >= L'0' && ch <= L'9') {
            ch = static_cast<wchar_t>(0x06F0 + (ch - L'0'));
        } else if (ch >= 0x0660 && ch <= 0x0669) {
            ch = static_cast<wchar_t>(0x06F0 + (ch - 0x0660));
        }
    }
    return out;
}

std::wstring toPersianInt(int value, int minWidth) {
    std::wstring s = std::to_wstring(value);
    while (static_cast<int>(s.size()) < minWidth) {
        s.insert(s.begin(), L'0');
    }
    return toPersianDigits(s);
}

std::wstring formatYMD(const YMD& d) {
    // Use LRM (U+200E) around date string so year/month/day always reads YYYY/MM/DD cleanly in RTL!
    return L"\u200E" + toPersianInt(d.year, 4) + L"/" + toPersianInt(d.month, 2) + L"/" + toPersianInt(d.day, 2) + L"\u200E";
}

std::wstring getPersianWeekday(int dayOfWeek) {
    static const wchar_t* names[7] = {
        L"یکشنبه",
        L"دوشنبه",
        L"سه‌شنبه",
        L"چهارشنبه",
        L"پنج‌شنبه",
        L"جمعه",
        L"شنبه"
    };
    if (dayOfWeek < 0 || dayOfWeek > 6) return L"";
    return names[dayOfWeek];
}

std::wstring getJalaliMonthName(int month) {
    static const wchar_t* names[12] = {
        L"فروردین", L"اردیبهشت", L"خرداد",
        L"تیر", L"مرداد", L"شهریور",
        L"مهر", L"آبان", L"آذر",
        L"دی", L"بهمن", L"اسفند"
    };
    if (month < 1 || month > 12) return L"";
    return names[month - 1];
}

std::wstring getGregorianMonthNameFa(int month) {
    static const wchar_t* names[12] = {
        L"ژانویه", L"فوریه", L"مارس",
        L"آوریل", L"مه", L"ژوئن",
        L"ژوئیه", L"اوت", L"سپتامبر",
        L"اکتبر", L"نوامبر", L"دسامبر"
    };
    if (month < 1 || month > 12) return L"";
    return names[month - 1];
}

std::wstring getHijriMonthNameFa(int month) {
    static const wchar_t* names[12] = {
        L"محرم", L"صفر", L"ربیع الاول",
        L"ربیع الثانی", L"جمادی الاولی", L"جمادی الثانیه",
        L"رجب", L"شعبان", L"رمضان",
        L"شوال", L"ذیقعده", L"ذیحجه"
    };
    if (month < 1 || month > 12) return L"";
    return names[month - 1];
}

} // namespace Calendar
