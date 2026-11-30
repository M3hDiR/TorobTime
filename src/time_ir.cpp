#include "time_ir.h"
#include "settings.h"
#include <winhttp.h>
#include <fstream>
#include <sstream>
#include <thread>
#include <algorithm>
#include <cctype>

#pragma comment(lib, "winhttp.lib")

namespace {

std::wstring utf8ToWide(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return L"";
    std::wstring out(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n);
    return out;
}

std::string wideToUtf8(const std::wstring& w) {
    if (w.empty()) return "";
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return "";
    std::string out(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), out.data(), n, nullptr, nullptr);
    return out;
}

void appendUtf8Codepoint(std::string& out, uint32_t cp) {
    if (cp <= 0x7F) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FF) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0xFFFF) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0x10FFFF) {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

int hexVal(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

bool parseHex4(const std::string& s, size_t pos, uint32_t& out) {
    if (pos + 4 > s.size()) return false;
    uint32_t v = 0;
    for (int i = 0; i < 4; ++i) {
        int h = hexVal(s[pos + i]);
        if (h < 0) return false;
        v = (v << 4) | static_cast<uint32_t>(h);
    }
    out = v;
    return true;
}

// Unescapes a JSON/JS string literal body (without surrounding quotes)
std::string unescapeJsString(const std::string& raw) {
    std::string out;
    out.reserve(raw.size());
    for (size_t i = 0; i < raw.size(); ++i) {
        char c = raw[i];
        if (c == '\\' && i + 1 < raw.size()) {
            char next = raw[++i];
            switch (next) {
                case '"':  out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/':  out.push_back('/'); break;
                case 'b':  out.push_back('\b'); break;
                case 'f':  out.push_back('\f'); break;
                case 'n':  out.push_back('\n'); break;
                case 'r':  out.push_back('\r'); break;
                case 't':  out.push_back('\t'); break;
                case 'u': {
                    uint32_t cp = 0;
                    if (parseHex4(raw, i + 1, cp)) {
                        i += 4;
                        if (cp >= 0xD800 && cp <= 0xDBFF && i + 6 < raw.size() && raw[i + 1] == '\\' && raw[i + 2] == 'u') {
                            uint32_t low = 0;
                            if (parseHex4(raw, i + 3, low) && low >= 0xDC00 && low <= 0xDFFF) {
                                cp = 0x10000 + (((cp - 0xD800) << 10) | (low - 0xDC00));
                                i += 6;
                            }
                        }
                        appendUtf8Codepoint(out, cp);
                    }
                    break;
                }
                default:
                    out.push_back(next);
                    break;
            }
        } else {
            out.push_back(c);
        }
    }
    return out;
}

std::string escapeJsonString(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
                break;
        }
    }
    return out;
}

// Finds matching closing delimiter ('}' or ']') starting at openPos, respecting strings/escapes
size_t findMatchingBracket(const std::string& s, size_t openPos, char openCh, char closeCh) {
    if (openPos >= s.size() || s[openPos] != openCh) return std::string::npos;
    int depth = 0;
    bool inStr = false;
    for (size_t i = openPos; i < s.size(); ++i) {
        char c = s[i];
        if (inStr) {
            if (c == '\\') {
                ++i;
            } else if (c == '"') {
                inStr = false;
            }
        } else {
            if (c == '"') {
                inStr = true;
            } else if (c == openCh) {
                ++depth;
            } else if (c == closeCh) {
                --depth;
                if (depth == 0) return i;
            }
        }
    }
    return std::string::npos;
}

// Extracts top-level JSON fields inside a JSON object substring [objStart..objEnd]
bool extractJsonFieldRaw(const std::string& obj, const std::string& key, std::string& outVal) {
    if (obj.size() < 2 || obj.front() != '{') return false;
    size_t i = 1;
    const size_t n = obj.size();

    auto skipWs = [&]() {
        while (i < n && (obj[i] == ' ' || obj[i] == '\t' || obj[i] == '\r' || obj[i] == '\n')) ++i;
    };

    auto parseStr = [&](std::string& dst) -> bool {
        if (i >= n || obj[i] != '"') return false;
        size_t start = ++i;
        while (i < n) {
            if (obj[i] == '\\') {
                i += 2;
            } else if (obj[i] == '"') {
                dst = obj.substr(start, i - start);
                ++i;
                return true;
            } else {
                ++i;
            }
        }
        return false;
    };

    while (i < n) {
        skipWs();
        if (i >= n || obj[i] == '}') break;
        if (obj[i] == ',') { ++i; continue; }

        std::string curKey;
        if (!parseStr(curKey)) break;
        skipWs();
        if (i >= n || obj[i] != ':') break;
        ++i;
        skipWs();
        if (i >= n) break;

        size_t valStart = i;
        size_t valEnd = i;

        if (obj[i] == '"') {
            std::string dummy;
            if (!parseStr(dummy)) break;
            valEnd = i;
        } else if (obj[i] == '{') {
            size_t end = findMatchingBracket(obj, i, '{', '}');
            if (end == std::string::npos) break;
            i = end + 1;
            valEnd = i;
        } else if (obj[i] == '[') {
            size_t end = findMatchingBracket(obj, i, '[', ']');
            if (end == std::string::npos) break;
            i = end + 1;
            valEnd = i;
        } else {
            while (i < n && obj[i] != ',' && obj[i] != '}' && obj[i] != ' ' && obj[i] != '\n' && obj[i] != '\r' && obj[i] != '\t') {
                ++i;
            }
            valEnd = i;
        }

        if (curKey == key) {
            outVal = obj.substr(valStart, valEnd - valStart);
            return true;
        }
    }
    return false;
}

bool getJsonInt(const std::string& obj, const std::string& key, int& out) {
    std::string raw;
    if (!extractJsonFieldRaw(obj, key, raw) || raw.empty()) return false;
    try {
        out = std::stoi(raw);
        return true;
    } catch (...) {
        return false;
    }
}

bool getJsonBool(const std::string& obj, const std::string& key, bool& out) {
    std::string raw;
    if (!extractJsonFieldRaw(obj, key, raw)) return false;
    if (raw == "true") { out = true; return true; }
    if (raw == "false") { out = false; return true; }
    return false;
}

bool getJsonString(const std::string& obj, const std::string& key, std::string& out) {
    std::string raw;
    if (!extractJsonFieldRaw(obj, key, raw)) return false;
    if (raw.size() >= 2 && raw.front() == '"' && raw.back() == '"') {
        out = unescapeJsString(raw.substr(1, raw.size() - 2));
        return true;
    }
    return false;
}

// Splits top-level JSON objects inside a JSON array "[{...},{...}]"
std::vector<std::string> splitJsonArrayObjects(const std::string& arr) {
    std::vector<std::string> items;
    if (arr.size() < 2 || arr.front() != '[') return items;
    size_t i = 1;
    const size_t n = arr.size();
    while (i < n) {
        while (i < n && (arr[i] == ' ' || arr[i] == ',' || arr[i] == '\n' || arr[i] == '\r' || arr[i] == '\t')) ++i;
        if (i >= n || arr[i] == ']') break;
        if (arr[i] == '{') {
            size_t end = findMatchingBracket(arr, i, '{', '}');
            if (end == std::string::npos) break;
            items.push_back(arr.substr(i, end - i + 1));
            i = end + 1;
        } else {
            // skip non-object element
            while (i < n && arr[i] != ',' && arr[i] != ']') ++i;
        }
    }
    return items;
}

std::wstring cleanTitle(const std::wstring& in) {
    std::wstring s;
    s.reserve(in.size());
    bool prevSpace = false;
    for (wchar_t ch : in) {
        if (ch == L'\r' || ch == L'\n' || ch == L'\t') ch = L' ';
        if (ch == L' ') {
            if (!s.empty() && !prevSpace) s.push_back(L' ');
            prevSpace = true;
        } else {
            s.push_back(ch);
            prevSpace = false;
        }
    }
    while (!s.empty() && s.back() == L' ') s.pop_back();
    return s;
}

std::string stripHtmlTags(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    bool inTag = false;
    for (char c : s) {
        if (c == '<') inTag = true;
        else if (c == '>') inTag = false;
        else if (!inTag) out.push_back(c);
    }
    return out;
}

int parseLeadingInt(const std::wstring& s) {
    int val = 0;
    bool found = false;
    for (wchar_t ch : s) {
        if (ch >= L'0' && ch <= L'9') {
            val = val * 10 + (ch - L'0');
            found = true;
        } else if (ch >= 0x06F0 && ch <= 0x06F9) {
            val = val * 10 + (ch - 0x06F0);
            found = true;
        } else if (ch >= 0x0660 && ch <= 0x0669) {
            val = val * 10 + (ch - 0x0660);
            found = true;
        } else if (found) {
            break;
        }
    }
    return found ? val : 0;
}

} // namespace

TimeIrService::TimeIrService() = default;
TimeIrService::~TimeIrService() = default;

void TimeIrService::initialize(HWND notifyHwnd) {
    m_notifyHwnd = notifyHwnd;
    loadCache();
    TodayCalendarInfo today = Calendar::getLocalToday();
    loadAnnualCache(today.jalali.year);
    requestSync(false);
    requestAnnualSync(false);
}

std::wstring TimeIrService::getCachePath() const {
    return Settings::getAppDataDir() + L"\\cache.json";
}

std::wstring TimeIrService::getAnnualCachePath(int jalaliYear) const {
    return Settings::getAppDataDir() + L"\\year_" + std::to_wstring(jalaliYear) + L".json";
}

void TimeIrService::loadCache() {
    std::ifstream in(getCachePath(), std::ios::binary);
    if (!in.is_open()) return;
    std::stringstream ss;
    ss << in.rdbuf();
    std::string json = ss.str();
    if (json.size() < 2 || json.front() != '{') return;

    MonthSnapshot snap;
    getJsonInt(json, "jalali_year", snap.jalaliYear);
    getJsonInt(json, "jalali_month", snap.jalaliMonth);
    getJsonInt(json, "synced_gy", snap.syncedGregorian.year);
    getJsonInt(json, "synced_gm", snap.syncedGregorian.month);
    getJsonInt(json, "synced_gd", snap.syncedGregorian.day);
    getJsonInt(json, "hijri_offset", snap.hijriOffset);

    std::string daysRaw;
    if (extractJsonFieldRaw(json, "days", daysRaw)) {
        for (const auto& dobj : splitJsonArrayObjects(daysRaw)) {
            DayMeta dm;
            if (getJsonInt(dobj, "d", dm.jalaliDay)) {
                getJsonBool(dobj, "hol", dm.isHoliday);
                getJsonBool(dobj, "wknd", dm.isWeekend);
                int hy = 0, hm = 0, hd = 0;
                if (getJsonInt(dobj, "hy", hy) && getJsonInt(dobj, "hm", hm) && getJsonInt(dobj, "hd", hd) && hy > 0) {
                    dm.hijri = { hy, hm, hd };
                    dm.hasHijri = true;
                }
                snap.days.push_back(dm);
            }
        }
    }

    std::string eventsRaw;
    if (extractJsonFieldRaw(json, "events", eventsRaw)) {
        for (const auto& eobj : splitJsonArrayObjects(eventsRaw)) {
            CalendarEvent ev;
            std::string titleUtf8;
            if (getJsonInt(eobj, "jy", ev.jalaliYear) &&
                getJsonInt(eobj, "jm", ev.jalaliMonth) &&
                getJsonInt(eobj, "jd", ev.jalaliDay) &&
                getJsonString(eobj, "t", titleUtf8)) {
                getJsonBool(eobj, "hol", ev.isHoliday);
                ev.title = cleanTitle(utf8ToWide(titleUtf8));
                if (!ev.title.empty()) {
                    snap.events.push_back(std::move(ev));
                }
            }
        }
    }

    if (snap.jalaliYear > 0 && snap.jalaliMonth >= 1 && snap.jalaliMonth <= 12) {
        snap.valid = true;
        std::lock_guard<std::mutex> lock(m_mutex);
        m_snapshot = std::move(snap);
        m_state = SyncState::Synced;
    }
}

void TimeIrService::saveCache(const MonthSnapshot& snap) {
    std::ostringstream oss;
    oss << "{";
    oss << "\"jalali_year\":" << snap.jalaliYear << ",";
    oss << "\"jalali_month\":" << snap.jalaliMonth << ",";
    oss << "\"synced_gy\":" << snap.syncedGregorian.year << ",";
    oss << "\"synced_gm\":" << snap.syncedGregorian.month << ",";
    oss << "\"synced_gd\":" << snap.syncedGregorian.day << ",";
    oss << "\"hijri_offset\":" << snap.hijriOffset << ",";
    oss << "\"days\":[";
    for (size_t i = 0; i < snap.days.size(); ++i) {
        const auto& d = snap.days[i];
        if (i > 0) oss << ",";
        oss << "{\"d\":" << d.jalaliDay
            << ",\"hol\":" << (d.isHoliday ? "true" : "false")
            << ",\"wknd\":" << (d.isWeekend ? "true" : "false");
        if (d.hasHijri) {
            oss << ",\"hy\":" << d.hijri.year << ",\"hm\":" << d.hijri.month << ",\"hd\":" << d.hijri.day;
        }
        oss << "}";
    }
    oss << "],\"events\":[";
    for (size_t i = 0; i < snap.events.size(); ++i) {
        const auto& ev = snap.events[i];
        if (i > 0) oss << ",";
        oss << "{\"jy\":" << ev.jalaliYear
            << ",\"jm\":" << ev.jalaliMonth
            << ",\"jd\":" << ev.jalaliDay
            << ",\"hol\":" << (ev.isHoliday ? "true" : "false")
            << ",\"t\":\"" << escapeJsonString(wideToUtf8(ev.title)) << "\"}";
    }
    oss << "]}";

    std::ofstream out(getCachePath(), std::ios::binary | std::ios::trunc);
    if (out.is_open()) {
        std::string data = oss.str();
        out.write(data.data(), static_cast<std::streamsize>(data.size()));
    }
}

bool TimeIrService::fetchTimeIrPath(const wchar_t* path, std::string& outHtml) {
    outHtml.clear();
    HINTERNET hSession = WinHttpOpen(
        L"Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/124.0.0.0 Safari/537.36",
        WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
        WINHTTP_NO_PROXY_NAME,
        WINHTTP_NO_PROXY_BYPASS,
        0
    );
    if (!hSession) return false;

    WinHttpSetTimeouts(hSession, 5000, 6000, 6000, 15000);

    HINTERNET hConnect = WinHttpConnect(hSession, L"www.time.ir", INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!hConnect) {
        WinHttpCloseHandle(hSession);
        return false;
    }

    HINTERNET hRequest = WinHttpOpenRequest(
        hConnect,
        L"GET",
        path,
        nullptr,
        WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES,
        WINHTTP_FLAG_SECURE
    );
    if (!hRequest) {
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return false;
    }

    DWORD decomp = WINHTTP_DECOMPRESSION_FLAG_GZIP;
    WinHttpSetOption(hRequest, WINHTTP_OPTION_DECOMPRESSION, &decomp, sizeof(decomp));

    const wchar_t* headers = L"Accept: text/html,application/xhtml+xml\r\nAccept-Language: fa-IR,fa;q=0.9,en;q=0.8\r\n";
    BOOL ok = WinHttpSendRequest(hRequest, headers, static_cast<DWORD>(-1), WINHTTP_NO_REQUEST_DATA, 0, 0, 0);
    if (ok) {
        ok = WinHttpReceiveResponse(hRequest, nullptr);
    }

    if (ok) {
        DWORD statusCode = 0;
        DWORD statusSize = sizeof(statusCode);
        WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &statusCode, &statusSize, WINHTTP_NO_HEADER_INDEX);
        if (statusCode >= 200 && statusCode < 300) {
            std::string body;
            body.reserve(512 * 1024);
            char buf[16384];
            DWORD bytesRead = 0;
            while (WinHttpReadData(hRequest, buf, sizeof(buf), &bytesRead) && bytesRead > 0) {
                body.append(buf, bytesRead);
                if (body.size() > 8 * 1024 * 1024) break; // safety cap 8MB
            }
            outHtml = std::move(body);
        } else {
            ok = FALSE;
        }
    }

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);
    return ok && !outHtml.empty();
}

bool TimeIrService::parseTimeIrHtml(const std::string& htmlUtf8, MonthSnapshot& out) {
    out = MonthSnapshot{};

    // Step 1: Extract and unescape Next.js App Router RSC chunks: self.__next_f.push([1,"..."])
    std::string combined;
    const std::string marker = "self.__next_f.push([1,\"";
    size_t pos = 0;
    while ((pos = htmlUtf8.find(marker, pos)) != std::string::npos) {
        size_t start = pos + marker.size();
        size_t i = start;
        while (i < htmlUtf8.size()) {
            if (htmlUtf8[i] == '\\') {
                i += 2;
            } else if (htmlUtf8[i] == '"') {
                break;
            } else {
                ++i;
            }
        }
        if (i < htmlUtf8.size()) {
            std::string chunkRaw = htmlUtf8.substr(start, i - start);
            if (chunkRaw.find("event_list") != std::string::npos ||
                chunkRaw.find("currentDateTime") != std::string::npos ||
                chunkRaw.find("defaultCalendar") != std::string::npos) {
                combined += unescapeJsString(chunkRaw);
                combined.push_back('\n');
            }
            pos = i + 1;
        } else {
            break;
        }
    }

    YMD serverGreg{};
    YMD serverJalali{};
    YMD serverHijri{};
    bool hasCurrentDt = false;

    // Parse "currentDateTime":{...}
    size_t cdtPos = combined.find("\"currentDateTime\":{");
    if (cdtPos != std::string::npos) {
        size_t objStart = combined.find('{', cdtPos);
        size_t objEnd = findMatchingBracket(combined, objStart, '{', '}');
        if (objEnd != std::string::npos) {
            std::string cdtObj = combined.substr(objStart, objEnd - objStart + 1);
            std::string gObj, jObj, hObj;
            if (extractJsonFieldRaw(cdtObj, "gregorian", gObj)) {
                getJsonInt(gObj, "year", serverGreg.year);
                getJsonInt(gObj, "month", serverGreg.month);
                getJsonInt(gObj, "day", serverGreg.day);
            }
            if (extractJsonFieldRaw(cdtObj, "jalali", jObj)) {
                getJsonInt(jObj, "year", serverJalali.year);
                getJsonInt(jObj, "month", serverJalali.month);
                getJsonInt(jObj, "day", serverJalali.day);
            }
            if (extractJsonFieldRaw(cdtObj, "hijri", hObj)) {
                getJsonInt(hObj, "year", serverHijri.year);
                getJsonInt(hObj, "month", serverHijri.month);
                getJsonInt(hObj, "day", serverHijri.day);
            }
            if (serverJalali.year > 0 && serverGreg.year > 0) {
                hasCurrentDt = true;
                out.jalaliYear = serverJalali.year;
                out.jalaliMonth = serverJalali.month;
                out.syncedGregorian = serverGreg;

                // Calibrate Iranian Hijri offset vs tabular Hijri (usually 0, -1, or +1)
                if (serverHijri.year > 0) {
                    int64_t jdn = Calendar::gregorianToJdn(serverGreg.year, serverGreg.month, serverGreg.day);
                    for (int off = -2; off <= 2; ++off) {
                        YMD calc = Calendar::jdnToHijri(jdn, off);
                        if (calc.year == serverHijri.year && calc.month == serverHijri.month && calc.day == serverHijri.day) {
                            out.hijriOffset = off;
                            break;
                        }
                    }
                }
            }
        }
    }

    // Parse "defaultCalendar":{...} for exact day_list (holidays + Hijri mapping across the month)
    size_t calPos = combined.find("\"defaultCalendar\":{");
    if (calPos != std::string::npos) {
        size_t objStart = combined.find('{', calPos);
        size_t objEnd = findMatchingBracket(combined, objStart, '{', '}');
        if (objEnd != std::string::npos) {
            std::string calObj = combined.substr(objStart, objEnd - objStart + 1);
            int cy = 0, cm = 0;
            if (getJsonInt(calObj, "year", cy) && getJsonInt(calObj, "month", cm)) {
                if (out.jalaliYear == 0) out.jalaliYear = cy;
                if (out.jalaliMonth == 0) out.jalaliMonth = cm;
            }

            // Extract Hijri month list (base == 2)
            struct HijriMY { int year; int month; };
            std::vector<HijriMY> hijriMonths;
            std::string detailsRaw;
            if (extractJsonFieldRaw(calObj, "calendar_detail_list", detailsRaw)) {
                for (const auto& det : splitJsonArrayObjects(detailsRaw)) {
                    int base = -1;
                    if (getJsonInt(det, "base", base) && base == 2) {
                        std::string mlistRaw;
                        if (extractJsonFieldRaw(det, "month_list", mlistRaw)) {
                            for (const auto& mobj : splitJsonArrayObjects(mlistRaw)) {
                                int mi = 0, my = 0;
                                if (getJsonInt(mobj, "month_index", mi) && getJsonInt(mobj, "year", my)) {
                                    hijriMonths.push_back({ my, mi });
                                }
                            }
                        }
                    }
                }
            }

            std::string dayListRaw;
            if (extractJsonFieldRaw(calObj, "day_list", dayListRaw)) {
                int prevHijriDay = -1;
                size_t hijriMonthIdx = 0;
                for (const auto& dobj : splitJsonArrayObjects(dayListRaw)) {
                    bool enabled = false;
                    if (!getJsonBool(dobj, "enabled", enabled) || !enabled) continue;
                    DayMeta dm;
                    if (getJsonInt(dobj, "index_in_base1", dm.jalaliDay)) {
                        getJsonBool(dobj, "is_holiday", dm.isHoliday);
                        getJsonBool(dobj, "is_weekend", dm.isWeekend);
                        int hd = 0;
                        if (getJsonInt(dobj, "index_in_base3", hd) && hd > 0 && !hijriMonths.empty()) {
                            if (prevHijriDay > 0 && hd < prevHijriDay && hijriMonthIdx + 1 < hijriMonths.size()) {
                                ++hijriMonthIdx;
                            }
                            prevHijriDay = hd;
                            dm.hijri = { hijriMonths[hijriMonthIdx].year, hijriMonths[hijriMonthIdx].month, hd };
                            dm.hasHijri = true;
                        }
                        out.days.push_back(dm);
                    }
                }
            }
        }
    }

    // Parse "event_list":[...]
    size_t evPos = combined.find("\"event_list\":[");
    if (evPos != std::string::npos) {
        size_t arrStart = combined.find('[', evPos);
        size_t arrEnd = findMatchingBracket(combined, arrStart, '[', ']');
        if (arrEnd != std::string::npos) {
            std::string arr = combined.substr(arrStart, arrEnd - arrStart + 1);
            for (const auto& eobj : splitJsonArrayObjects(arr)) {
                CalendarEvent ev;
                std::string titleUtf8;
                if (getJsonString(eobj, "title", titleUtf8)) {
                    getJsonInt(eobj, "jalali_year", ev.jalaliYear);
                    getJsonInt(eobj, "jalali_month", ev.jalaliMonth);
                    getJsonInt(eobj, "jalali_day", ev.jalaliDay);
                    getJsonBool(eobj, "is_holiday", ev.isHoliday);
                    ev.title = cleanTitle(utf8ToWide(titleUtf8));
                    if (!ev.title.empty() && ev.jalaliDay > 0) {
                        if (ev.jalaliYear == 0) ev.jalaliYear = out.jalaliYear;
                        if (ev.jalaliMonth == 0) ev.jalaliMonth = out.jalaliMonth;
                        out.events.push_back(std::move(ev));
                    }
                }
            }
        }
    }

    // Fallback parser: SSR HTML EventListItem blocks if JSON wasn't found
    if (out.events.empty()) {
        TodayCalendarInfo localToday = Calendar::getLocalToday();
        if (out.jalaliYear == 0) out.jalaliYear = localToday.jalali.year;
        if (out.jalaliMonth == 0) out.jalaliMonth = localToday.jalali.month;
        if (out.syncedGregorian.year == 0) out.syncedGregorian = localToday.gregorian;

        size_t p = 0;
        const std::string itemMarker = "EventListItem-module-scss-module__";
        while ((p = htmlUtf8.find(itemMarker, p)) != std::string::npos) {
            size_t dateSpan = htmlUtf8.find("__root__date", p);
            if (dateSpan == std::string::npos || dateSpan - p > 120) {
                p += itemMarker.size();
                continue;
            }
            size_t dateStart = htmlUtf8.find('>', dateSpan);
            size_t dateEnd = htmlUtf8.find("</span>", dateStart);
            size_t evSpan = htmlUtf8.find("__root__event", dateEnd);
            if (dateStart == std::string::npos || dateEnd == std::string::npos || evSpan == std::string::npos || evSpan - dateEnd > 220) {
                p = dateSpan + 12;
                continue;
            }
            size_t evStart = htmlUtf8.find('>', evSpan);
            size_t evEnd = htmlUtf8.find("</span>", evStart);
            if (evStart == std::string::npos || evEnd == std::string::npos) break;

            std::wstring dateStr = utf8ToWide(stripHtmlTags(htmlUtf8.substr(dateStart + 1, dateEnd - dateStart - 1)));
            std::wstring evTitle = cleanTitle(utf8ToWide(stripHtmlTags(htmlUtf8.substr(evStart + 1, evEnd - evStart - 1))));
            int dayNum = parseLeadingInt(dateStr);
            if (dayNum >= 1 && dayNum <= 31 && !evTitle.empty()) {
                bool isHol = (htmlUtf8.substr(p, evStart - p).find("holiday") != std::string::npos);
                CalendarEvent ev;
                ev.jalaliYear = out.jalaliYear;
                ev.jalaliMonth = out.jalaliMonth;
                ev.jalaliDay = dayNum;
                ev.title = std::move(evTitle);
                ev.isHoliday = isHol;
                out.events.push_back(std::move(ev));
            }
            p = evEnd + 7;
        }
    }

    if (out.jalaliYear > 0 && out.jalaliMonth >= 1 && out.jalaliMonth <= 12 &&
        (hasCurrentDt || !out.events.empty() || !out.days.empty())) {
        if (out.syncedGregorian.year == 0) {
            out.syncedGregorian = Calendar::getLocalToday().gregorian;
        }
        out.valid = true;
        return true;
    }
    return false;
}

void TimeIrService::requestSync(bool force) {
    TodayCalendarInfo today = Calendar::getLocalToday();
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (!force && m_snapshot.valid &&
            m_snapshot.jalaliYear == today.jalali.year &&
            m_snapshot.jalaliMonth == today.jalali.month &&
            m_snapshot.syncedGregorian.year == today.gregorian.year &&
            m_snapshot.syncedGregorian.month == today.gregorian.month &&
            m_snapshot.syncedGregorian.day == today.gregorian.day) {
            // Already synced today
            return;
        }
    }

    bool expected = false;
    if (!m_syncRunning.compare_exchange_strong(expected, true)) {
        return; // already syncing
    }

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_state = SyncState::Syncing;
    }
    if (m_notifyHwnd) {
        PostMessageW(m_notifyHwnd, WM_APP_DATA_UPDATED, 0, 0);
    }

    std::thread([this]() {
        std::string html;
        MonthSnapshot fresh;
        bool ok = fetchTimeIrPath(L"/", html) && parseTimeIrHtml(html, fresh);

        {
            std::lock_guard<std::mutex> lock(m_mutex);
            if (ok) {
                m_snapshot = fresh;
                m_state = SyncState::Synced;
            } else {
                m_state = m_snapshot.valid ? SyncState::Synced : SyncState::Offline;
            }
        }

        if (ok) {
            saveCache(fresh);
        }

        m_syncRunning.store(false);
        if (m_notifyHwnd) {
            PostMessageW(m_notifyHwnd, WM_APP_DATA_UPDATED, ok ? 1 : 0, 0);
        }
    }).detach();
}

void TimeIrService::loadAnnualCache(int jalaliYear) {
    std::ifstream in(getAnnualCachePath(jalaliYear), std::ios::binary);
    if (!in.is_open()) return;
    std::stringstream ss;
    ss << in.rdbuf();
    std::string json = ss.str();
    if (json.size() < 2 || json.front() != '{') return;

    AnnualHolidaysData data;
    getJsonInt(json, "jalali_year", data.jalaliYear);

    std::string eventsRaw;
    if (extractJsonFieldRaw(json, "events", eventsRaw)) {
        for (const auto& eobj : splitJsonArrayObjects(eventsRaw)) {
            CalendarEvent ev;
            std::string titleUtf8, wdUtf8;
            if (getJsonInt(eobj, "jy", ev.jalaliYear) &&
                getJsonInt(eobj, "jm", ev.jalaliMonth) &&
                getJsonInt(eobj, "jd", ev.jalaliDay) &&
                getJsonString(eobj, "t", titleUtf8)) {
                getJsonBool(eobj, "hol", ev.isHoliday);
                if (getJsonString(eobj, "wd", wdUtf8)) {
                    ev.dayTitle = cleanTitle(utf8ToWide(wdUtf8));
                }
                ev.title = cleanTitle(utf8ToWide(titleUtf8));
                if (!ev.title.empty()) {
                    if (ev.isHoliday) data.holidays.push_back(ev);
                    data.allEvents.push_back(std::move(ev));
                }
            }
        }
    }

    if (data.jalaliYear == jalaliYear && !data.holidays.empty()) {
        data.valid = true;
        data.syncState = SyncState::Synced;
        std::lock_guard<std::mutex> lock(m_mutex);
        m_annual = std::move(data);
    }
}

void TimeIrService::saveAnnualCache(const AnnualHolidaysData& data) {
    if (!data.valid || data.jalaliYear <= 0) return;
    std::ostringstream oss;
    oss << "{\"jalali_year\":" << data.jalaliYear << ",\"events\":[";
    for (size_t i = 0; i < data.allEvents.size(); ++i) {
        const auto& ev = data.allEvents[i];
        if (i > 0) oss << ",";
        oss << "{\"jy\":" << ev.jalaliYear
            << ",\"jm\":" << ev.jalaliMonth
            << ",\"jd\":" << ev.jalaliDay
            << ",\"hol\":" << (ev.isHoliday ? "true" : "false")
            << ",\"wd\":\"" << escapeJsonString(wideToUtf8(ev.dayTitle)) << "\""
            << ",\"t\":\"" << escapeJsonString(wideToUtf8(ev.title)) << "\"}";
    }
    oss << "]}";

    std::ofstream out(getAnnualCachePath(data.jalaliYear), std::ios::binary | std::ios::trunc);
    if (out.is_open()) {
        std::string str = oss.str();
        out.write(str.data(), static_cast<std::streamsize>(str.size()));
    }
}

bool TimeIrService::parseAnnualEventYearHtml(const std::string& htmlUtf8, AnnualHolidaysData& out) {
    out = AnnualHolidaysData{};

    std::string combined;
    const std::string marker = "self.__next_f.push([1,\"";
    size_t pos = 0;
    while ((pos = htmlUtf8.find(marker, pos)) != std::string::npos) {
        size_t start = pos + marker.size();
        size_t i = start;
        while (i < htmlUtf8.size()) {
            if (htmlUtf8[i] == '\\') {
                i += 2;
            } else if (htmlUtf8[i] == '"') {
                break;
            } else {
                ++i;
            }
        }
        if (i < htmlUtf8.size()) {
            std::string chunkRaw = htmlUtf8.substr(start, i - start);
            if (chunkRaw.find("event_list") != std::string::npos) {
                combined += unescapeJsString(chunkRaw);
                combined.push_back('\n');
            }
            pos = i + 1;
        } else {
            break;
        }
    }

    size_t evPos = 0;
    while ((evPos = combined.find("\"event_list\":[", evPos)) != std::string::npos) {
        size_t arrStart = combined.find('[', evPos);
        size_t arrEnd = findMatchingBracket(combined, arrStart, '[', ']');
        if (arrEnd == std::string::npos) break;

        std::string arr = combined.substr(arrStart, arrEnd - arrStart + 1);
        for (const auto& eobj : splitJsonArrayObjects(arr)) {
            CalendarEvent ev;
            std::string titleUtf8, wdUtf8;
            if (getJsonString(eobj, "title", titleUtf8)) {
                getJsonInt(eobj, "jalali_year", ev.jalaliYear);
                getJsonInt(eobj, "jalali_month", ev.jalaliMonth);
                getJsonInt(eobj, "jalali_day", ev.jalaliDay);
                getJsonBool(eobj, "is_holiday", ev.isHoliday);
                if (getJsonString(eobj, "jalali_day_title", wdUtf8)) {
                    ev.dayTitle = cleanTitle(utf8ToWide(wdUtf8));
                }
                ev.title = cleanTitle(utf8ToWide(titleUtf8));
                if (!ev.title.empty() && ev.jalaliYear > 0 && ev.jalaliMonth >= 1 && ev.jalaliMonth <= 12 && ev.jalaliDay >= 1) {
                    if (ev.dayTitle.empty()) {
                        int64_t jdn = Calendar::jalaliToJdn(ev.jalaliYear, ev.jalaliMonth, ev.jalaliDay);
                        ev.dayTitle = Calendar::getPersianWeekday(static_cast<int>(((jdn + 1) % 7 + 7) % 7));
                    }
                    if (out.jalaliYear == 0) out.jalaliYear = ev.jalaliYear;
                    if (ev.isHoliday) {
                        out.holidays.push_back(ev);
                    }
                    out.allEvents.push_back(std::move(ev));
                }
            }
        }
        evPos = arrEnd + 1;
    }

    if (out.jalaliYear > 0 && !out.holidays.empty()) {
        // Sort cleanly by month, day
        auto cmp = [](const CalendarEvent& a, const CalendarEvent& b) {
            if (a.jalaliMonth != b.jalaliMonth) return a.jalaliMonth < b.jalaliMonth;
            return a.jalaliDay < b.jalaliDay;
        };
        std::stable_sort(out.holidays.begin(), out.holidays.end(), cmp);
        std::stable_sort(out.allEvents.begin(), out.allEvents.end(), cmp);
        out.valid = true;
        out.syncState = SyncState::Synced;
        return true;
    }
    return false;
}

void TimeIrService::requestAnnualSync(bool force) {
    TodayCalendarInfo today = Calendar::getLocalToday();
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (!force && m_annual.valid && m_annual.jalaliYear == today.jalali.year) {
            return; // Already cached for this entire Persian year!
        }
    }

    bool expected = false;
    if (!m_annualSyncRunning.compare_exchange_strong(expected, true)) {
        return;
    }

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_annual.syncState = SyncState::Syncing;
    }
    if (m_notifyHwnd) {
        PostMessageW(m_notifyHwnd, WM_APP_DATA_UPDATED, 0, 0);
    }

    std::thread([this]() {
        std::string html;
        AnnualHolidaysData fresh;
        bool ok = fetchTimeIrPath(L"/event-year", html) && parseAnnualEventYearHtml(html, fresh);

        {
            std::lock_guard<std::mutex> lock(m_mutex);
            if (ok) {
                m_annual = fresh;
                m_annual.syncState = SyncState::Synced;
            } else {
                m_annual.syncState = m_annual.valid ? SyncState::Synced : SyncState::Offline;
            }
        }

        if (ok) {
            saveAnnualCache(fresh);
        }

        m_annualSyncRunning.store(false);
        if (m_notifyHwnd) {
            PostMessageW(m_notifyHwnd, WM_APP_DATA_UPDATED, ok ? 1 : 0, 0);
        }
    }).detach();
}

AnnualHolidaysData TimeIrService::getAnnualHolidays() {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_annual;
}

DayViewData TimeIrService::getTodayData() {
    return getDateData(0);
}

DayViewData TimeIrService::getDateData(int dayOffset) {
    DayViewData view;
    view.dayOffset = dayOffset;
    int hijriOffset = 0;
    MonthSnapshot snap;
    SyncState st = SyncState::Idle;

    AnnualHolidaysData annual;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        snap = m_snapshot;
        annual = m_annual;
        st = m_state;
        if (snap.valid) {
            hijriOffset = snap.hijriOffset;
        }
    }

    view.info = Calendar::getLocalDateWithOffset(dayOffset, hijriOffset);
    view.syncState = st;

    if (snap.valid &&
        snap.jalaliYear == view.info.jalali.year &&
        snap.jalaliMonth == view.info.jalali.month) {
        view.hasSyncedDataForToday = true;

        for (const auto& dm : snap.days) {
            if (dm.jalaliDay == view.info.jalali.day) {
                if (dm.hasHijri) {
                    view.info.hijri = dm.hijri;
                }
                view.info.isHoliday = dm.isHoliday;
                if (dm.isWeekend) view.info.isWeekend = true;
                break;
            }
        }

        for (const auto& ev : snap.events) {
            if (ev.jalaliYear == view.info.jalali.year &&
                ev.jalaliMonth == view.info.jalali.month &&
                ev.jalaliDay == view.info.jalali.day) {
                if (ev.isHoliday) {
                    view.info.isHoliday = true;
                }
                view.events.push_back(ev);
            }
        }
    } else if (annual.valid && annual.jalaliYear == view.info.jalali.year) {
        // Bonus: use annual cache so yesterday/tomorrow crossing into another month STILL shows full events & holidays!
        view.hasSyncedDataForToday = true;
        for (const auto& ev : annual.allEvents) {
            if (ev.jalaliYear == view.info.jalali.year &&
                ev.jalaliMonth == view.info.jalali.month &&
                ev.jalaliDay == view.info.jalali.day) {
                if (ev.isHoliday) {
                    view.info.isHoliday = true;
                }
                view.events.push_back(ev);
            }
        }
    } else if (snap.valid) {
        view.isOutsideSyncedMonth = true;
    }

    return view;
}
