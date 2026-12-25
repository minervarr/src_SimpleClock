#include "clock/schedule.hh"

#include <algorithm>
#include <cstdlib>
#include <utility>

namespace sc {

namespace {

bool sameWall(const LocalTime& a, int y, int mo, int d, int h, int mi) {
    return a.year == y && a.month == mo && a.day == d && a.hour == h && a.minute == mi;
}

// Epoch ms of wall time h:mi on the calendar date (y, mo, d), resolving DST:
// - nonexistent (spring forward): midnight + elapsed wall minutes, which is the
//   wall time shifted forward by the gap (02:30 -> 03:30). Not mktime's own
//   answer, because that differs between libcs.
// - ambiguous (fall back): the earlier of the two instants.
int64_t wallToMs(int y, int mo, int d, int h, int mi, const TimeConv& tc) {
    int64_t t = tc.toEpochMs(LocalTime{y, mo, d, h, mi, 0, 0});
    if (!sameWall(tc.toLocal(t), y, mo, d, h, mi)) {
        const int64_t midnight = tc.toEpochMs(LocalTime{y, mo, d, 0, 0, 0, 0});
        return midnight + (int64_t)(h * 60 + mi) * 60000;
    }
    // Offsets of 1 h and 30 min cover every DST shift in use today.
    for (int64_t back : {3600000LL, 1800000LL}) {
        if (sameWall(tc.toLocal(t - back), y, mo, d, h, mi)) return t - back;
    }
    return t;
}

}  // namespace

int64_t nextFireMs(const Alarm& a, int64_t nowMs, const TimeConv& tc) {
    if (!a.enabled) return -1;
    const LocalTime now = tc.toLocal(nowMs);
    // 8 days: today plus a full week covers every mask, including "today's weekday
    // but the time has passed".
    for (int off = 0; off <= 7; ++off) {
        // Noon is never inside a DST transition, so it names the date safely.
        const LocalTime day =
            tc.toLocal(tc.toEpochMs(LocalTime{now.year, now.month, now.day + off, 12, 0, 0, 0}));
        if (a.days != 0 && !(a.days & (1u << day.weekday))) continue;
        const int64_t t = wallToMs(day.year, day.month, day.day, a.hour, a.minute, tc);
        if (t > nowMs) return t;
    }
    return -1;   // unreachable for a valid alarm
}

NextFire nextFire(const AlarmList& l, const Snooze& s, int64_t nowMs, const TimeConv& tc) {
    NextFire nf;
    for (const Alarm& a : l.items) {
        const int64_t t = nextFireMs(a, nowMs, tc);
        if (t < 0) continue;
        if (nf.atMs < 0 || t < nf.atMs) {
            nf.atMs = t;
            nf.alarmIds.assign(1, a.id);
        } else if (t == nf.atMs) {
            nf.alarmIds.push_back(a.id);
        }
    }
    if (s.alarmId >= 0 && s.untilMs > nowMs && (nf.atMs < 0 || s.untilMs <= nf.atMs)) {
        nf.atMs = s.untilMs;
        nf.alarmIds.assign(1, s.alarmId);
        nf.isSnooze = true;
    }
    return nf;
}

std::vector<int> dueAlarms(const AlarmList& l, int64_t fireMs, const TimeConv& tc) {
    // Candidates within ±60 s; then only those at the instant CLOSEST to fireMs, so
    // a 07:01 alarm is never swept into a 07:00 ring (ADR-016).
    std::vector<std::pair<int, int64_t>> cand;
    int64_t best = -1;
    for (const Alarm& a : l.items) {
        // The first fire after (fireMs - 61 s) is the one "for that minute", if any.
        const int64_t t = nextFireMs(a, fireMs - 61000, tc);
        if (t < 0) continue;
        const int64_t d = std::llabs(t - fireMs);
        if (d > 60000) continue;
        cand.emplace_back(a.id, t);
        if (best < 0 || d < best) best = d;
    }
    std::vector<int> out;
    for (const auto& c : cand)
        if (std::llabs(c.second - fireMs) == best) out.push_back(c.first);
    return out;
}

void afterRing(AlarmList& l, const std::vector<int>& ids) {
    for (int id : ids) {
        Alarm* a = l.find(id);
        if (a && a->days == 0) a->enabled = false;
    }
}


std::vector<int> dueForFire(const AlarmList& l, const Snooze& sz, int64_t fireMs,
                            const TimeConv& tc) {
    std::vector<int> due;
    if (sz.alarmId >= 0 && std::llabs(fireMs - sz.untilMs) <= 60000 && l.find(sz.alarmId))
        due.push_back(sz.alarmId);
    for (int id : dueAlarms(l, fireMs, tc))
        if (std::find(due.begin(), due.end(), id) == due.end()) due.push_back(id);
    return due;
}

}  // namespace sc
