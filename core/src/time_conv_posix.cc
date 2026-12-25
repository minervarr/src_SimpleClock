// The production TimeConv. <ctime> only: mktime/localtime_r exist on bionic and on
// desktop libcs, and bionic's localtime_r follows the system time zone (ADR-010).
#include <ctime>

#include "clock/schedule.hh"

namespace sc {

TimeConv posixTimeConv() {
    TimeConv tc;
    tc.toEpochMs = [](const LocalTime& lt) -> int64_t {
        std::tm tm{};
        tm.tm_year  = lt.year - 1900;
        tm.tm_mon   = lt.month - 1;
        tm.tm_mday  = lt.day;
        tm.tm_hour  = lt.hour;
        tm.tm_min   = lt.minute;
        tm.tm_sec   = lt.second;
        tm.tm_isdst = -1;   // let the zone decide; DST edge cases are resolved in schedule.cc
        return (int64_t)std::mktime(&tm) * 1000;
    };
    tc.toLocal = [](int64_t ms) -> LocalTime {
        // Floor division so a negative ms (never expected) still rounds down.
        std::time_t t = (std::time_t)(ms >= 0 ? ms / 1000 : (ms - 999) / 1000);
        std::tm tm{};
        localtime_r(&t, &tm);
        return LocalTime{tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour,
                         tm.tm_min,         tm.tm_sec,     (tm.tm_wday + 6) % 7};
    };
    return tc;
}

}  // namespace sc
