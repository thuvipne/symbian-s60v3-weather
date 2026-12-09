#include "weather_model.h"

#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>

// ---- ByteBuf ----
ByteBuf::ByteBuf() : data(NULL), len(0), cap(0) {}
ByteBuf::~ByteBuf() {
    if (data) free(data);
    data = NULL;
    len = 0;
    cap = 0;
}
void ByteBuf::Clear() { len = 0; if (data) data[0] = 0; }
bool ByteBuf::Reserve(size_t need) {
    if (need <= cap) return true;
    size_t nc = cap ? cap : 256;
    while (nc < need) nc *= 2;
    uint8_t* p = (uint8_t*)realloc(data, nc);
    if (!p) return false;
    data = p;
    cap = nc;
    return true;
}
bool ByteBuf::Append(const void* p, size_t n) {
    if (!Reserve(len + n + 1)) return false;
    if (n > 0) memcpy(data + len, p, n);
    len += n;
    data[len] = 0;
    return true;
}
bool ByteBuf::AppendStr(const char* s) { return s ? Append(s, strlen(s)) : true; }
bool ByteBuf::AppendChar(char c) { return Append(&c, 1); }
bool ByteBuf::AppendInt(int v) {
    char tmp[32];
    sprintf(tmp, "%d", v);
    return AppendStr(tmp);
}
bool ByteBuf::AppendDouble1(double v) {
    char tmp[32];
    sprintf(tmp, "%.1f", v);
    return AppendStr(tmp);
}

void WeatherData::Reset() {
    memset(this, 0, sizeof(*this));
    strcpy(sunrise, "--:--");
    strcpy(sunset, "--:--");
    strcpy(updatedLabel, "--:--");
}

// ---- Calendar & Astronomical Moon Phase ----
int CalcWeekday(int y, int m, int d) {
    if (y < 1900 || m < 1 || m > 12 || d < 1 || d > 31) return 0;
    // Sakamoto's algorithm: 0=Sunday .. 6=Saturday
    static const int t[12] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    if (m < 3) y -= 1;
    return (y + y / 4 - y / 100 + y / 400 + t[m - 1] + d) % 7;
}

static double CalcJulianDay(int year, int month, int day, int hour, int minute) {
    int y = year;
    int m = month;
    if (m <= 2) { y -= 1; m += 12; }
    int A = y / 100;
    int B = 2 - A + A / 4;
    double fracDay = ((double)hour + (double)minute / 60.0) / 24.0;
    double jd = floor(365.25 * (y + 4716)) + floor(30.6001 * (m + 1)) + day + fracDay + B - 1524.5;
    return jd;
}

void ComputeMoonPhase(int year, int month, int day, int hour, int minute,
                      double& outPhase, double& outAgeDays,
                      int& outIllumPct, int& outPhaseId) {
    // Known astronomical New Moon: 2000-01-06 18:14 UTC = JD 2451550.2597
    // Synodic month = 29.53058867 days
    const double kNewMoonEpoch = 2451550.2597;
    const double kSynodicMonth = 29.53058867;
    double jd = CalcJulianDay(year, month, day, hour, minute);
    double diff = jd - kNewMoonEpoch;
    double cycles = diff / kSynodicMonth;
    double phase = cycles - floor(cycles);
    if (phase < 0.0) phase += 1.0;

    outPhase = phase;
    outAgeDays = phase * kSynodicMonth;
    // Illumination fraction = (1 - cos(2*pi*phase)) / 2
    const double kPi = 3.14159265358979323846;
    double illum = 0.5 * (1.0 - cos(2.0 * kPi * phase));
    int pct = (int)(illum * 100.0 + 0.5);
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    outIllumPct = pct;

    // 8 canonical lunar phases
    if (phase < 0.03 || phase >= 0.97)      outPhaseId = 0; // New Moon
    else if (phase < 0.22)                  outPhaseId = 1; // Waxing Crescent
    else if (phase < 0.28)                  outPhaseId = 2; // First Quarter
    else if (phase < 0.47)                  outPhaseId = 3; // Waxing Gibbous
    else if (phase < 0.53)                  outPhaseId = 4; // Full Moon
    else if (phase < 0.72)                  outPhaseId = 5; // Waning Gibbous
    else if (phase < 0.78)                  outPhaseId = 6; // Last Quarter
    else                                    outPhaseId = 7; // Waning Crescent
}

// ---- URL Builders ----
static void UrlEncode(const char* s, ByteBuf& out) {
    static const char hex[] = "0123456789ABCDEF";
    for (const unsigned char* p = (const unsigned char*)s; *p; ++p) {
        unsigned char c = *p;
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') {
            out.AppendChar((char)c);
        } else if (c == ' ') {
            out.AppendStr("%20");
        } else {
            out.AppendChar('%');
            out.AppendChar(hex[(c >> 4) & 0xF]);
            out.AppendChar(hex[c & 0xF]);
        }
    }
}

bool BuildForecastPathV4(double lat, double lon, ByteBuf& outPath) {
    outPath.Clear();
    char coord[64];
    sprintf(coord, "%.4f&longitude=%.4f", lat, lon);
    outPath.AppendStr("/v1/forecast?latitude=");
    outPath.AppendStr(coord);
    outPath.AppendStr(
        "&current=temperature_2m,relative_humidity_2m,apparent_temperature,is_day,"
        "precipitation,weather_code,cloud_cover,wind_speed_10m,wind_direction_10m"
        "&hourly=temperature_2m,relative_humidity_2m,precipitation_probability,"
        "precipitation,weather_code,cloud_cover,uv_index,wind_speed_10m,wind_direction_10m,is_day"
        "&daily=weather_code,temperature_2m_max,temperature_2m_min,sunrise,sunset,"
        "uv_index_max,precipitation_sum,precipitation_probability_max,"
        "wind_speed_10m_max,wind_direction_10m_dominant"
        "&wind_speed_unit=kmh&timezone=auto&forecast_days=10");
    return outPath.len > 0;
}

bool BuildGeoSearchPathV4(const char* queryUtf8, ByteBuf& outPath, int aLang) {
    outPath.Clear();
    if (!queryUtf8 || !queryUtf8[0]) return false;
    outPath.AppendStr("/v1/search?name=");
    UrlEncode(queryUtf8, outPath);
    outPath.AppendStr((aLang == 1) ? "&count=10&language=ar&format=json"
                                   : "&count=10&language=en&format=json");
    return outPath.len > 0;
}

// ---- HTTP Response Parser ----
static bool StrCaseContains(const char* hay, size_t hayLen, const char* needle) {
    size_t nlen = strlen(needle);
    if (nlen == 0 || hayLen < nlen) return false;
    for (size_t i = 0; i + nlen <= hayLen; ++i) {
        size_t j = 0;
        while (j < nlen) {
            char a = hay[i + j];
            char b = needle[j];
            if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
            if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
            if (a != b) break;
            ++j;
        }
        if (j == nlen) return true;
    }
    return false;
}

bool ParseHttpResponseV4(const uint8_t* raw, size_t rawLen, int& httpStatus, ByteBuf& outBody) {
    outBody.Clear();
    httpStatus = 0;
    if (!raw || rawLen < 12) return false;

    const char* p = (const char*)raw;
    const char* hdrEnd = NULL;
    size_t sepLen = 4;
    for (size_t i = 0; i + 3 < rawLen; ++i) {
        if (p[i] == '\r' && p[i + 1] == '\n' && p[i + 2] == '\r' && p[i + 3] == '\n') {
            hdrEnd = p + i;
            sepLen = 4;
            break;
        }
    }
    if (!hdrEnd) {
        for (size_t i = 0; i + 1 < rawLen; ++i) {
            if (p[i] == '\n' && p[i + 1] == '\n') {
                hdrEnd = p + i;
                sepLen = 2;
                break;
            }
        }
    }
    if (!hdrEnd) return false;

    size_t hdrLen = (size_t)(hdrEnd - p);
    const char* sp = (const char*)memchr(p, ' ', hdrLen);
    if (!sp) return false;
    while (sp < hdrEnd && *sp == ' ') ++sp;
    httpStatus = atoi(sp);

    const uint8_t* body = (const uint8_t*)(hdrEnd + sepLen);
    size_t bodyLen = rawLen - (hdrLen + sepLen);

    if (StrCaseContains(p, hdrLen, "transfer-encoding: chunked")) {
        size_t pos = 0;
        while (pos < bodyLen) {
            size_t lineEnd = pos;
            while (lineEnd < bodyLen && body[lineEnd] != '\n') ++lineEnd;
            if (lineEnd >= bodyLen) break;
            size_t chunkSz = 0;
            for (size_t k = pos; k < lineEnd; ++k) {
                char c = (char)body[k];
                if (c >= '0' && c <= '9') chunkSz = (chunkSz << 4) | (size_t)(c - '0');
                else if (c >= 'a' && c <= 'f') chunkSz = (chunkSz << 4) | (size_t)(c - 'a' + 10);
                else if (c >= 'A' && c <= 'F') chunkSz = (chunkSz << 4) | (size_t)(c - 'A' + 10);
                else if (c == ';' || c == '\r') break;
            }
            pos = lineEnd + 1;
            if (chunkSz == 0) break;
            if (pos + chunkSz > bodyLen) chunkSz = bodyLen - pos;
            if (!outBody.Append(body + pos, chunkSz)) return false;
            pos += chunkSz;
            if (pos < bodyLen && body[pos] == '\r') ++pos;
            if (pos < bodyLen && body[pos] == '\n') ++pos;
        }
        return true;
    }

    return outBody.Append(body, bodyLen);
}

// ---- Minimal Fast JSON Scanner ----
static const char* SkipWs(const char* p, const char* end) {
    while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) ++p;
    return p;
}

static const char* SkipJsonValue(const char* p, const char* end) {
    p = SkipWs(p, end);
    if (p >= end) return end;
    if (*p == '"') {
        ++p;
        while (p < end) {
            if (*p == '\\') { p += 2; continue; }
            if (*p == '"') return p + 1;
            ++p;
        }
        return end;
    }
    if (*p == '{' || *p == '[') {
        int depth = 0;
        bool inStr = false;
        while (p < end) {
            char c = *p++;
            if (inStr) {
                if (c == '\\' && p < end) ++p;
                else if (c == '"') inStr = false;
            } else {
                if (c == '"') inStr = true;
                else if (c == '{' || c == '[') ++depth;
                else if (c == '}' || c == ']') {
                    --depth;
                    if (depth <= 0) return p;
                }
            }
        }
        return end;
    }
    while (p < end && *p != ',' && *p != '}' && *p != ']' &&
           *p != ' ' && *p != '\r' && *p != '\n' && *p != '\t') {
        ++p;
    }
    return p;
}

static bool ReadJsonString(const char* p, const char* end, char* out, size_t outCap, const char** nextOut) {
    p = SkipWs(p, end);
    if (p >= end || *p != '"') return false;
    ++p;
    size_t w = 0;
    while (p < end && *p != '"') {
        if (*p == '\\' && p + 1 < end) {
            ++p;
            char esc = *p++;
            if (esc == 'u' && p + 4 <= end) {
                unsigned code = 0;
                for (int i = 0; i < 4; ++i) {
                    char h = p[i];
                    code <<= 4;
                    if (h >= '0' && h <= '9') code |= (unsigned)(h - '0');
                    else if (h >= 'a' && h <= 'f') code |= (unsigned)(h - 'a' + 10);
                    else if (h >= 'A' && h <= 'F') code |= (unsigned)(h - 'A' + 10);
                }
                p += 4;
                if (code < 0x80) {
                    if (w + 1 < outCap) out[w++] = (char)code;
                } else if (code < 0x800) {
                    if (w + 2 < outCap) {
                        out[w++] = (char)(0xC0 | (code >> 6));
                        out[w++] = (char)(0x80 | (code & 0x3F));
                    }
                } else {
                    if (w + 3 < outCap) {
                        out[w++] = (char)(0xE0 | (code >> 12));
                        out[w++] = (char)(0x80 | ((code >> 6) & 0x3F));
                        out[w++] = (char)(0x80 | (code & 0x3F));
                    }
                }
            } else {
                char ch = esc;
                if (esc == 'n') ch = '\n';
                else if (esc == 'r') ch = '\r';
                else if (esc == 't') ch = '\t';
                if (w + 1 < outCap) out[w++] = ch;
            }
        } else {
            if (w + 1 < outCap) out[w++] = *p;
            ++p;
        }
    }
    if (outCap > 0) out[w] = 0;
    if (p < end && *p == '"') ++p;
    if (nextOut) *nextOut = p;
    return true;
}

static bool ReadJsonDouble(const char* p, const char* end, double& outVal, const char** nextOut) {
    p = SkipWs(p, end);
    if (p >= end) return false;
    if (*p == 'n') { // null
        outVal = 0.0;
        if (nextOut) *nextOut = SkipJsonValue(p, end);
        return false;
    }
    char* ep = NULL;
    outVal = strtod(p, &ep);
    if (ep == p) {
        if (nextOut) *nextOut = SkipJsonValue(p, end);
        return false;
    }
    if (nextOut) *nextOut = ep;
    return true;
}

// Find a top-level key inside a JSON object spanning [objStart, objEnd).
static const char* FindObjectKey(const char* objStart, const char* objEnd, const char* key) {
    const char* p = SkipWs(objStart, objEnd);
    if (p >= objEnd || *p != '{') return NULL;
    ++p;
    size_t klen = strlen(key);
    while (p < objEnd) {
        p = SkipWs(p, objEnd);
        if (p >= objEnd || *p == '}') return NULL;
        if (*p == ',') { ++p; continue; }
        if (*p != '"') return NULL;
        char kbuf[64];
        const char* afterKey = NULL;
        if (!ReadJsonString(p, objEnd, kbuf, sizeof(kbuf), &afterKey)) return NULL;
        p = SkipWs(afterKey, objEnd);
        if (p >= objEnd || *p != ':') return NULL;
        ++p;
        p = SkipWs(p, objEnd);
        if (strlen(kbuf) == klen && strcmp(kbuf, key) == 0) {
            return p;
        }
        p = SkipJsonValue(p, objEnd);
    }
    return NULL;
}

static int ParseDoubleArray(const char* arrStart, const char* limit, double* out, int maxCount) {
    const char* p = SkipWs(arrStart, limit);
    if (p >= limit || *p != '[') return 0;
    ++p;
    int n = 0;
    while (p < limit && n < maxCount) {
        p = SkipWs(p, limit);
        if (p >= limit || *p == ']') break;
        if (*p == ',') { ++p; continue; }
        double v = 0.0;
        const char* next = NULL;
        ReadJsonDouble(p, limit, v, &next);
        out[n++] = v;
        p = next ? next : (p + 1);
    }
    return n;
}

static int ParseStringArray(const char* arrStart, const char* limit,
                            char* outBuf, int stride, int maxCount) {
    const char* p = SkipWs(arrStart, limit);
    if (p >= limit || *p != '[') return 0;
    ++p;
    int n = 0;
    while (p < limit && n < maxCount) {
        p = SkipWs(p, limit);
        if (p >= limit || *p == ']') break;
        if (*p == ',') { ++p; continue; }
        const char* next = NULL;
        if (!ReadJsonString(p, limit, outBuf + n * stride, (size_t)stride, &next)) {
            outBuf[n * stride] = 0;
            p = SkipJsonValue(p, limit);
        } else {
            p = next;
        }
        ++n;
    }
    return n;
}

static void ParseIsoDateTime(const char* s, int& y, int& m, int& d, int& hh, int& mm) {
    y = m = d = hh = mm = 0;
    if (!s || strlen(s) < 10) return;
    y = atoi(s);
    m = atoi(s + 5);
    d = atoi(s + 8);
    if (strlen(s) >= 16) {
        hh = atoi(s + 11);
        mm = atoi(s + 14);
    }
}

static void ExtractHHMM(const char* iso, char out[8]) {
    if (iso && strlen(iso) >= 16) {
        memcpy(out, iso + 11, 5);
        out[5] = 0;
    } else {
        strcpy(out, "--:--");
    }
}

// ---- Main Open-Meteo v4 Forecast Parser ----
bool ParseOpenMeteoForecastV4(const char* json, size_t jsonLen,
                              const char* stationName, const char* country,
                              double lat, double lon,
                              WeatherData& out) {
    out.Reset();
    if (!json || jsonLen < 20) return false;
    const char* end = json + jsonLen;

    if (stationName && stationName[0]) {
        strncpy(out.stationName, stationName, sizeof(out.stationName) - 1);
    } else {
        strcpy(out.stationName, "London");
    }
    if (country && country[0]) {
        strncpy(out.country, country, sizeof(out.country) - 1);
    }
    out.lat = lat;
    out.lon = lon;

    // 1. Parse "current" object
    const char* curObj = FindObjectKey(json, end, "current");
    if (!curObj || *curObj != '{') return false;
    const char* curEnd = SkipJsonValue(curObj, end);

    const char* v = NULL;
    double dv = 0.0;
    if ((v = FindObjectKey(curObj, curEnd, "time")) != NULL) {
        ReadJsonString(v, curEnd, out.obsTime, sizeof(out.obsTime), NULL);
        ParseIsoDateTime(out.obsTime, out.year, out.month, out.day, out.hour, out.minute);
        out.weekday = CalcWeekday(out.year, out.month, out.day);
        sprintf(out.updatedLabel, "%02d:%02d %02d/%02d", out.hour, out.minute, out.day, out.month);
    }
    if ((v = FindObjectKey(curObj, curEnd, "temperature_2m")) != NULL && ReadJsonDouble(v, curEnd, dv, NULL))
        out.temp = dv;
    if ((v = FindObjectKey(curObj, curEnd, "apparent_temperature")) != NULL && ReadJsonDouble(v, curEnd, dv, NULL))
        out.feelsLike = dv;
    else
        out.feelsLike = out.temp;
    if ((v = FindObjectKey(curObj, curEnd, "relative_humidity_2m")) != NULL && ReadJsonDouble(v, curEnd, dv, NULL))
        out.humidity = (int)(dv + 0.5);
    if ((v = FindObjectKey(curObj, curEnd, "is_day")) != NULL && ReadJsonDouble(v, curEnd, dv, NULL))
        out.isDay = (dv >= 0.5) ? 1 : 0;
    if ((v = FindObjectKey(curObj, curEnd, "precipitation")) != NULL && ReadJsonDouble(v, curEnd, dv, NULL))
        out.precip = dv;
    if ((v = FindObjectKey(curObj, curEnd, "weather_code")) != NULL && ReadJsonDouble(v, curEnd, dv, NULL))
        out.wmoCode = (int)(dv + 0.5);
    if ((v = FindObjectKey(curObj, curEnd, "cloud_cover")) != NULL && ReadJsonDouble(v, curEnd, dv, NULL))
        out.cloudCover = (int)(dv + 0.5);
    if ((v = FindObjectKey(curObj, curEnd, "wind_speed_10m")) != NULL && ReadJsonDouble(v, curEnd, dv, NULL))
        out.windKmh = dv;
    if ((v = FindObjectKey(curObj, curEnd, "wind_direction_10m")) != NULL && ReadJsonDouble(v, curEnd, dv, NULL))
        out.windDirDeg = ((int)(dv + 0.5) % 360 + 360) % 360;

    // Astronomical lunar phase
    if (out.year >= 2000) {
        ComputeMoonPhase(out.year, out.month, out.day, out.hour, out.minute,
                         out.moonPhase, out.moonAgeDays, out.moonIllumPct, out.moonPhaseId);
    }

    // 2. Parse "daily" object (up to 10 days)
    const char* dailyObj = FindObjectKey(json, end, "daily");
    if (dailyObj && *dailyObj == '{') {
        const char* dEnd = SkipJsonValue(dailyObj, end);
        char dTimes[10][16];
        char dRise[10][24];
        char dSet[10][24];
        double dWmo[10], dMax[10], dMin[10], dUv[10], dPrec[10], dProb[10], dWind[10], dDir[10];
        memset(dTimes, 0, sizeof(dTimes));
        memset(dRise, 0, sizeof(dRise));
        memset(dSet, 0, sizeof(dSet));
        memset(dWmo, 0, sizeof(dWmo));
        memset(dMax, 0, sizeof(dMax));
        memset(dMin, 0, sizeof(dMin));
        memset(dUv, 0, sizeof(dUv));
        memset(dPrec, 0, sizeof(dPrec));
        memset(dProb, 0, sizeof(dProb));
        memset(dWind, 0, sizeof(dWind));
        memset(dDir, 0, sizeof(dDir));

        int dc = 0;
        if ((v = FindObjectKey(dailyObj, dEnd, "time")) != NULL)
            dc = ParseStringArray(v, dEnd, &dTimes[0][0], 16, 10);
        if ((v = FindObjectKey(dailyObj, dEnd, "weather_code")) != NULL)
            ParseDoubleArray(v, dEnd, dWmo, 10);
        if ((v = FindObjectKey(dailyObj, dEnd, "temperature_2m_max")) != NULL)
            ParseDoubleArray(v, dEnd, dMax, 10);
        if ((v = FindObjectKey(dailyObj, dEnd, "temperature_2m_min")) != NULL)
            ParseDoubleArray(v, dEnd, dMin, 10);
        if ((v = FindObjectKey(dailyObj, dEnd, "sunrise")) != NULL)
            ParseStringArray(v, dEnd, &dRise[0][0], 24, 10);
        if ((v = FindObjectKey(dailyObj, dEnd, "sunset")) != NULL)
            ParseStringArray(v, dEnd, &dSet[0][0], 24, 10);
        if ((v = FindObjectKey(dailyObj, dEnd, "uv_index_max")) != NULL)
            ParseDoubleArray(v, dEnd, dUv, 10);
        if ((v = FindObjectKey(dailyObj, dEnd, "precipitation_sum")) != NULL)
            ParseDoubleArray(v, dEnd, dPrec, 10);
        if ((v = FindObjectKey(dailyObj, dEnd, "precipitation_probability_max")) != NULL)
            ParseDoubleArray(v, dEnd, dProb, 10);
        if ((v = FindObjectKey(dailyObj, dEnd, "wind_speed_10m_max")) != NULL)
            ParseDoubleArray(v, dEnd, dWind, 10);
        if ((v = FindObjectKey(dailyObj, dEnd, "wind_direction_10m_dominant")) != NULL)
            ParseDoubleArray(v, dEnd, dDir, 10);

        out.dailyCount = dc;
        for (int i = 0; i < dc; ++i) {
            DailyPoint& dp = out.daily[i];
            strncpy(dp.dateStr, dTimes[i], sizeof(dp.dateStr) - 1);
            int hh = 0, mm = 0;
            ParseIsoDateTime(dp.dateStr, dp.year, dp.month, dp.day, hh, mm);
            dp.weekday = CalcWeekday(dp.year, dp.month, dp.day);
            dp.wmo = (int)(dWmo[i] + 0.5);
            dp.tempMax = dMax[i];
            dp.tempMin = dMin[i];
            ExtractHHMM(dRise[i], dp.sunrise);
            ExtractHHMM(dSet[i], dp.sunset);
            dp.uvMax = dUv[i];
            dp.precipSum = dPrec[i];
            dp.rainProbMax = (int)(dProb[i] + 0.5);
            dp.windKmhMax = dWind[i];
            dp.windDirDom = ((int)(dDir[i] + 0.5) % 360 + 360) % 360;
        }
        if (dc > 0) {
            out.todayMax = out.daily[0].tempMax;
            out.todayMin = out.daily[0].tempMin;
            out.uvMax = out.daily[0].uvMax;
            strcpy(out.sunrise, out.daily[0].sunrise);
            strcpy(out.sunset, out.daily[0].sunset);
            out.rainProb = out.daily[0].rainProbMax; // overridden below with exact current hour!
        }
    }

    // 3. Parse "hourly" object (heap-allocated temp arrays to keep Symbian stack tiny!)
    const char* hObj = FindObjectKey(json, end, "hourly");
    if (hObj && *hObj == '{') {
        const char* hEnd = SkipJsonValue(hObj, end);
        const int kMaxRaw = 120; // 5 days of hourly data is plenty for 48h detailed view
        char* hTimes = (char*)calloc((size_t)kMaxRaw, 20);
        double* hTemp = (double*)calloc((size_t)kMaxRaw, sizeof(double));
        double* hHum  = (double*)calloc((size_t)kMaxRaw, sizeof(double));
        double* hProb = (double*)calloc((size_t)kMaxRaw, sizeof(double));
        double* hPrec = (double*)calloc((size_t)kMaxRaw, sizeof(double));
        double* hWmo  = (double*)calloc((size_t)kMaxRaw, sizeof(double));
        double* hCld  = (double*)calloc((size_t)kMaxRaw, sizeof(double));
        double* hUv   = (double*)calloc((size_t)kMaxRaw, sizeof(double));
        double* hWind = (double*)calloc((size_t)kMaxRaw, sizeof(double));
        double* hDir  = (double*)calloc((size_t)kMaxRaw, sizeof(double));
        double* hDay  = (double*)calloc((size_t)kMaxRaw, sizeof(double));

        if (hTimes && hTemp && hHum && hProb && hPrec && hWmo && hCld && hUv && hWind && hDir && hDay) {
            int hc = 0;
            if ((v = FindObjectKey(hObj, hEnd, "time")) != NULL)
                hc = ParseStringArray(v, hEnd, hTimes, 20, kMaxRaw);
            if ((v = FindObjectKey(hObj, hEnd, "temperature_2m")) != NULL)
                ParseDoubleArray(v, hEnd, hTemp, kMaxRaw);
            if ((v = FindObjectKey(hObj, hEnd, "relative_humidity_2m")) != NULL)
                ParseDoubleArray(v, hEnd, hHum, kMaxRaw);
            if ((v = FindObjectKey(hObj, hEnd, "precipitation_probability")) != NULL)
                ParseDoubleArray(v, hEnd, hProb, kMaxRaw);
            if ((v = FindObjectKey(hObj, hEnd, "precipitation")) != NULL)
                ParseDoubleArray(v, hEnd, hPrec, kMaxRaw);
            if ((v = FindObjectKey(hObj, hEnd, "weather_code")) != NULL)
                ParseDoubleArray(v, hEnd, hWmo, kMaxRaw);
            if ((v = FindObjectKey(hObj, hEnd, "cloud_cover")) != NULL)
                ParseDoubleArray(v, hEnd, hCld, kMaxRaw);
            if ((v = FindObjectKey(hObj, hEnd, "uv_index")) != NULL)
                ParseDoubleArray(v, hEnd, hUv, kMaxRaw);
            if ((v = FindObjectKey(hObj, hEnd, "wind_speed_10m")) != NULL)
                ParseDoubleArray(v, hEnd, hWind, kMaxRaw);
            if ((v = FindObjectKey(hObj, hEnd, "wind_direction_10m")) != NULL)
                ParseDoubleArray(v, hEnd, hDir, kMaxRaw);
            if ((v = FindObjectKey(hObj, hEnd, "is_day")) != NULL)
                ParseDoubleArray(v, hEnd, hDay, kMaxRaw);

            // Locate current hour index
            int startIdx = 0;
            char targetPrefix[14];
            sprintf(targetPrefix, "%04d-%02d-%02dT%02d", out.year, out.month, out.day, out.hour);
            for (int i = 0; i < hc; ++i) {
                if (strncmp(hTimes + i * 20, targetPrefix, 13) >= 0) {
                    startIdx = i;
                    break;
                }
            }
            if (startIdx < hc) {
                out.rainProb = (int)(hProb[startIdx] + 0.5);
                out.uvIndex = hUv[startIdx];
            }

            int outIdx = 0;
            for (int i = startIdx; i < hc && outIdx < WeatherData::kMaxHourly; ++i) {
                HourlyPoint& hp = out.hourly[outIdx++];
                strncpy(hp.timeStr, hTimes + i * 20, sizeof(hp.timeStr) - 1);
                int mm = 0;
                ParseIsoDateTime(hp.timeStr, hp.year, hp.month, hp.day, hp.hour, mm);
                hp.temp = hTemp[i];
                hp.humidity = (int)(hHum[i] + 0.5);
                hp.rainProb = (int)(hProb[i] + 0.5);
                hp.precip = hPrec[i];
                hp.wmo = (int)(hWmo[i] + 0.5);
                hp.cloud = (int)(hCld[i] + 0.5);
                hp.uv = hUv[i];
                hp.windKmh = hWind[i];
                hp.windDir = ((int)(hDir[i] + 0.5) % 360 + 360) % 360;
                hp.isDay = (hDay[i] >= 0.5) ? 1 : 0;
            }
            out.hourlyCount = outIdx;
        }
        free(hTimes); free(hTemp); free(hHum); free(hProb); free(hPrec);
        free(hWmo); free(hCld); free(hUv); free(hWind); free(hDir); free(hDay);
    }

    out.valid = true;
    return true;
}

// ---- Geocoding JSON Parser ----
int ParseOpenMeteoGeoV4(const char* json, size_t jsonLen, GeoPlace* outPlaces, int maxPlaces) {
    if (!json || jsonLen < 10 || !outPlaces || maxPlaces <= 0) return 0;
    const char* end = json + jsonLen;
    const char* res = FindObjectKey(json, end, "results");
    if (!res || *res != '[') return 0;
    const char* p = res + 1;
    int count = 0;
    while (p < end && count < maxPlaces) {
        p = SkipWs(p, end);
        if (p >= end || *p == ']') break;
        if (*p == ',') { ++p; continue; }
        if (*p != '{') { p = SkipJsonValue(p, end); continue; }
        const char* objEnd = SkipJsonValue(p, end);

        GeoPlace gp;
        memset(&gp, 0, sizeof(gp));
        const char* v = NULL;
        if ((v = FindObjectKey(p, objEnd, "name")) != NULL)
            ReadJsonString(v, objEnd, gp.name, sizeof(gp.name), NULL);
        if ((v = FindObjectKey(p, objEnd, "admin1")) != NULL)
            ReadJsonString(v, objEnd, gp.admin, sizeof(gp.admin), NULL);
        if ((v = FindObjectKey(p, objEnd, "country")) != NULL)
            ReadJsonString(v, objEnd, gp.country, sizeof(gp.country), NULL);
        double lat = 0.0, lon = 0.0;
        bool hasLat = (v = FindObjectKey(p, objEnd, "latitude")) != NULL && ReadJsonDouble(v, objEnd, lat, NULL);
        bool hasLon = (v = FindObjectKey(p, objEnd, "longitude")) != NULL && ReadJsonDouble(v, objEnd, lon, NULL);
        if (gp.name[0] && hasLat && hasLon) {
            gp.lat = lat;
            gp.lon = lon;
            outPlaces[count++] = gp;
        }
        p = objEnd;
    }
    return count;
}

// ---- Offline Foreca city.d01 Search ----
// Format: "id;name;...;lon;lat;..." per line
int SearchOfflineCityD01(const uint8_t* cityData, size_t cityLen,
                         const char* query, GeoPlace* outPlaces, int maxPlaces) {
    if (!cityData || cityLen == 0 || !query || !query[0] || !outPlaces || maxPlaces <= 0) return 0;
    char qLow[64];
    size_t qLen = strlen(query);
    if (qLen >= sizeof(qLow)) qLen = sizeof(qLow) - 1;
    for (size_t i = 0; i < qLen; ++i) {
        char c = query[i];
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        qLow[i] = c;
    }
    qLow[qLen] = 0;

    int count = 0;
    size_t pos = 0;
    while (pos < cityLen && count < maxPlaces) {
        size_t nl = pos;
        while (nl < cityLen && cityData[nl] != '\n' && cityData[nl] != '\r') ++nl;
        size_t lineLen = nl - pos;
        if (lineLen > 10 && lineLen < 240) {
            char line[256];
            memcpy(line, cityData + pos, lineLen);
            line[lineLen] = 0;
            // Parse fields separated by ';'
            char* f[8];
            int nf = 0;
            char* s = line;
            while (nf < 8) {
                f[nf++] = s;
                char* sc = strchr(s, ';');
                if (!sc) break;
                *sc = 0;
                s = sc + 1;
            }
            if (nf >= 6) {
                // f[1]=city name, f[3]=lon, f[4]=lat (or f[4]=lon, f[5]=lat)
                if (StrCaseContains(f[1], strlen(f[1]), qLow)) {
                    double lon = atof(f[3]);
                    double lat = atof(f[4]);
                    if (lat >= -90.0 && lat <= 90.0 && lon >= -180.0 && lon <= 180.0 &&
                        (lat != 0.0 || lon != 0.0)) {
                        GeoPlace gp;
                        memset(&gp, 0, sizeof(gp));
                        strncpy(gp.name, f[1], sizeof(gp.name) - 1);
                        strncpy(gp.country, f[2], sizeof(gp.country) - 1);
                        gp.lat = lat;
                        gp.lon = lon;
                        outPlaces[count++] = gp;
                    }
                }
            }
        }
        pos = nl + 1;
    }
    return count;
}

// ---- Localized UI Strings (runtime EN/AR when APP_LANG_EN_AR) ----
static const char* WmoDescriptionEn(int wmo, int isDay) {
    switch (wmo) {
        case 0:  return isDay ? "Clear sky" : "Clear night";
        case 1:  return "Mainly clear";
        case 2:  return "Partly cloudy";
        case 3:  return "Overcast";
        case 45: return "Fog";
        case 48: return "Rime fog";
        case 51: return "Light drizzle";
        case 53: return "Drizzle";
        case 55: return "Dense drizzle";
        case 56:
        case 57: return "Freezing drizzle";
        case 61: return "Light rain";
        case 63: return "Moderate rain";
        case 65: return "Heavy rain";
        case 66:
        case 67: return "Freezing rain";
        case 71:
        case 73:
        case 75:
        case 77: return "Snow";
        case 80: return "Light showers";
        case 81: return "Showers";
        case 82: return "Heavy showers";
        case 85:
        case 86: return "Snow showers";
        case 95: return "Thunderstorm";
        case 96:
        case 99: return "Storm & hail";
        default: return "Cloudy";
    }
}

static const char* WmoDescriptionAr(int wmo, int isDay) {
    switch (wmo) {
        case 0:  return isDay ? "سماء صافية" : "ليلة صافية";
        case 1:  return "صافي غالبا";
        case 2:  return "غائم جزئيا";
        case 3:  return "غائم كليا";
        case 45: return "ضباب";
        case 48: return "ضباب كثيف";
        case 51: return "رذاذ خفيف";
        case 53: return "رذاذ";
        case 55: return "رذاذ كثيف";
        case 56:
        case 57: return "رذاذ متجمد";
        case 61: return "مطر خفيف";
        case 63: return "مطر متوسط";
        case 65: return "مطر غزير";
        case 66:
        case 67: return "مطر متجمد";
        case 71:
        case 73:
        case 75:
        case 77: return "ثلوج";
        case 80: return "زخات خفيفة";
        case 81: return "زخات مطر";
        case 82: return "زخات غزيرة";
        case 85:
        case 86: return "زخات ثلج";
        case 95: return "عاصفة رعدية";
        case 96:
        case 99: return "رعد وبرد";
        default: return "غائم";
    }
}

const char* WmoDescriptionVi(int wmo, int isDay, int aLang) {
    return (aLang == 1) ? WmoDescriptionAr(wmo, isDay) : WmoDescriptionEn(wmo, isDay);
}

const char* WindDirVi(int deg, int aLang) {
    int idx = (((deg % 360) + 360) % 360 + 22) / 45;
    idx %= 8;
    static const char* const kDirsEn[8] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
    static const char* const kDirsAr[8] = { "ش", "ش ق", "ق", "ج ق", "ج", "ج غ", "غ", "ش غ" };
    return (aLang == 1) ? kDirsAr[idx] : kDirsEn[idx];
}

const char* MoonPhaseVi(int phaseId, int aLang) {
    if (aLang == 1) {
        switch (phaseId) {
            case 0: return "محاق";
            case 1: return "هلال";
            case 2: return "تربيع";
            case 3: return "أحدب";
            case 4: return "بدر";
            case 5: return "أحدب";
            case 6: return "تربيع";
            case 7: return "هلال";
            default: return "قمر";
        }
    }
    switch (phaseId) {
        case 0: return "New Moon";
        case 1: return "Crescent";
        case 2: return "Half Moon";
        case 3: return "Gibbous";
        case 4: return "Full Moon";
        case 5: return "Gibbous";
        case 6: return "Half Moon";
        case 7: return "Crescent";
        default: return "Moon";
    }
}

const char* UvLevelVi(double uv, int aLang) {
    if (aLang == 1) {
        if (uv < 3.0)  return "منخفض";
        if (uv < 6.0)  return "متوسط";
        if (uv < 8.0)  return "مرتفع";
        if (uv < 11.0) return "عالي";
        return "شديد";
    }
    if (uv < 3.0)  return "Low";
    if (uv < 6.0)  return "Mod";
    if (uv < 8.0)  return "High";
    if (uv < 11.0) return "V.High";
    return "Extr";
}

const char* WeekdayVi(int wd, int aLang) {
    if (wd < 0 || wd > 6) wd = 0;
    static const char* const kWdEn[7] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
    static const char* const kWdAr[7] = { "أحد", "اثنين", "ثلاثاء", "أربعاء", "خميس", "جمعة", "سبت" };
    return (aLang == 1) ? kWdAr[wd] : kWdEn[wd];
}

// ---- UTF-8 <-> UCS-2 Converters ----
int Utf8ToUcs2(const char* utf8, uint16_t* out, int maxChars) {
    if (!utf8 || !out || maxChars <= 0) return 0;
    int w = 0;
    const unsigned char* p = (const unsigned char*)utf8;
    while (*p && w < maxChars) {
        unsigned char c = *p++;
        if (c < 0x80) {
            out[w++] = (uint16_t)c;
        } else if ((c & 0xE0) == 0xC0 && p[0]) {
            uint16_t ch = (uint16_t)(((c & 0x1F) << 6) | (p[0] & 0x3F));
            ++p;
            out[w++] = ch;
        } else if ((c & 0xF0) == 0xE0 && p[0] && p[1]) {
            uint16_t ch = (uint16_t)(((c & 0x0F) << 12) | ((p[0] & 0x3F) << 6) | (p[1] & 0x3F));
            p += 2;
            out[w++] = ch;
        } else if ((c & 0xF8) == 0xF0 && p[0] && p[1] && p[2]) {
            p += 3;
            out[w++] = '?';
        } else {
            out[w++] = '?';
        }
    }
    return w;
}

int Ucs2ToUtf8(const uint16_t* ucs2, int ucs2Len, char* out, int maxBytes) {
    if (!ucs2 || !out || maxBytes <= 1) return 0;
    int w = 0;
    for (int i = 0; i < ucs2Len; ++i) {
        uint16_t ch = ucs2[i];
        if (ch < 0x80) {
            if (w + 1 >= maxBytes) break;
            out[w++] = (char)ch;
        } else if (ch < 0x800) {
            if (w + 2 >= maxBytes) break;
            out[w++] = (char)(0xC0 | (ch >> 6));
            out[w++] = (char)(0x80 | (ch & 0x3F));
        } else {
            if (w + 3 >= maxBytes) break;
            out[w++] = (char)(0xE0 | (ch >> 12));
            out[w++] = (char)(0x80 | ((ch >> 6) & 0x3F));
            out[w++] = (char)(0x80 | (ch & 0x3F));
        }
    }
    out[w] = 0;
    return w;
}
