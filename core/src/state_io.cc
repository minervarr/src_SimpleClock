#include "clock/state_io.hh"

#include <cstdio>
#include <fstream>
#include <sstream>

#include "clock/alarm_store.hh"

namespace sc {
namespace {

bool readFile(const std::string& path, std::string& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::ostringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
}

bool writeAtomic(const std::string& path, const std::string& data) {
    const std::string tmp = path + ".tmp";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f) return false;
        f << data;
        f.flush();
        if (!f) return false;
    }
    return std::rename(tmp.c_str(), path.c_str()) == 0;
}

}  // namespace

State loadState(const std::string& dir) {
    State st;
    const std::string ap = dir + "alarms.txt", sp = dir + "snooze.txt";
    std::string text;
    if (readFile(ap, text) && !parse(text, st.alarms)) {
        std::rename(ap.c_str(), (ap + ".bad").c_str());   // keep it for inspection
        st.alarms = AlarmList{};
    }
    if (readFile(sp, text) && !parseSnooze(text, st.snooze)) st.snooze = Snooze{};
    if (st.snooze.alarmId >= 0 && !st.alarms.find(st.snooze.alarmId)) st.snooze = Snooze{};
    return st;
}

bool saveAlarms(const std::string& dir, const AlarmList& l) {
    return writeAtomic(dir + "alarms.txt", serialize(l));
}

bool saveSnooze(const std::string& dir, const Snooze& s) {
    if (s.alarmId < 0) {
        std::remove((dir + "snooze.txt").c_str());
        return true;
    }
    return writeAtomic(dir + "snooze.txt", serializeSnooze(s));
}

}  // namespace sc
