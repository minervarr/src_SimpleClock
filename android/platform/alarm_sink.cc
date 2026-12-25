#include "alarm_sink.hh"

#include <aaudio/AAudio.h>
#include <android/log.h>

#define LOG_TAG "AlarmSink"
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO,  LOG_TAG, __VA_ARGS__)

namespace {
constexpr int64_t kWriteTimeoutNs = 100LL * 1000 * 1000;   // bounds Ringer::stop()'s join

// AAudio's error callback runs on its own thread, and AAudio forbids closing or
// stopping the stream from inside it, so it only raises a flag.
void onStreamError(AAudioStream*, void* userData, aaudio_result_t error) {
    LOGE("stream error: %s", AAudio_convertResultToText(error));
    if (userData) static_cast<std::atomic<bool>*>(userData)->store(true);
}
}  // namespace

AlarmSink::~AlarmSink() { closeStream(); }

bool AlarmSink::configure(const ae::AudioFormat& fmt) {
    closeStream();
    requested_ = fmt;

    AAudioStreamBuilder* b = nullptr;
    if (AAudio_createStreamBuilder(&b) != AAUDIO_OK || !b) {
        LOGE("createStreamBuilder failed");
        return false;
    }
    AAudioStreamBuilder_setDirection(b, AAUDIO_DIRECTION_OUTPUT);
    AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_I16);
    AAudioStreamBuilder_setChannelCount(b, fmt.channels);
    AAudioStreamBuilder_setSampleRate(b, fmt.sampleRate);
    AAudioStreamBuilder_setSharingMode(b, AAUDIO_SHARING_MODE_SHARED);
    AAudioStreamBuilder_setPerformanceMode(b, AAUDIO_PERFORMANCE_MODE_NONE);
    // The reason this class exists, and the reason minSdk is 28: the alarm volume
    // slider controls it and it plays even when media is muted.
    AAudioStreamBuilder_setUsage(b, AAUDIO_USAGE_ALARM);
    AAudioStreamBuilder_setContentType(b, AAUDIO_CONTENT_TYPE_SONIFICATION);
    disconnected_.store(false);
    AAudioStreamBuilder_setErrorCallback(b, onStreamError, &disconnected_);

    aaudio_result_t r = AAudioStreamBuilder_openStream(b, &stream_);
    AAudioStreamBuilder_delete(b);
    if (r != AAUDIO_OK || !stream_) {
        LOGE("openStream failed: %s", AAudio_convertResultToText(r));
        stream_ = nullptr;
        return false;
    }
    format_ = ae::AudioFormat{};
    format_.sampleRate   = AAudioStream_getSampleRate(stream_);
    format_.channels     = AAudioStream_getChannelCount(stream_);
    format_.bitDepth     = 16;
    format_.subslotBytes = 2;
    LOGI("configured: asked %d Hz/%d ch, granted %d Hz/%d ch (usage ALARM)", fmt.sampleRate,
         fmt.channels, format_.sampleRate, format_.channels);
    return format_.valid();
}

bool AlarmSink::start() {
    return stream_ && AAudioStream_requestStart(stream_) == AAUDIO_OK;
}

// A route change (headphones, Bluetooth) DISCONNECTS an AAudio stream rather than
// moving it. Reopen once with what was originally asked for; if the new route grants
// a different format the caller's rendering would be wrong, so that is a failure.
bool AlarmSink::reopenAfterDisconnect() {
    const ae::AudioFormat prev = format_;
    LOGI("route changed: reopening the stream");
    if (!configure(requested_)) return false;
    if (format_.sampleRate != prev.sampleRate || format_.channels != prev.channels) {
        LOGE("new route grants %d Hz/%d ch, not %d Hz/%d ch", format_.sampleRate,
             format_.channels, prev.sampleRate, prev.channels);
        return false;
    }
    return start();
}

int AlarmSink::write(const uint8_t* data, int len) {
    if (!stream_ || format_.channels <= 0) return -1;
    const int frameBytes = 2 * format_.channels;
    const int32_t frames = len / frameBytes;
    if (frames <= 0) return 0;
    if (disconnected_.load() && !reopenAfterDisconnect()) return -1;
    aaudio_result_t r = AAudioStream_write(stream_, data, frames, kWriteTimeoutNs);
    if (r == AAUDIO_ERROR_DISCONNECTED) {
        if (!reopenAfterDisconnect()) return -1;
        r = AAudioStream_write(stream_, data, frames, kWriteTimeoutNs);
    }
    if (r < 0) {
        LOGE("write failed: %s", AAudio_convertResultToText(r));
        return -1;
    }
    return (int)r * frameBytes;
}

void AlarmSink::stop() { closeStream(); }

void AlarmSink::closeStream() {
    if (!stream_) return;
    AAudioStream_requestStop(stream_);
    AAudioStream_close(stream_);
    stream_ = nullptr;
}
