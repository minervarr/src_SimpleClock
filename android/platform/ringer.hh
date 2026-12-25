#pragma once
// The ring thread: tone (M1) or a music file (M2) -> AlarmSink. Plain C++ header.
// The thread touches no UI state and makes no JNI calls (ARCHITECTURE.md §Threads);
// it reports a fallback to the tone through the callback, which the app turns into
// Host::postAppEvent.
#include <atomic>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

class AlarmSink;

class Ringer {
public:
    // Called on the RING thread when the file could not be played and the tone took
    // over. The argument is the file's path.
    using FallbackFn = std::function<void(const std::string&)>;

    Ringer() = default;
    // The one Ringer of the process. The ring SERVICE and the activity both drive it:
    // the service starts the sound when the alarm fires (the activity may not be
    // allowed to launch, ADR-021), the activity takes over once it is on screen.
    static Ringer& shared();
    ~Ringer();

    // Looked up when a fallback happens, not when the ring starts: the activity that set
    // it may have died since (the service keeps ringing), and then it is nullptr.
    void setFallbackCallback(FallbackFn fn) {
        std::lock_guard<std::mutex> g(cbm_);
        onFallback_ = std::move(fn);
    }
    // Starts ringing (stopping any previous ring first). `sound` empty = built-in tone.
    void start(const std::string& sound);
    // Sets the stop flag and joins; the sink's 100 ms write timeout bounds the wait.
    void stop();
    bool ringing() const { return running_.load(); }

private:
    void threadMain(std::string sound);
    bool playFile(const std::string& path, AlarmSink& sink);
    void playTone(AlarmSink& sink);

    void stopLocked();

    std::mutex        cbm_;      // guards onFallback_ only (the ring thread takes this, never m_)
    std::mutex        m_;        // start/stop come from the glue thread and the Java main thread
    std::thread       thread_;
    std::atomic<bool> stop_{false};
    std::atomic<bool> running_{false};
    FallbackFn        onFallback_;
};
