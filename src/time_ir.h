#pragma once
#include "calendar.h"
#include <windows.h>
#include <string>
#include <vector>
#include <mutex>
#include <atomic>

struct CalendarEvent {
    int jalaliYear = 0;
    int jalaliMonth = 0;
    int jalaliDay = 0;
    std::wstring title;
    bool isHoliday = false;
};

struct DayMeta {
    int jalaliDay = 0;
    YMD hijri{};
    bool hasHijri = false;
    bool isHoliday = false;
    bool isWeekend = false;
};

enum class SyncState {
    Idle,
    Syncing,
    Synced,
    Offline
};

struct MonthSnapshot {
    int jalaliYear = 0;
    int jalaliMonth = 0;
    YMD syncedGregorian{}; // Date when synced
    int hijriOffset = 0;   // Difference from tabular Hijri
    std::vector<DayMeta> days;
    std::vector<CalendarEvent> events;
    bool valid = false;
};

struct DayViewData {
    TodayCalendarInfo info{};
    std::vector<CalendarEvent> events;
    SyncState syncState = SyncState::Idle;
    bool hasSyncedDataForToday = false;
    int dayOffset = 0; // 0=today, -1=yesterday, +1=tomorrow
    bool isOutsideSyncedMonth = false;
};

constexpr UINT WM_APP_DATA_UPDATED = WM_APP + 101;

class TimeIrService {
public:
    TimeIrService();
    ~TimeIrService();

    void initialize(HWND notifyHwnd);
    void requestSync(bool force = false);

    // Always instantaneous, thread-safe snapshot for today or offset day
    DayViewData getTodayData();
    DayViewData getDateData(int dayOffset);

    // Parse helper exposed for offline verification/testing
    static bool parseTimeIrHtml(const std::string& htmlUtf8, MonthSnapshot& out);

private:
    void loadCache();
    void saveCache(const MonthSnapshot& snap);
    std::wstring getCachePath() const;
    static bool fetchTimeIrHtml(std::string& outHtml);

    HWND m_notifyHwnd = nullptr;
    std::mutex m_mutex;
    MonthSnapshot m_snapshot;
    SyncState m_state = SyncState::Idle;
    std::atomic<bool> m_syncRunning{ false };
};
