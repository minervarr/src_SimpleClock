#include "clock/alarm_store.hh"

#include <cerrno>
#include <cstdlib>
#include <cstdio>
#include <set>
#include <vector>

namespace sc {

namespace {

constexpr std::string_view kHeader = "simpleclock-alarms v1";

std::vector<std::string_view> split(std::string_view s, char sep) {
    std::vector<std::string_view> out;
    size_t start = 0;
    for (;;) {
        size_t p = s.find(sep, start);
        if (p == std::string_view::npos) {
            out.push_back(s.substr(start));
            return out;
        }
        out.push_back(s.substr(start, p - start));
        start = p + 1;
    }
}

// A non-empty run of decimal digits only (no sign, no spaces), within [lo, hi].
bool parseInt(std::string_view s, long long lo, long long hi, long long& v) {
    if (s.empty() || s.size() > 19) return false;
    long long r = 0;
    for (char c : s) {
        if (c < '0' || c > '9') return false;
        r = r * 10 + (c - '0');
    }
    if (r < lo || r > hi) return false;
    v = r;
    return true;
}

int hexVal(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

bool fail(AlarmList& out) {
    out = AlarmList{};
    return false;
}

}  // namespace

std::string escapeField(std::string_view s) {
    // Space, '%' and newline are required (ARCHITECTURE.md); CR and tab are escaped
    // too because they would be just as invisible in `adb shell cat`.
    std::string o;
    o.reserve(s.size());
    for (char c : s) {
        switch (c) {
            case '%':  o += "%25"; break;
            case ' ':  o += "%20"; break;
            case '\n': o += "%0A"; break;
            case '\r': o += "%0D"; break;
            case '\t': o += "%09"; break;
            default:   o += c;
        }
    }
    return o;
}

bool unescapeField(std::string_view s, std::string& out) {
    out.clear();
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] != '%') {
            out += s[i];
            continue;
        }
        if (i + 2 >= s.size()) return false;
        const int h = hexVal(s[i + 1]), l = hexVal(s[i + 2]);
        if (h < 0 || l < 0) return false;
        out += (char)(h * 16 + l);
        i += 2;
    }
    return true;
}

std::string serialize(const AlarmList& l) {
    std::string s(kHeader);
    s += "\nnext " + std::to_string(l.nextId) + "\n";
    char buf[64];
    for (const Alarm& a : l.items) {
        std::snprintf(buf, sizeof buf, "%d %02d %02d %d %d ", a.id, a.hour, a.minute,
                      (int)a.days, a.enabled ? 1 : 0);
        s += buf;
        s += a.sound.empty() ? std::string("-") : escapeField(a.sound);
        if (!a.label.empty()) s += " " + escapeField(a.label);
        s += "\n";
    }
    return s;
}

bool parse(std::string_view text, AlarmList& out) {
    out = AlarmList{};
    std::vector<std::string_view> lines = split(text, '\n');
    // A trailing newline leaves one empty last element; that is the normal ending.
    if (!lines.empty() && lines.back().empty()) lines.pop_back();
    if (lines.size() < 2 || lines[0] != kHeader) return fail(out);

    std::vector<std::string_view> next = split(lines[1], ' ');
    long long nextId = 0;
    if (next.size() != 2 || next[0] != "next" || !parseInt(next[1], 1, 2147483647, nextId))
        return fail(out);

    AlarmList l;
    l.nextId = (int)nextId;
    std::set<int> ids;
    for (size_t i = 2; i < lines.size(); ++i) {
        std::vector<std::string_view> f = split(lines[i], ' ');
        // 6 fields with an empty label, 7 with one.
        if (f.size() != 6 && f.size() != 7) return fail(out);
        long long id, h, m, days, en;
        if (!parseInt(f[0], 1, 2147483646, id) || !parseInt(f[1], 0, 23, h) ||
            !parseInt(f[2], 0, 59, m) || !parseInt(f[3], 0, 127, days) ||
            !parseInt(f[4], 0, 1, en))
            return fail(out);
        if (!ids.insert((int)id).second) return fail(out);
        Alarm a;
        a.id = (int)id; a.hour = (int)h; a.minute = (int)m;
        a.days = (uint8_t)days; a.enabled = en == 1;
        if (f[5].empty()) return fail(out);
        if (f[5] != "-" && !unescapeField(f[5], a.sound)) return fail(out);
        if (f.size() == 7 && (f[6].empty() || !unescapeField(f[6], a.label))) return fail(out);
        l.items.push_back(std::move(a));
    }
    // Keep ids unique even if the file's counter lags its contents.
    for (int id : ids)
        if (id >= l.nextId) l.nextId = id + 1;
    out = std::move(l);
    return true;
}

std::string serializeSnooze(const Snooze& s) {
    return std::to_string(s.alarmId) + " " + std::to_string(s.untilMs) + "\n";
}

bool parseSnooze(std::string_view text, Snooze& out) {
    if (!text.empty() && text.back() == '\n') text.remove_suffix(1);
    std::vector<std::string_view> f = split(text, ' ');
    long long id, until;
    if (f.size() != 2 || !parseInt(f[0], 1, 2147483646, id) ||
        !parseInt(f[1], 0, 9223372036854775807LL, until))
        return false;
    out = Snooze{(int)id, (int64_t)until};
    return true;
}

}  // namespace sc
