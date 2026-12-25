#include "clock/alarm.hh"

namespace sc {

int AlarmList::add(Alarm a) {
    a.id = nextId++;
    items.push_back(std::move(a));
    return items.back().id;
}

bool AlarmList::update(const Alarm& a) {
    Alarm* p = find(a.id);
    if (!p) return false;
    *p = a;
    return true;
}

bool AlarmList::remove(int id) {
    for (auto it = items.begin(); it != items.end(); ++it) {
        if (it->id == id) {
            items.erase(it);
            return true;
        }
    }
    return false;
}

Alarm* AlarmList::find(int id) {
    for (auto& a : items)
        if (a.id == id) return &a;
    return nullptr;
}

const Alarm* AlarmList::find(int id) const {
    for (const auto& a : items)
        if (a.id == id) return &a;
    return nullptr;
}

}  // namespace sc
