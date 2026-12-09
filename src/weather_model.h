#ifndef WEATHER_MODEL_H
#define WEATHER_MODEL_H

#include <stddef.h>
#include <stdint.h>

struct ByteBuf {
    uint8_t* data;
    size_t len;
    size_t cap;

    ByteBuf();
    ~ByteBuf();
    void Clear();
    bool Reserve(size_t need);
    bool Append(const void* p, size_t n);
    bool AppendStr(const char* s);
    bool AppendChar(char c);
    bool AppendInt(int v);
    bool AppendDouble1(double v);

private:
    ByteBuf(const ByteBuf&);
    ByteBuf& operator=(const ByteBuf&);
};

struct HourlyPoint {
    char timeStr[20];   // "YYYY-MM-DDTHH:MM"
    int year, month, day, hour;
    double temp;
    int humidity;
    int rainProb;
    double precip;
    double uv;
    double windKmh;
    int windDir;
    int cloud;
    int wmo;
    int isDay;
};

struct DailyPoint {
    char dateStr[16];   // "YYYY-MM-DD"
    int year, month, day, weekday; // 0=Sun, 1=Mon .. 6=Sat
    int wmo;
    double tempMax;
    double tempMin;
    char sunrise[8];    // "HH:MM"
    char sunset[8];     // "HH:MM"
    double uvMax;
    double precipSum;
    int rainProbMax;
    double windKmhMax;
    int windDirDom;
};

struct WeatherData {
    bool valid;
    char stationName[64];
    char country[40];
    double lat;
    double lon;

    char obsTime[20];      // "YYYY-MM-DDTHH:MM"
    char updatedLabel[24]; // "HH:MM dd/MM"
    int year, month, day, hour, minute, weekday;

    // 12 current weather metrics
    double temp;           // Current temperature (C)
    double feelsLike;      // Feels-like temperature (C)
    double todayMax;       // Daily high temperature (C)
    double todayMin;       // Daily low temperature (C)
    int rainProb;          // Precipitation probability (%)
    double precip;         // Precipitation amount (mm)
    int humidity;          // Relative humidity (%)
    double uvIndex;        // Current UV index
    double uvMax;          // Daily maximum UV index
    double windKmh;        // Wind speed (km/h)
    int windDirDeg;        // Wind direction (0..359 deg)
    int cloudCover;        // Cloud cover (%)
    char sunrise[8];       // Sunrise "HH:MM"
    char sunset[8];        // Sunset "HH:MM"
    int wmoCode;           // WMO weather code
    int isDay;             // 1 = day, 0 = night

    // Astronomical lunar phase (computed from date/time)
    double moonPhase;      // [0.0, 1.0): 0=new, 0.25=first qtr, 0.5=full, 0.75=last qtr
    double moonAgeDays;    // 0.0 .. 29.53
    int moonIllumPct;      // 0..100 %
    int moonPhaseId;       // 0..7

    static const int kMaxHourly = 48;
    HourlyPoint hourly[kMaxHourly];
    int hourlyCount;

    static const int kMaxDaily = 10;
    DailyPoint daily[kMaxDaily];
    int dailyCount;

    void Reset();
};

struct GeoPlace {
    char name[64];
    char admin[48];
    char country[40];
    double lat;
    double lon;
};

// Compute astronomical lunar phase from UTC/local civil date & time.
void ComputeMoonPhase(int year, int month, int day, int hour, int minute,
                      double& outPhase, double& outAgeDays,
                      int& outIllumPct, int& outPhaseId);

// Day of week: 0=Sunday, 1=Monday, ..., 6=Saturday.
int CalcWeekday(int year, int month, int day);

// Build Open-Meteo HTTP paths (port 80 HTTP/1.0 compatible).
bool BuildForecastPathV4(double lat, double lon, ByteBuf& outPath);
bool BuildGeoSearchPathV4(const char* queryUtf8, ByteBuf& outPath, int aLang = 0);

// Parse raw HTTP/1.x response into status code + body (handles chunked transfer).
bool ParseHttpResponseV4(const uint8_t* raw, size_t rawLen, int& httpStatus, ByteBuf& outBody);

// Parse Open-Meteo forecast JSON into WeatherData.
bool ParseOpenMeteoForecastV4(const char* json, size_t jsonLen,
                              const char* stationName, const char* country,
                              double lat, double lon,
                              WeatherData& out);

// Parse Open-Meteo geocoding JSON into GeoPlace array (returns count <= maxPlaces).
int ParseOpenMeteoGeoV4(const char* json, size_t jsonLen, GeoPlace* outPlaces, int maxPlaces);

// Search offline Foreca city.d01 database by substring (case-insensitive ASCII).
int SearchOfflineCityD01(const uint8_t* cityData, size_t cityLen,
                         const char* query, GeoPlace* outPlaces, int maxPlaces);

// UTF-8 localized strings for UI labels (aLang: 0=EN, 1=AR in bilingual build).
const char* WmoDescriptionVi(int wmoCode, int isDay, int aLang = 0);
const char* WindDirVi(int deg, int aLang = 0);
const char* MoonPhaseVi(int phaseId, int aLang = 0);
const char* UvLevelVi(double uv, int aLang = 0);
const char* WeekdayVi(int weekday, int aLang = 0);

// Convert UTF-8 byte string to UCS-2 (UTF-16LE code units); returns number of uint16 written.
int Utf8ToUcs2(const char* utf8, uint16_t* out, int maxChars);

// Convert UCS-2 to UTF-8 (null-terminated); returns bytes written.
int Ucs2ToUtf8(const uint16_t* ucs2, int ucs2Len, char* out, int maxBytes);

#endif // WEATHER_MODEL_H
