#pragma once
// Speak-the-time playback (ADR-022): the user's recorded clips, once, through the same
// AlarmSink (alarm stream) the ring uses, so the media volume does not matter.
// Plain C++ header; no JNI, no AAudio types.
#include <string>
#include <vector>

class Speaker {
public:
    static Speaker& shared();   // one per process; the service and the app share it

    // Plays <dir>/<name>.flac|.mp3 for each name in order, ~60 ms apart, on a thread.
    // A clip missing in `dir` is looked up in `bundled` (the APK's copy, ADR-023).
    // Replaces a speech in progress. A clip with no file plays ~400 ms of silence
    // (the artist has not recorded it yet, ADR-023); one that fails to decode aborts it.
    void speak(const std::string& dir, const std::string& bundled,
               const std::vector<std::string>& clips);
    void stop();
    bool speaking() const;

    // Names of the 30 clips (sc::allClipNames) that have no file in `dir` or `bundled`.
    static std::vector<std::string> missingClips(const std::string& dir,
                                                 const std::string& bundled);
    // Full path of an existing clip file, or "": the user's folder wins over the bundled
    // one, and .flac is tried before .mp3.
    static std::string clipPath(const std::string& dir, const std::string& bundled,
                                const std::string& name);

private:
    Speaker();
    struct Impl;
    Impl* impl_;   // leaked on purpose, like Ringer::shared(): the service may outlive the activity
};
