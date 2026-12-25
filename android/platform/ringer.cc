#include "ringer.hh"

#include <android/log.h>

#include <chrono>
#include <memory>
#include <vector>

#include "alarm_sink.hh"
#include "clock/resample.hh"
#include "clock/tone.hh"
#include "file_source.hh"

#define LOG_TAG "Ringer"
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO,  LOG_TAG, __VA_ARGS__)

namespace {
// The tone is rendered at whatever rate AAudio grants, so it never needs resampling.
constexpr int kToneRate     = 48000;
constexpr int kToneChannels = 2;
constexpr int kChunkFrames  = 960;   // 20 ms at 48 kHz: small enough that stop() is quick

bool openTone(AlarmSink& sink) {
    ae::AudioFormat f;
    f.sampleRate = kToneRate;
    f.channels = kToneChannels;
    f.bitDepth = 16;
    f.subslotBytes = 2;
    return sink.configure(f) && sink.start();
}
}  // namespace

Ringer::~Ringer() { stop(); }

Ringer& Ringer::shared() {
    static Ringer r;   // never destroyed on purpose: the service may outlive the activity
    return r;
}

void Ringer::start(const std::string& sound) {
    std::lock_guard<std::mutex> g(m_);
    stopLocked();
    stop_.store(false);
    running_.store(true);
    thread_ = std::thread(&Ringer::threadMain, this, sound);
}

void Ringer::stop() {
    std::lock_guard<std::mutex> g(m_);
    stopLocked();
}

void Ringer::stopLocked() {
    stop_.store(true);
    if (thread_.joinable()) thread_.join();
    running_.store(false);
}

namespace {
// Write a whole interleaved int16 buffer, retrying short writes. False on a sink error.
bool writeAll(AlarmSink& sink, const int16_t* data, size_t samples, const std::atomic<bool>& stop) {
    const uint8_t* p = reinterpret_cast<const uint8_t*>(data);
    int left = (int)(samples * sizeof(int16_t));
    while (left > 0 && !stop.load()) {
        const int n = sink.write(p, left);
        if (n < 0) return false;
        p += n;
        left -= n;
    }
    return true;
}

// Map `frames` frames from srcCh to dstCh channels: extra source channels are dropped,
// missing ones repeat the last source channel (mono -> both speakers).
void remap(const int16_t* in, int frames, int srcCh, int dstCh, std::vector<int16_t>& out) {
    out.resize((size_t)frames * dstCh);
    for (int f = 0; f < frames; ++f)
        for (int c = 0; c < dstCh; ++c)
            out[(size_t)f * dstCh + c] = in[(size_t)f * srcCh + (c < srcCh ? c : srcCh - 1)];
}
}  // namespace

// Plays the file. Returns true if it stopped because stop() was requested, false if
// the file failed and the caller must fall back to the tone. The sink may be left
// open in either case: the tone continues on it without a gap (ROADMAP M2.3).
bool Ringer::playFile(const std::string& path, AlarmSink& sink) {
    FileSource src;
    if (!src.open(path)) return false;
    ae::AudioFormat want;
    want.sampleRate = src.sampleRate();
    want.channels = src.channels() > 2 ? 2 : src.channels();
    want.bitDepth = 16;
    want.subslotBytes = 2;
    if (!sink.configure(want) || !sink.start()) {
        LOGE("could not open the alarm stream for the file");
        return false;
    }
    const ae::AudioFormat got = sink.activeFormat();
    std::unique_ptr<sc::LinearResampler> rs;
    if (got.sampleRate != src.sampleRate()) {
        LOGI("granted %d Hz for a %d Hz file: resampling", got.sampleRate, src.sampleRate());
        rs.reset(new sc::LinearResampler(src.sampleRate(), got.sampleRate, src.channels()));
    }
    const int srcCh = src.channels();
    std::vector<int16_t> in((size_t)kChunkFrames * srcCh), mid, out;
    int errors = 0, idle = 0;
    while (!stop_.load()) {
        const int n = src.read(in.data(), kChunkFrames);
        if (n < 0) {
            // 3 consecutive read errors mid-ring: give up on the file.
            if (++errors >= 3) return false;
            continue;
        }
        errors = 0;
        if (n == 0) {
            // A decoder that keeps saying "nothing yet" must not spin forever silent.
            if (++idle > 200) return false;
            continue;
        }
        idle = 0;
        const int16_t* frames = in.data();
        int count = n;
        if (rs) {
            mid.clear();
            rs->process(in.data(), n, mid);
            frames = mid.data();
            count = (int)(mid.size() / srcCh);
        }
        remap(frames, count, srcCh, got.channels, out);
        if (!writeAll(sink, out.data(), out.size(), stop_)) {
            LOGE("sink write failed during the file");
            return false;
        }
    }
    return true;
}

void Ringer::playTone(AlarmSink& sink) {
    ae::AudioFormat fmt = sink.activeFormat();
    if (!fmt.valid()) {
        // Never ring silently (CLAUDE.md rule 4): retry until stop() rather than give up.
        while (!stop_.load() && !openTone(sink)) {
            LOGE("could not open the alarm stream; retrying");
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
        }
        fmt = sink.activeFormat();
    }
    LOGI("ringing: tone at %d Hz/%d ch", fmt.sampleRate, fmt.channels);
    std::vector<int16_t> buf;
    int64_t phase = 0;
    while (!stop_.load()) {
        const int ch = fmt.channels > 0 ? fmt.channels : 1;
        buf.resize((size_t)kChunkFrames * ch);
        // Rendered at the granted rate, so the tone never needs resampling.
        sc::renderTone(buf.data(), kChunkFrames, ch, fmt.sampleRate, phase);
        if (!writeAll(sink, buf.data(), buf.size(), stop_)) {
            LOGE("write failed; reopening the alarm stream");
            sink.stop();
            while (!stop_.load() && !openTone(sink))
                std::this_thread::sleep_for(std::chrono::milliseconds(200));
            fmt = sink.activeFormat();
        }
    }
}

void Ringer::threadMain(std::string sound) {
    AlarmSink sink;
    if (!sound.empty()) {
        LOGI("ringing: file %s", sound.c_str());
        if (!playFile(sound, sink) && !stop_.load()) {
            // Missing file, no permission, decode error or repeated read errors: the
            // tone takes over on the same sink, so there is no gap (ADR-011).
            LOGE("file failed: falling back to the tone");
            FallbackFn f;
            { std::lock_guard<std::mutex> g(cbm_); f = onFallback_; }
            if (f) f(sound);
        }
    }
    if (!stop_.load()) playTone(sink);
    sink.stop();
    LOGI("ring thread exit");
}
