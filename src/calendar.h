#pragma once
#include <string>
#include <cstdint>

struct YMD {
    int year = 0;
    int month = 0;
    int day = 0;
};

struct TodayCalendarInfo {
    YMD jalali{};
    YMD gregorian{};
    YMD hijri{};
    int dayOfWeek = 0; // 0 = Sunday .. 6 = Saturday
    bool isHoliday = false;
    bool isWeekend = false;
};

namespace Calendar {

// Julian Day Number conversions (exact astronomical/civil formulas)
int64_t gregorianToJdn(int gy, int gm, int gd);
YMD jdnToGregorian(int64_t jdn);

// Exact Jalali (Iranian Solar Hijri) <-> JDN conversions (Borkowski / 2820-year algorithm)
bool isJalaliLeap(int jy);
int jalaliMonthLength(int jy, int jm);
int64_t jalaliToJdn(int jy, int jm, int jd);
YMD jdnToJalali(int64_t jdn);

// Tabular/Kuwaiti Islamic Hijri <-> JDN (used as offline fallback; synced with time.ir when online)
YMD jdnToHijri(int64_t jdn, int dayOffset = 0);

// Current local system date (dayOffset: 0=today, -1=yesterday, +1=tomorrow, ...)
TodayCalendarInfo getLocalToday(int hijriOffset = 0);
TodayCalendarInfo getLocalDateWithOffset(int dayOffset, int hijriOffset = 0);

// Persian display helpers
std::wstring toPersianDigits(const std::wstring& input);
std::wstring toPersianInt(int value, int minWidth = 0);
std::wstring formatYMD(const YMD& d);

std::wstring getPersianWeekday(int dayOfWeek); // 0=Sun..6=Sat
std::wstring getJalaliMonthName(int month);    // 1..12
std::wstring getGregorianMonthNameFa(int month); // 1..12
std::wstring getHijriMonthNameFa(int month);   // 1..12

} // namespace Calendar
