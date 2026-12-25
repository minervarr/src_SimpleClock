#pragma once
// ae::AudioSink over AAudio on the ALARM stream (ADR-007). The upstream
// ae::AAudioSink never sets a usage, so it would play on the media stream, which
// people often keep muted at night. Plain C++ header: no AAudio types leak out.
#include <atomic>

#include "core/audio_sink.h"

typedef struct AAudioStreamStruct AAudioStream;

class AlarmSink : public ae::AudioSink {
public:
    AlarmSink() = default;
    ~AlarmSink() override;

    // PCM_I16 only (fmt.subslotBytes must be 2). The GRANTED rate/channels are
    // reported by activeFormat(); callers render or resample to that.
    bool configure(const ae::AudioFormat& fmt) override;
    bool start() override;
    // Blocking, 100 ms timeout. Returns bytes consumed, or -1 on error.
    int  write(const uint8_t* data, int len) override;
    void stop() override;
    ae::AudioFormat activeFormat() const override { return format_; }

private:
    void closeStream();
    bool reopenAfterDisconnect();

    ae::AudioFormat   requested_{};
    ae::AudioFormat   format_{};
    AAudioStream*     stream_ = nullptr;
    std::atomic<bool> disconnected_{false};
};
