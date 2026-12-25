#pragma once
// The alarm model. Pure C++17 (CLAUDE.md rule 1).
#include <cstdint>
#include <string>
#include <vector>

namespace sc {

// Weekday bits: bit 0 = Monday ... bit 6 = Sunday. A mask of 0 means "once".
constexpr uint8_t kAllDays = 0x7F;

struct Alarm {
    int         id      = 0;
    int         hour    = 0;   // 0..23
    int         minute  = 0;   // 0..59
    uint8_t     days    = 0;   // weekday mask, 0 = once
    bool        enabled = true;
    std::string sound;         // empty = built-in tone; else an absolute path (M2)
    std::string label;
};

struct AlarmList {
    std::vector<Alarm> items;
    int nextId = 1;   // ids are never reused, so a stale reference can't hit a new alarm

    // Assigns a fresh id (ignoring a.id) and returns it.
    int add(Alarm a);
    // Replaces the alarm with the same id. False if there is none.
    bool update(const Alarm& a);
    bool remove(int id);
    Alarm*       find(int id);
    const Alarm* find(int id) const;
};

}  // namespace sc
