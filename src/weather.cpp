#include "weather.h"
#include "settings.h"
#include <winhttp.h>
#include <fstream>
#include <sstream>
#include <thread>
#include <algorithm>
#include <cstdio>

namespace Weather {

const std::vector<WeatherCity>& getCities() {
    static const std::vector<WeatherCity> kCities = {
        { L"تهران",     "tehran",     35.6892, 51.3890 },
        { L"مشهد",      "mashhad",    36.2605, 59.6168 },
        { L"اصفهان",    "isfahan",    32.6546, 51.6680 },
        { L"شیراز",     "shiraz",     29.5918, 52.5837 },
        { L"تبریز",     "tabriz",     38.0962, 46.2738 },
        { L"کرج",       "karaj",      35.8400, 50.9391 },
        { L"اهواز",     "ahvaz",      31.3183, 48.6706 },
        { L"قم",        "qom",        34.6416, 50.8746 },
        { L"رشت",       "rasht",      37.2808, 49.5832 },
        { L"کرمانشاه",  "kermanshah", 34.3142, 47.0650 },
        { L"ارومیه",    "urmia",      37.5527, 45.0761 },
        { L"یزد",       "yazd",       31.8974, 54.3569 },
        { L"کرمان",     "kerman",     30.2839, 57.0834 },
        { L"ساری",      "sari",       36.5633, 53.0601 },
        { L"بندرعباس",  "bandar",     27.1865, 56.2808 },
        { L"کیش",       "kish",       26.5578, 53.9803 },
        { L"قزوین",     "qazvin",     36.2797, 50.0049 },
        { L"همدان",     "hamedan",    34.7992, 48.5146 },
        { L"اردبیل",    "ardabil",    38.2498, 48.2933 },
        { L"گرگان",     "gorgan",     36.8427, 54.4439 }
    };
    return kCities;
}

int clampCityIndex(int index) {
    const auto& cities = getCities();
    if (index < 0 || index >= static_cast<int>(cities.size())) return 0;
    return index;
}

WeatherIconKind classifyIcon(int code, bool isDay) {
    if (code == 0) return isDay ? WeatherIconKind::Sun : WeatherIconKind::Moon;
    if (code == 1 || code == 2) return isDay ? WeatherIconKind::PartlyCloudyDay : WeatherIconKind::PartlyCloudyNight;
    if (code == 3) return WeatherIconKind::Cloudy;
    if (code == 45 || code == 48) return WeatherIconKind::Fog;
    if (code == 51 || code == 53 || code == 55 || code == 56 || code == 57) return WeatherIconKind::Drizzle;
    if (code == 61 || code == 63 || code == 65 || code == 66 || code == 67 ||
        code == 80 || code == 81 || code == 82) return WeatherIconKind::Rain;
    if (code == 71 || code == 73 || code == 75 || code == 77 ||
        code == 85 || code == 86) return WeatherIconKind::Snow;
    if (code == 95 || code == 96 || code == 99) return WeatherIconKind::Storm;
    return WeatherIconKind::Cloudy;
}

std::wstring getConditionFa(int code, bool isDay) {
    switch (code) {
        case 0:  return isDay ? L"آفتابی و صاف" : L"آسمان صاف";
        case 1:  return L"کمی ابری";
        case 2:  return L"نیمه‌ابری";
        case 3:  return L"ابری";
        case 45:
        case 48: return L"مه‌آلود";
        case 51:
        case 53:
        case 55: return L"نم‌نم باران";
        case 56:
        case 57: return L"بارش یخ‌زده";
        case 61: return L"باران سبک";
        case 63: return L"بارانی";
        case 65: return L"باران شدید";
        case 66:
        case 67: return L"باران تگرگی";
        case 71: return L"برف سبک";
        case 73: return L"برفی";
        case 75: return L"برف سنگین";
        case 77: return L"دانه‌های برف";
        case 80: return L"رگبار پراکنده";
        case 81: return L"رگبار باران";
        case 82: return L"رگبار شدید";
        case 85:
        case 86: return L"رگبار برف";
        case 95: return L"رعدوبرق";
        case 96:
        case 99: return L"طوفان و تگرگ";
        default: return L"ابری";
    }
}

std::wstring getShortConditionFa(int code, bool isDay) {
    switch (code) {
        case 0:  return isDay ? L"آفتابی" : L"صاف";
        case 1:  return L"کمی ابری";
        case 2:  return L"نیمه‌ابری";
        case 3:  return L"ابری";
        case 45:
        case 48: return L"مه‌آلود";
        case 51:
        case 53:
        case 55:
        case 56:
        case 57: return L"نم‌نم باران";
        case 61:
        case 63:
        case 65:
        case 66:
        case 67: return L"بارانی";
        case 71:
        case 73:
        case 75:
        case 77:
        case 85:
        case 86: return L"برفی";
        case 80:
        case 81:
        case 82: return L"رگبار";
        case 95:
        case 96:
        case 99: return L"رعدوبرق";
        default: return L"ابری";
    }
}

} // namespace Weather

namespace {

size_t findMatching(const std::string& s, size_t openPos, char openCh, char closeCh) {
    if (openPos >= s.size() || s[openPos] != openCh) return std::string::npos;
    int depth = 0;
    bool inStr = false;
    for (size_t i = openPos; i < s.size(); ++i) {
        char c = s[i];
        if (inStr) {
            if (c == '\\') ++i;
            else if (c == '"') inStr = false;
        } else {
            if (c == '"') inStr = true;
            else if (c == openCh) ++depth;
            else if (c == closeCh) {
                --depth;
                if (depth == 0) return i;
            }
        }
    }
    return std::string::npos;
}

bool extractJsonSub(const std::string& obj, const std::string& key, std::string& outVal) {
    std::string needle = "\"" + key + "\"";
    size_t pos = 0;
    while ((pos = obj.find(needle, pos)) != std::string::npos) {
        size_t p = pos + needle.size();
        while (p < obj.size() && (obj[p] == ' ' || obj[p] == '\t' || obj[p] == '\r' || obj[p] == '\n')) ++p;
        if (p < obj.size() && obj[p] == ':') {
            ++p;
            while (p < obj.size() && (obj[p] == ' ' || obj[p] == '\t' || obj[p] == '\r' || obj[p] == '\n')) ++p;
            if (p >= obj.size()) return false;
            if (obj[p] == '{') {
                size_t e = findMatching(obj, p, '{', '}');
                if (e != std::string::npos) { outVal = obj.substr(p, e - p + 1); return true; }
            } else if (obj[p] == '[') {
                size_t e = findMatching(obj, p, '[', ']');
                if (e != std::string::npos) { outVal = obj.substr(p, e - p + 1); return true; }
            } else if (obj[p] == '"') {
                size_t e = p + 1;
                while (e < obj.size()) {
                    if (obj[e] == '\\') e += 2;
                    else if (obj[e] == '"') break;
                    else ++e;
                }
                if (e < obj.size()) { outVal = obj.substr(p, e - p + 1); return true; }
            } else {
                size_t e = p;
                while (e < obj.size() && obj[e] != ',' && obj[e] != '}' && obj[e] != ']' && obj[e] != ' ' && obj[e] != '\n' && obj[e] != '\r') ++e;
                outVal = obj.substr(p, e - p);
                return true;
            }
        }
        pos += needle.size();
    }
    return false;
}

bool getNum(const std::string& obj, const std::string& key, double& out) {
    std::string raw;
    if (!extractJsonSub(obj, key, raw) || raw.empty()) return false;
    try {
        out = std::stod(raw);
        return true;
    } catch (...) {
        return false;
    }
}

std::vector<std::string> parseStringArray(const std::string& arr) {
    std::vector<std::string> res;
    if (arr.size() < 2 || arr.front() != '[') return res;
    size_t i = 1;
    while (i < arr.size()) {
        size_t q1 = arr.find('"', i);
        if (q1 == std::string::npos) break;
        size_t q2 = arr.find('"', q1 + 1);
        if (q2 == std::string::npos) break;
        res.push_back(arr.substr(q1 + 1, q2 - q1 - 1));
        i = q2 + 1;
    }
    return res;
}

std::vector<double> parseNumberArray(const std::string& arr) {
    std::vector<double> res;
    if (arr.size() < 2 || arr.front() != '[') return res;
    size_t i = 1;
    while (i < arr.size() && arr[i] != ']') {
        while (i < arr.size() && (arr[i] == ' ' || arr[i] == ',' || arr[i] == '\n' || arr[i] == '\r')) ++i;
        if (i >= arr.size() || arr[i] == ']') break;
        size_t start = i;
        while (i < arr.size() && arr[i] != ',' && arr[i] != ']' && arr[i] != ' ') ++i;
        std::string tok = arr.substr(start, i - start);
        try {
            res.push_back(std::stod(tok));
        } catch (...) {
            res.push_back(0.0);
        }
    }
    return res;
}

bool parseIsoDate(const std::string& iso, YMD& out) {
    int y = 0, m = 0, d = 0;
    if (sscanf_s(iso.c_str(), "%d-%d-%d", &y, &m, &d) == 3 && y > 1900 && m >= 1 && m <= 12 && d >= 1 && d <= 31) {
        out = { y, m, d };
        return true;
    }
    return false;
}

} // namespace

WeatherService::WeatherService() = default;
WeatherService::~WeatherService() = default;

void WeatherService::initialize(HWND notifyHwnd, int cityIndex) {
    m_notifyHwnd = notifyHwnd;
    m_cityIndex = Weather::clampCityIndex(cityIndex);
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_data.cityIndex = m_cityIndex;
        m_data.cityNameFa = Weather::getCities()[m_cityIndex].nameFa;
    }
    loadCache(m_cityIndex);
    requestSync(true);
}

void WeatherService::setCity(int cityIndex) {
    int clamped = Weather::clampCityIndex(cityIndex);
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_cityIndex = clamped;
        m_data = WeatherViewData{};
        m_data.cityIndex = clamped;
        m_data.cityNameFa = Weather::getCities()[clamped].nameFa;
        m_lastSyncTick = 0;
    }
    loadCache(clamped);
    if (m_notifyHwnd) {
        PostMessageW(m_notifyHwnd, WM_APP_WEATHER_UPDATED, 0, 0);
    }
    requestSync(true);
}

std::wstring WeatherService::getCachePath(int cityIndex) const {
    const auto& city = Weather::getCities()[Weather::clampCityIndex(cityIndex)];
    std::string slug(city.slug);
    std::wstring wslug(slug.begin(), slug.end());
    return Settings::getAppDataDir() + L"\\weather_" + wslug + L".json";
}

void WeatherService::loadCache(int cityIndex) {
    std::ifstream in(getCachePath(cityIndex), std::ios::binary);
    if (!in.is_open()) return;
    std::stringstream ss;
    ss << in.rdbuf();
    WeatherViewData parsed;
    if (parseOpenMeteoJson(ss.str(), parsed)) {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_cityIndex == cityIndex) {
            parsed.cityIndex = cityIndex;
            parsed.cityNameFa = Weather::getCities()[cityIndex].nameFa;
            parsed.syncState = SyncState::Synced;
            m_data = std::move(parsed);
        }
    }
}

void WeatherService::saveCache(int cityIndex, const std::string& rawJson) {
    std::ofstream out(getCachePath(cityIndex), std::ios::binary | std::ios::trunc);
    if (out.is_open()) {
        out.write(rawJson.data(), static_cast<std::streamsize>(rawJson.size()));
    }
}

bool WeatherService::fetchOpenMeteoJson(double lat, double lon, std::string& outJson) {
    outJson.clear();
    HINTERNET hSession = WinHttpOpen(
        L"TorobTime/1.0 (Windows)",
        WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
        WINHTTP_NO_PROXY_NAME,
        WINHTTP_NO_PROXY_BYPASS,
        0
    );
    if (!hSession) return false;

    WinHttpSetTimeouts(hSession, 5000, 6000, 6000, 10000);

    HINTERNET hConnect = WinHttpConnect(hSession, L"api.open-meteo.com", INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!hConnect) {
        WinHttpCloseHandle(hSession);
        return false;
    }

    wchar_t path[512]{};
    swprintf_s(
        path,
        L"/v1/forecast?latitude=%.4f&longitude=%.4f"
        L"&current=temperature_2m,relative_humidity_2m,apparent_temperature,is_day,weather_code,wind_speed_10m"
        L"&daily=weather_code,temperature_2m_max,temperature_2m_min"
        L"&timezone=auto&forecast_days=8",
        lat, lon
    );

    HINTERNET hRequest = WinHttpOpenRequest(
        hConnect, L"GET", path, nullptr, WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE
    );
    if (!hRequest) {
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return false;
    }

    const wchar_t* hdrs = L"Accept: application/json\r\nAccept-Encoding: identity\r\n";
    BOOL ok = WinHttpSendRequest(hRequest, hdrs, static_cast<DWORD>(-1),
                                 WINHTTP_NO_REQUEST_DATA, 0, 0, 0);
    if (ok) ok = WinHttpReceiveResponse(hRequest, nullptr);

    if (ok) {
        DWORD statusCode = 0;
        DWORD statusSize = sizeof(statusCode);
        WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &statusCode, &statusSize, WINHTTP_NO_HEADER_INDEX);
        if (statusCode >= 200 && statusCode < 300) {
            std::string body;
            char buf[8192];
            DWORD read = 0;
            while (WinHttpReadData(hRequest, buf, sizeof(buf), &read) && read > 0) {
                body.append(buf, read);
                if (body.size() > 512 * 1024) break;
            }
            outJson = std::move(body);
        } else {
            ok = FALSE;
        }
    }

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);
    return ok && !outJson.empty();
}

bool WeatherService::parseOpenMeteoJson(const std::string& json, WeatherViewData& out) {
    out = WeatherViewData{};
    std::string curObj, dailyObj;
    if (!extractJsonSub(json, "current", curObj) || !extractJsonSub(json, "daily", dailyObj)) {
        return false;
    }

    double vTemp = 0, vApp = 0, vHum = 0, vWind = 0, vCode = 0, vDay = 1;
    if (!getNum(curObj, "temperature_2m", vTemp)) return false;
    getNum(curObj, "apparent_temperature", vApp);
    getNum(curObj, "relative_humidity_2m", vHum);
    getNum(curObj, "wind_speed_10m", vWind);
    getNum(curObj, "weather_code", vCode);
    getNum(curObj, "is_day", vDay);

    out.currentTemp = vTemp;
    out.apparentTemp = vApp;
    out.humidity = static_cast<int>(vHum + 0.5);
    out.windSpeed = vWind;
    out.currentCode = static_cast<int>(vCode);
    out.isDay = (static_cast<int>(vDay) != 0);

    std::string timesArr, codesArr, maxArr, minArr;
    if (!extractJsonSub(dailyObj, "time", timesArr) ||
        !extractJsonSub(dailyObj, "weather_code", codesArr) ||
        !extractJsonSub(dailyObj, "temperature_2m_max", maxArr) ||
        !extractJsonSub(dailyObj, "temperature_2m_min", minArr)) {
        return false;
    }

    auto times = parseStringArray(timesArr);
    auto codes = parseNumberArray(codesArr);
    auto maxs  = parseNumberArray(maxArr);
    auto mins  = parseNumberArray(minArr);

    size_t count = std::min({ times.size(), codes.size(), maxs.size(), mins.size() });
    if (count == 0) return false;

    for (size_t i = 0; i < count; ++i) {
        DailyForecastItem item;
        if (!parseIsoDate(times[i], item.gregorian)) continue;
        int64_t jdn = Calendar::gregorianToJdn(item.gregorian.year, item.gregorian.month, item.gregorian.day);
        item.jalali = Calendar::jdnToJalali(jdn);
        item.dayOfWeek = static_cast<int>((jdn + 1) % 7); // 0=Sun..6=Sat
        item.weatherCode = static_cast<int>(codes[i]);
        item.tempMax = maxs[i];
        item.tempMin = mins[i];
        out.daily.push_back(item);
    }

    out.valid = !out.daily.empty();
    return out.valid;
}

void WeatherService::requestSync(bool force) {
    ULONGLONG now = GetTickCount64();
    int targetCity = 0;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        targetCity = m_cityIndex;
        // Refresh automatically at most every 30 minutes unless forced
        if (!force && m_data.valid && m_lastSyncTick != 0 && (now - m_lastSyncTick) < 30ULL * 60ULL * 1000ULL) {
            return;
        }
    }

    bool expected = false;
    if (!m_syncRunning.compare_exchange_strong(expected, true)) {
        return;
    }

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_data.syncState = SyncState::Syncing;
    }
    if (m_notifyHwnd) {
        PostMessageW(m_notifyHwnd, WM_APP_WEATHER_UPDATED, 0, 0);
    }

    std::thread([this, targetCity]() {
        const auto& city = Weather::getCities()[Weather::clampCityIndex(targetCity)];
        std::string rawJson;
        WeatherViewData fresh;
        bool ok = fetchOpenMeteoJson(city.lat, city.lon, rawJson) && parseOpenMeteoJson(rawJson, fresh);

        if (ok) {
            saveCache(targetCity, rawJson);
        }

        bool cityChangedDuringFetch = false;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            if (m_cityIndex != targetCity) {
                cityChangedDuringFetch = true;
            } else if (ok) {
                fresh.cityIndex = targetCity;
                fresh.cityNameFa = city.nameFa;
                fresh.syncState = SyncState::Synced;
                m_data = std::move(fresh);
                m_lastSyncTick = GetTickCount64();
            } else {
                m_data.syncState = m_data.valid ? SyncState::Synced : SyncState::Offline;
            }
        }

        m_syncRunning.store(false);
        if (cityChangedDuringFetch) {
            requestSync(true);
        } else if (m_notifyHwnd) {
            PostMessageW(m_notifyHwnd, WM_APP_WEATHER_UPDATED, ok ? 1 : 0, 0);
        }
    }).detach();
}

WeatherViewData WeatherService::getWeatherData() {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_data;
}
