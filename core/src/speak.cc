#include "clock/speak.hh"

#include <cstdio>
#include <fstream>
#include <sstream>

#include "clock/alarm_store.hh"

namespace sc {

bool inSpeakWindow(int fromMin, int toMin, int m) {
    if (fromMin == toMin) return true;
    if (fromMin < toMin) return m >= fromMin && m <= toMin;
    return m >= fromMin || m <= toMin;   // wraps midnight
}

int64_t nextSpeakMs(const SpeakSettings& s, int64_t nowMs, const TimeConv& tc) {
    if (!s.enabled) return -1;
    LocalTime t = tc.toLocal(nowMs);
    t.second = 0;
    t.minute = (t.minute / kSpeakStepMin) * kSpeakStepMin;   // current quarter start
    int64_t prev = nowMs;
    // 2 days of quarters is more than enough: with any window at least one slot a day
    // exists, unless the window lies strictly between two quarters (e.g. 07:01-07:09).
    for (int i = 0; i < 2 * 24 * 60 / kSpeakStepMin; ++i) {
        t.minute += kSpeakStepMin;           // toEpochMs normalises overflow
        int64_t at = tc.toEpochMs(t);
        if (at <= prev) at = prev + (int64_t)kSpeakStepMin * 60000;   // DST repeat/gap guard
        const LocalTime l = tc.toLocal(at);
        // Keep stepping from the real slot's wall fields, not from the guarded value.
        t = l;
        prev = at;
        if (l.minute % kSpeakStepMin == 0 &&
            inSpeakWindow(s.fromMin, s.toMin, l.hour * 60 + l.minute))
            return at;
    }
    return -1;
}

std::vector<std::string> clipsFor(int hour, int minute) {
    // ADR-023: one fixed template, no special cases ("son las una horas" is intended).
    // Minute words reuse the hour clips: cero = h00, quince = h15, cinco = h05.
    char h[8];
    std::snprintf(h, sizeof h, "h%02d", hour);
    std::vector<std::string> c = {"son_las", h, "horas", "y"};
    switch ((minute / kSpeakStepMin) * kSpeakStepMin) {
        case 0:  c.insert(c.end(), {"h00"}); break;
        case 15: c.insert(c.end(), {"h15"}); break;
        case 30: c.insert(c.end(), {"treinta"}); break;
        default: c.insert(c.end(), {"cuarenta", "y", "h05"}); break;
    }
    c.push_back("minutos");
    return c;
}

std::vector<std::string> allClipNames() {
    std::vector<std::string> n = {"son_las"};
    char b[8];
    for (int h = 0; h < 24; ++h) {
        std::snprintf(b, sizeof b, "h%02d", h);
        n.push_back(b);
    }
    for (const char* w : {"horas", "y", "minutos", "treinta", "cuarenta"}) n.push_back(w);
    return n;
}

bool shouldSpeak(const SpeakSettings& s, const LocalTime& now, bool interactive,
                 bool alarmRinging, bool inCall) {
    if (!s.enabled || interactive || alarmRinging || inCall) return false;
    return inSpeakWindow(s.fromMin, s.toMin, now.hour * 60 + now.minute);
}

namespace {

constexpr std::string_view kHeader = "simpleclock-speak v1";

std::vector<std::string_view> lines(std::string_view s) {
    std::vector<std::string_view> out;
    size_t start = 0;
    while (start <= s.size()) {
        size_t p = s.find('\n', start);
        if (p == std::string_view::npos) {
            if (start < s.size()) out.push_back(s.substr(start));
            break;
        }
        out.push_back(s.substr(start, p - start));
        start = p + 1;
    }
    return out;
}

// "key value" with value non-empty digits only, within [lo, hi].
bool keyInt(std::string_view line, std::string_view key, int lo, int hi, int& v) {
    if (line.size() <= key.size() + 1 || line.substr(0, key.size()) != key ||
        line[key.size()] != ' ')
        return false;
    std::string_view d = line.substr(key.size() + 1);
    if (d.size() > 5) return false;
    int r = 0;
    for (char c : d) {
        if (c < '0' || c > '9') return false;
        r = r * 10 + (c - '0');
    }
    if (r < lo || r > hi) return false;
    v = r;
    return true;
}

}  // namespace

std::string serializeSpeak(const SpeakSettings& s) {
    std::string o(kHeader);
    o += "\nenabled " + std::string(s.enabled ? "1" : "0");
    o += "\nfrom " + std::to_string(s.fromMin);
    o += "\nto " + std::to_string(s.toMin);
    o += "\ndir " + (s.voiceDir.empty() ? std::string("-") : escapeField(s.voiceDir)) + "\n";
    return o;
}

bool parseSpeak(std::string_view text, SpeakSettings& out) {
    out = SpeakSettings{};
    const std::vector<std::string_view> l = lines(text);
    if (l.size() != 5 || l[0] != kHeader) return false;
    int en, from, to;
    if (!keyInt(l[1], "enabled", 0, 1, en) || !keyInt(l[2], "from", 0, 1439, from) ||
        !keyInt(l[3], "to", 0, 1439, to))
        return false;
    if (l[4].size() < 5 || l[4].substr(0, 4) != "dir ") return false;
    SpeakSettings r;
    r.enabled = en == 1;
    r.fromMin = from;
    r.toMin = to;
    const std::string_view d = l[4].substr(4);
    if (d != "-" && !unescapeField(d, r.voiceDir)) return false;
    out = std::move(r);
    return true;
}

SpeakSettings loadSpeak(const std::string& dir) {
    SpeakSettings s;
    const std::string p = dir + "speak.txt";
    std::ifstream f(p, std::ios::binary);
    if (!f) return s;
    std::ostringstream ss;
    ss << f.rdbuf();
    f.close();
    if (!parseSpeak(ss.str(), s)) {
        std::rename(p.c_str(), (p + ".bad").c_str());
        return SpeakSettings{};
    }
    return s;
}

bool saveSpeak(const std::string& dir, const SpeakSettings& s) {
    const std::string p = dir + "speak.txt", tmp = p + ".tmp";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f) return false;
        f << serializeSpeak(s);
        f.flush();
        if (!f) return false;
    }
    return std::rename(tmp.c_str(), p.c_str()) == 0;
}

}  // namespace sc
