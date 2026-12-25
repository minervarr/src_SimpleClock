#pragma once
// (M2) A looping music-file source: FLAC or MP3 chosen by magic bytes (ADR-011),
// always delivered as interleaved int16 at the file's own rate and channel count.
// Plain C++ header.
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace ae { class Decoder; }

class FileSource {
public:
    FileSource();
    ~FileSource();

    // Opens and sniffs the file. False (and logged) if it is missing, unreadable,
    // not FLAC/MP3, or the decoder rejects it.
    bool open(const std::string& path);
    int sampleRate() const { return rate_; }
    int channels() const { return channels_; }

    // Up to maxFrames frames into `out` (maxFrames * channels() samples).
    // Returns frames (> 0), 0 if the decoder had nothing this call, -1 on error.
    // At end of stream it seeks to the start, so the file loops forever, unless
    // setLoop(false) (speak-the-time clips play once): then it returns 0 and ended().
    int read(int16_t* out, int maxFrames);
    void setLoop(bool loop) { loop_ = loop; }
    bool ended() const { return ended_; }

private:
    std::unique_ptr<ae::Decoder> dec_;
    int rate_ = 0, channels_ = 0, bits_ = 16, subslot_ = 2;
    std::vector<uint8_t> raw_;     // decoder bytes, possibly ending in a partial frame
    size_t rawLen_ = 0;
    bool producedSinceLoop_ = false;
    bool loop_ = true, ended_ = false;
};
