#pragma once
// Next-fire computation. Works in epoch milliseconds with local time injected
// through TimeConv, so tests can switch TZ and exercise DST (ADR-010).
#include <cstdint>
#include <functional>
#include <vector>

#include "clock/alarm.hh"

namespace sc {

constexpr int64_t kSnoozeMs      = 5 * 60 * 1000;    // ADR-012
constexpr int64_t kRingTimeoutMs = 10 * 60 * 1000;   // ADR-012

struct LocalTime {
    int year, month /*1..12*/, day /*1..31*/, hour, minute, second;
    int weekday;   // 0 = Monday ... 6 = Sunday (ignored by toEpochMs)
};

struct TimeConv {
    // Must normalise out-of-range fields (day 32 -> next month), like mktime.
    std::function<int64_t(const LocalTime&)> toEpochMs;
    std::function<LocalTime(int64_t)>        toLocal;
};

// The production TimeConv: mktime(tm_isdst=-1) + localtime_r (time_conv_posix.cc).
TimeConv posixTimeConv();

struct Snooze {
    int     alarmId = -1;
    int64_t untilMs = -1;
};

struct NextFire {
    int64_t          atMs = -1;
    std::vector<int> alarmIds;
    bool             isSnooze = false;
};

// The alarm's next fire time, strictly after nowMs; -1 if disabled.
// DST: a wall time that does not exist fires shifted forward by the gap
// (02:30 on a spring-forward day fires at 03:30); a wall time that occurs twice
// fires once, at its first occurrence.
int64_t nextFireMs(const Alarm& a, int64_t nowMs, const TimeConv& tc);

// The earliest fire across all enabled alarms and the pending snooze. Alarms that
// fire at the same instant are grouped. A snooze wins ties; a snooze at or before
// nowMs is ignored. atMs = -1 when nothing is scheduled.
NextFire nextFire(const AlarmList& l, const Snooze& s, int64_t nowMs, const TimeConv& tc);

// Enabled alarms whose fire time for that minute is within ±60 s of fireMs.
std::vector<int> dueAlarms(const AlarmList& l, int64_t fireMs, const TimeConv& tc);

// The alarms a fire at fireMs rings: the pending snooze (if its time matches and the
// alarm still exists) first, then dueAlarms(). Shared by the activity and the ring
// service so both decide the same thing (ADR-021).
std::vector<int> dueForFire(const AlarmList& l, const Snooze& sz, int64_t fireMs,
                            const TimeConv& tc);

// After a ring is dismissed: one-shot alarms are disabled, repeating ones untouched.
void afterRing(AlarmList& l, const std::vector<int>& ids);

}  // namespace sc
