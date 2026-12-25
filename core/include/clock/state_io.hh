#pragma once
// alarms.txt / snooze.txt on disk (ADR-009). Standard C++ only: the same code runs in
// the activity (ClockView) and in the ring service (ADR-021), so they cannot disagree
// about the format, the atomic write or what to do with a corrupt file.
#include <string>

#include "clock/alarm.hh"
#include "clock/schedule.hh"

namespace sc {

struct State {
    AlarmList alarms;
    Snooze    snooze;
};

// dir ends with '/'. A missing file is an empty state. An unparsable alarms.txt is
// renamed to alarms.txt.bad and the state starts empty. A snooze that is unparsable
// or points at a deleted alarm is dropped.
State loadState(const std::string& dir);

// Write to <file>.tmp then rename (atomic on ext4). False on an I/O error.
bool saveAlarms(const std::string& dir, const AlarmList& l);
// A cleared snooze (alarmId < 0) removes snooze.txt.
bool saveSnooze(const std::string& dir, const Snooze& s);

}  // namespace sc
