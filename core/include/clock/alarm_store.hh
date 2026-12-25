#pragma once
// (De)serialisation of alarms.txt and snooze.txt. Formats: ARCHITECTURE.md §Files.
#include <string>
#include <string_view>

#include "clock/alarm.hh"
#include "clock/schedule.hh"

namespace sc {

std::string serialize(const AlarmList& l);
// Strict: an unknown version or any malformed line returns false and leaves `out`
// empty (no items, nextId 1). On success `out` is replaced, not appended to.
bool parse(std::string_view text, AlarmList& out);

// snooze.txt: one line "alarmId untilEpochMs".
std::string serializeSnooze(const Snooze& s);
bool parseSnooze(std::string_view text, Snooze& out);

// Percent-escaping used for `sound` and `label` (exposed for tests).
std::string escapeField(std::string_view s);
bool unescapeField(std::string_view s, std::string& out);

}  // namespace sc
