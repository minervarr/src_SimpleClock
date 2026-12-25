#include "speaker.hh"

#include "clock/speak.hh"

#include <android/log.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <vector>
#include <memory>
#include <mutex>
#include <thread>

#include "alarm_sink.hh"
#include "clock/resample.hh"
#include "file_source.hh"

#define LOG_TAG "Speaker"
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO,  LOG_TAG, __VA_ARGS__)

namespace {
constexpr int kRate = 48000, kCh = 2;
constexpr int kChunkFrames = 960;   // 20 ms: stop() is quick
constexpr int kLeadMs = 150, kGapMs = 60, kMissingMs = 400, kTailMs = 250;

bool writeAll(AlarmSink& sink, const int16_t* d, size_t samples, const std::atomic<bool>& stop) {
    const uint8_t* p = reinterpret_cast<const uint8_t*>(d);
    int left = (int)(samples * sizeof(int16_t));
    while (left > 0 && !stop.load()) {
        const int n = sink.write(p, left);
        if (n < 0) return false;
        p += n;
        left -= n;
    }
    return true;
}

// Silence also lets the stream settle before the first word, so its start is not eaten.
bool silence(AlarmSink& sink, int ms, int ch, int rate, const std::atomic<bool>& stop) {
    std::vector<int16_t> z((size_t)rate * ms / 1000 * ch, 0);
    return writeAll(sink, z.data(), z.size(), stop);
}

// Plays one clip to its end. False if it could not be opened or the sink failed.
bool playClip(const std::string& path, AlarmSink& sink, const std::atomic<bool>& stop) {
    FileSource src;
    if (!src.open(path)) return false;
    src.setLoop(false);
    const ae::AudioFormat got = sink.activeFormat();
    std::unique_ptr<sc::LinearResampler> rs;
    if (got.sampleRate != src.sampleRate())
        rs.reset(new sc::LinearResampler(src.sampleRate(), got.sampleRate, src.channels()));
    const int srcCh = src.channels();
    std::vector<int16_t> in((size_t)kChunkFrames * srcCh), mid, out;
    int errors = 0, idle = 0;
    while (!stop.load()) {
        const int n = src.read(in.data(), kChunkFrames);
        if (n < 0) { if (++errors >= 3) return false; continue; }
        errors = 0;
        if (n == 0) {
            if (src.ended()) return true;
            if (++idle > 200) return false;   // a decoder stuck on "nothing yet"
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
        // Channel map like Ringer: extra source channels dropped, mono repeated.
        out.resize((size_t)count * got.channels);
        for (int f = 0; f < count; ++f)
            for (int c = 0; c < got.channels; ++c)
                out[(size_t)f * got.channels + c] =
                    frames[(size_t)f * srcCh + (c < srcCh ? c : srcCh - 1)];
        if (!writeAll(sink, out.data(), out.size(), stop)) return false;
    }
    return true;
}
}  // namespace

struct Speaker::Impl {
    std::mutex m;
    std::thread th;
    std::atomic<bool> stop{false};
    std::atomic<bool> running{false};

    void stopLocked() {
        stop.store(true);
        if (th.joinable()) th.join();
        running.store(false);
    }

    void run(std::vector<std::string> paths) {
        AlarmSink sink;
        ae::AudioFormat f;
        f.sampleRate = kRate; f.channels = kCh; f.bitDepth = 16; f.subslotBytes = 2;
        if (!sink.configure(f) || !sink.start()) {
            LOGE("could not open the alarm stream");
            return;
        }
        const ae::AudioFormat got = sink.activeFormat();
        bool ok = silence(sink, kLeadMs, got.channels, got.sampleRate, stop);
        for (size_t i = 0; ok && i < paths.size() && !stop.load(); ++i) {
            if (paths[i].empty()) {   // clip not recorded yet: a pause of about a word
                ok = silence(sink, kMissingMs, got.channels, got.sampleRate, stop);
                if (!ok) break;
            } else if (!playClip(paths[i], sink, stop)) {
                LOGE("clip failed: %s -- announcement aborted", paths[i].c_str());
                ok = false;
                break;
            }
            if (i + 1 < paths.size()) ok = silence(sink, kGapMs, got.channels, got.sampleRate, stop);
        }
        // The tail lets the device buffer drain before the stream closes.
        if (ok && !stop.load()) silence(sink, kTailMs, got.channels, got.sampleRate, stop);
        sink.stop();
        LOGI("speech done");
    }
};

Speaker::Speaker() : impl_(new Impl) {}

Speaker& Speaker::shared() {
    static Speaker s;
    return s;
}

std::string Speaker::clipPath(const std::string& dir, const std::string& bundled,
                              const std::string& name) {
    for (const std::string* d : {&dir, &bundled}) {
        if (d->empty()) continue;
        for (const char* ext : {".flac", ".mp3"}) {
            const std::string p = *d + (d->back() == '/' ? "" : "/") + name + ext;
            if (::access(p.c_str(), R_OK) == 0) return p;
        }
    }
    return "";
}

std::vector<std::string> Speaker::missingClips(const std::string& dir,
                                              const std::string& bundled) {
    std::vector<std::string> miss;
    for (const std::string& n : sc::allClipNames())
        if (clipPath(dir, bundled, n).empty()) miss.push_back(n);
    return miss;
}

void Speaker::speak(const std::string& dir, const std::string& bundled,
                    const std::vector<std::string>& clips) {
    std::vector<std::string> paths;
    bool anyClip = false;
    for (const std::string& c : clips) {
        const std::string p = clipPath(dir, bundled, c);
        if (p.empty()) LOGE("clip %s missing -- playing a silence instead", c.c_str());
        paths.push_back(p);   // "" = silence
        if (!p.empty()) anyClip = true;
    }
    if (!anyClip) return;   // nothing recorded at all: do not play a bare pause
    std::lock_guard<std::mutex> g(impl_->m);
    impl_->stopLocked();
    impl_->stop.store(false);
    impl_->running.store(true);
    impl_->th = std::thread([this, paths] {
        impl_->run(paths);
        impl_->running.store(false);
    });
}

void Speaker::stop() {
    std::lock_guard<std::mutex> g(impl_->m);
    impl_->stopLocked();
}

bool Speaker::speaking() const { return impl_->running.load(); }
