#pragma once
// "Speak the time" (ADR-022): every quarter hour, inside a user window, say the time
// with the user's own recorded clips. Pure rules only: the OS side (screen state,
// call state, playback) lives in platform/android.
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "clock/schedule.hh"

namespace sc {

constexpr int kSpeakStepMin    = 15;        // "passes 15 minutes": :00 :15 :30 :45
constexpr int kSpeakDefaultFrom = 7 * 60;   // 07:00, minutes since midnight
constexpr int kSpeakDefaultTo   = 22 * 60;  // 22:00

struct SpeakSettings {
    bool        enabled = false;                // off by default
    int         fromMin = kSpeakDefaultFrom;    // window start, 0..1439
    int         toMin   = kSpeakDefaultTo;      // window end (inclusive), 0..1439
    std::string voiceDir;                       // folder with the clips; "" = unset
};

// Is the minute-of-day inside [from, to]? from > to wraps past midnight (22:00-06:00);
// from == to means "all day" (a one-minute window would be useless).
bool inSpeakWindow(int fromMin, int toMin, int minuteOfDay);

// The next quarter-hour slot strictly after nowMs whose local time is inside the
// window; -1 if the mode is disabled. DST: slots come from wall-clock fields through
// tc.toEpochMs and are forced to increase, so a repeated hour cannot loop.
int64_t nextSpeakMs(const SpeakSettings& s, int64_t nowMs, const TimeConv& tc);

// Clip base names, in play order, for the Spanish template "Son las H horas y M minutos"
// (ADR-023), e.g. 14:45 -> son_las h14 horas y cuarenta y h05 minutos. The minute is
// floored to the quarter, because the OS alarm may fire a few seconds or a minute late.
std::vector<std::string> clipsFor(int hour, int minute);

// Every clip the template can use (30 names); the one list the platform checks against.
std::vector<std::string> allClipNames();

// Whether this slot is spoken now. interactive = screen on (the user is looking at the
// phone, so they already know the time); alarmRinging and inCall suppress it too.
bool shouldSpeak(const SpeakSettings& s, const LocalTime& now, bool interactive,
                 bool alarmRinging, bool inCall);

// speak.txt: "simpleclock-speak v1\nenabled 0|1\nfrom N\nto N\ndir <escaped|->\n".
std::string serializeSpeak(const SpeakSettings& s);
// Strict like parse() for alarms: on any problem returns false and leaves `out` default.
bool parseSpeak(std::string_view text, SpeakSettings& out);

// File I/O next to alarms.txt (dir ends with '/'). A missing file is the default
// (disabled); an unparsable one is renamed to speak.txt.bad and ignored.
SpeakSettings loadSpeak(const std::string& dir);
bool saveSpeak(const std::string& dir, const SpeakSettings& s);

}  // namespace sc
