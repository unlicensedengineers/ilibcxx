#pragma once

// Time zones for what people see (clocks, dates, calendars): a table of
// zones with their standard offset and daylight-saving rule (the EU's, the
// USA's, south-east Australia's, New Zealand's). The system's zone is the
// setting time.zone ("Europe/Amsterdam"; UTC when unset or unknown), the
// clock style time.24h (1, the default: 24-hour) and the week's first day
// time.week-start ("monday", the default, or "sunday"). The kernel keeps
// UTC; only the display is local.
//
// Not for programs the settings service itself depends on: reading the
// setting asks settings-manager.

#include <cstdint.hpp>
#include <cstring.hpp>
#include <syscall.hpp>
#include <instantos/settings.h>

namespace std {
namespace tz {

enum Rule : std::uint8_t { None, EU, US, AU, NZ };

struct Zone {
    const char* name;      // "Europe/Amsterdam"
    const char* label;     // "Amsterdam, Berlin, Paris"
    std::int16_t offset;   // standard time, minutes east of UTC
    Rule rule;
};

inline constexpr Zone kZones[] = {
    { "UTC", "Coordinated Universal Time", 0, None },
    { "Europe/London", "London, Dublin, Lisbon", 0, EU },
    { "Europe/Amsterdam", "Amsterdam, Berlin, Paris", 60, EU },
    { "Europe/Brussels", "Brussels, Madrid, Rome", 60, EU },
    { "Europe/Stockholm", "Stockholm, Oslo, Copenhagen", 60, EU },
    { "Europe/Warsaw", "Warsaw, Prague, Vienna", 60, EU },
    { "Europe/Athens", "Athens, Helsinki, Kyiv", 120, EU },
    { "Europe/Istanbul", "Istanbul", 180, None },
    { "Europe/Moscow", "Moscow", 180, None },
    { "Asia/Dubai", "Dubai", 240, None },
    { "Asia/Kolkata", "Kolkata, Mumbai, New Delhi", 330, None },
    { "Asia/Bangkok", "Bangkok, Jakarta", 420, None },
    { "Asia/Shanghai", "Beijing, Shanghai, Singapore", 480, None },
    { "Asia/Tokyo", "Tokyo, Seoul", 540, None },
    { "Australia/Sydney", "Sydney, Melbourne", 600, AU },
    { "Pacific/Auckland", "Auckland", 720, NZ },
    { "America/Sao_Paulo", "Sao Paulo", -180, None },
    { "America/New_York", "New York, Toronto", -300, US },
    { "America/Chicago", "Chicago", -360, US },
    { "America/Denver", "Denver", -420, US },
    { "America/Phoenix", "Phoenix", -420, None },
    { "America/Los_Angeles", "Los Angeles, Vancouver", -480, US },
    { "America/Anchorage", "Anchorage", -540, US },
    { "Pacific/Honolulu", "Honolulu", -600, None },
};
inline constexpr int kZoneCount = static_cast<int>(sizeof(kZones) / sizeof(kZones[0]));

// Days since 1970-01-01 of a civil date (Howard Hinnant's algorithm).
inline std::int64_t days_from_civil(std::int64_t y, unsigned m, unsigned d) {
    y -= m <= 2;
    const std::int64_t era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned doy = (153 * (m > 2 ? m - 3 : m + 9) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + static_cast<std::int64_t>(doe) - 719468;
}

// 0 Sunday .. 6 Saturday.
inline int weekday(std::int64_t days) { return static_cast<int>(((days % 7) + 11) % 7); }

// The day (since 1970) of the nth (1..) Sunday of a month, or the last (n = 0).
inline std::int64_t sunday(std::int64_t year, unsigned month, int n) {
    if (n == 0) {
        static const unsigned kLen[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
        unsigned len = kLen[month - 1];
        if (month == 2 && ((year % 4 == 0 && year % 100 != 0) || year % 400 == 0)) ++len;
        const std::int64_t last = days_from_civil(year, month, len);
        return last - weekday(last);
    }
    const std::int64_t first = days_from_civil(year, month, 1);
    return first + (7 - weekday(first)) % 7 + 7 * (n - 1);
}

// The civil year of a time (seconds since 1970).
inline std::int64_t year_of(std::int64_t seconds) {
    std::int64_t days = seconds / 86400;
    if (seconds % 86400 < 0) --days;
    days += 719468;
    const std::int64_t era = (days >= 0 ? days : days - 146096) / 146097;
    const unsigned doe = static_cast<unsigned>(days - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    return static_cast<std::int64_t>(yoe) + era * 400 + (mp >= 10 ? 1 : 0);
}

// Whether daylight-saving time is in effect at `unix` in the zone.
inline bool is_dst(const Zone& z, std::int64_t unix) {
    const std::int64_t year = year_of(unix + z.offset * 60);
    const std::int64_t standard = z.offset * 60;
    std::int64_t start = 0, end = 0;   // UTC seconds
    switch (z.rule) {
    case EU:   // last Sunday of March to the last of October, 01:00 UTC
        start = sunday(year, 3, 0) * 86400 + 3600;
        end = sunday(year, 10, 0) * 86400 + 3600;
        return unix >= start && unix < end;
    case US:   // second Sunday of March 02:00 to the first of November 02:00 (local)
        start = sunday(year, 3, 2) * 86400 + 2 * 3600 - standard;
        end = sunday(year, 11, 1) * 86400 + 2 * 3600 - standard - 3600;
        return unix >= start && unix < end;
    case AU:   // first Sunday of October 02:00 to the first of April 03:00 (local)
        start = sunday(year, 10, 1) * 86400 + 2 * 3600 - standard;
        end = sunday(year, 4, 1) * 86400 + 3 * 3600 - standard - 3600;
        return unix >= start || unix < end;
    case NZ:   // last Sunday of September 02:00 to the first of April 03:00 (local)
        start = sunday(year, 9, 0) * 86400 + 2 * 3600 - standard;
        end = sunday(year, 4, 1) * 86400 + 3 * 3600 - standard - 3600;
        return unix >= start || unix < end;
    case None:
        break;
    }
    return false;
}

inline int offset_minutes(const Zone& z, std::int64_t unix) { return z.offset + (is_dst(z, unix) ? 60 : 0); }

inline const Zone* find(const char* name) {
    for (const Zone& z : kZones) {
        if (std::strcmp(z.name, name) == 0) return &z;
    }
    return nullptr;
}

// The system's settings (time.zone, time.24h, time.week-start), read again
// when the settings change.
struct Prefs {
    const Zone* zone;
    bool h24;
    bool sundayFirst;
};
inline const Prefs& prefs() {
    static Prefs p = { &kZones[0], true, false };
    static std::int32_t seen = -1;
    const std::int32_t seq = is_sequence();
    if (seq != seen) {
        seen = seq;
        char name[48] = {};
        const Zone* z = is_get("time.zone", name, sizeof(name)) > 0 ? find(name) : nullptr;
        p.zone = z ? z : &kZones[0];
        p.h24 = is_get_int("time.24h", 1) != 0;
        char week[16] = {};
        p.sundayFirst = is_get("time.week-start", week, sizeof(week)) > 0 && std::strcmp(week, "sunday") == 0;
    }
    return p;
}

// Local time: UTC seconds plus the zone's offset at that moment.
inline std::int64_t local(std::int64_t unix) { return unix + offset_minutes(*prefs().zone, unix) * 60; }
inline std::int64_t local_now() { return local(static_cast<std::int64_t>(std::getunixtime())); }

// "UTC+1", "UTC-3:30", "UTC" for the zone at that moment.
inline void offset_text(char* out, std::size_t size, const Zone& z, std::int64_t unix) {
    const int m = offset_minutes(z, unix);
    char text[16] = "UTC";
    std::size_t n = 3;
    if (m != 0) {
        text[n++] = m < 0 ? '-' : '+';
        const int a = m < 0 ? -m : m;
        if (a / 60 >= 10) text[n++] = static_cast<char>('0' + a / 600);
        text[n++] = static_cast<char>('0' + a / 60 % 10);
        if (a % 60) {
            text[n++] = ':';
            text[n++] = static_cast<char>('0' + a % 60 / 10);
            text[n++] = static_cast<char>('0' + a % 10);
        }
    }
    text[n] = 0;
    std::size_t i = 0;
    for (; text[i] && i + 1 < size; ++i) out[i] = text[i];
    if (size) out[i] = 0;
}

// "14:05" or "2:05 PM" as the clock style says (with seconds when asked).
inline void clock_text(char* out, std::size_t size, std::int64_t localSeconds, bool seconds) {
    std::int64_t s = localSeconds % 86400;
    if (s < 0) s += 86400;
    int h = static_cast<int>(s / 3600);
    const int m = static_cast<int>(s / 60 % 60);
    const int sec = static_cast<int>(s % 60);
    const bool h24 = prefs().h24;
    const bool pm = h >= 12;
    char text[16];
    std::size_t n = 0;
    if (!h24) {
        h = h % 12 == 0 ? 12 : h % 12;
        if (h >= 10) text[n++] = static_cast<char>('0' + h / 10);
        text[n++] = static_cast<char>('0' + h % 10);
    } else {
        text[n++] = static_cast<char>('0' + h / 10);
        text[n++] = static_cast<char>('0' + h % 10);
    }
    text[n++] = ':';
    text[n++] = static_cast<char>('0' + m / 10);
    text[n++] = static_cast<char>('0' + m % 10);
    if (seconds) {
        text[n++] = ':';
        text[n++] = static_cast<char>('0' + sec / 10);
        text[n++] = static_cast<char>('0' + sec % 10);
    }
    if (!h24) {
        text[n++] = ' ';
        text[n++] = pm ? 'P' : 'A';
        text[n++] = 'M';
    }
    text[n] = 0;
    std::size_t i = 0;
    for (; text[i] && i + 1 < size; ++i) out[i] = text[i];
    if (size) out[i] = 0;
}

}  // namespace tz
}  // namespace std
