#pragma once
#include "calendar.h"
#include "time_ir.h"
#include <windows.h>
#include <string>
#include <vector>
#include <mutex>
#include <atomic>

constexpr UINT WM_APP_WEATHER_UPDATED = WM_APP + 103;

struct WeatherCity {
    const wchar_t* nameFa;
    const char* slug;
    double lat;
    double lon;
};

enum class WeatherIconKind {
    Sun,
    Moon,
    PartlyCloudyDay,
    PartlyCloudyNight,
    Cloudy,
    Fog,
    Drizzle,
    Rain,
    Snow,
    Storm
};

struct DailyForecastItem {
    YMD gregorian{};
    YMD jalali{};
    int dayOfWeek = 0; // 0=Sun..6=Sat
    int weatherCode = 0;
    double tempMax = 0.0;
    double tempMin = 0.0;
};

struct WeatherViewData {
    int cityIndex = 0;
    std::wstring cityNameFa;
    bool valid = false;
    SyncState syncState = SyncState::Idle;

    double currentTemp = 0.0;
    double apparentTemp = 0.0;
    int humidity = 0;
    double windSpeed = 0.0;
    int currentCode = 0;
    bool isDay = true;

    std::vector<DailyForecastItem> daily; // Today + next 7 days (8 items)
};

namespace Weather {
const std::vector<WeatherCity>& getCities();
int clampCityIndex(int index);
std::wstring getConditionFa(int wmoCode, bool isDay = true);
std::wstring getShortConditionFa(int wmoCode, bool isDay = true);
WeatherIconKind classifyIcon(int wmoCode, bool isDay = true);
}

class WeatherService {
public:
    WeatherService();
    ~WeatherService();

    void initialize(HWND notifyHwnd, int cityIndex);
    void setCity(int cityIndex);
    void requestSync(bool force = false);

    WeatherViewData getWeatherData();

    // Exposed for offline verification / preview
    static bool parseOpenMeteoJson(const std::string& json, WeatherViewData& out);

private:
    void loadCache(int cityIndex);
    void saveCache(int cityIndex, const std::string& rawJson);
    std::wstring getCachePath(int cityIndex) const;
    static bool fetchOpenMeteoJson(double lat, double lon, std::string& outJson);

    HWND m_notifyHwnd = nullptr;
    std::mutex m_mutex;
    WeatherViewData m_data;
    int m_cityIndex = 0;
    ULONGLONG m_lastSyncTick = 0;
    std::atomic<bool> m_syncRunning{ false };
};
