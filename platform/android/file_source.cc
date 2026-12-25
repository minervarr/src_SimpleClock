#include "file_source.hh"

#include <android/log.h>
#include <fcntl.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>

#include "flac_decoder.h"   // ae::FlacDecoder (audio_engine backends/flac)
#include "mp3_decoder.h"    // ae::Mp3Decoder  (audio_engine backends/mp3)

#define LOG_TAG "FileSource"
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO,  LOG_TAG, __VA_ARGS__)

namespace {
// The same conservative sniff as audio_engine's make_decoder(): ID3v2, or an MPEG
// frame sync (0xFFE) whose layer bits say Layer III, so ADTS-AAC is never taken.
bool sniffMp3(const unsigned char* m, int n) {
    if (n >= 3 && m[0] == 'I' && m[1] == 'D' && m[2] == '3') return true;
    if (n >= 2 && m[0] == 0xFF && (m[1] & 0xE0) == 0xE0) {
        const int version = (m[1] >> 3) & 0x03;   // 01 = reserved
        const int layer = (m[1] >> 1) & 0x03;     // 01 = Layer III
        return version != 0x01 && layer == 0x01;
    }
    return false;
}
}  // namespace

FileSource::FileSource() = default;
FileSource::~FileSource() {
    if (dec_) dec_->close();
}

bool FileSource::open(const std::string& path) {
    const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        LOGE("open %s: %s", path.c_str(), std::strerror(errno));
        return false;
    }
    unsigned char magic[4] = {0};
    const int n = (int)::pread(fd, magic, 4, 0);
    if (n == 4 && std::memcmp(magic, "fLaC", 4) == 0)
        dec_.reset(new ae::FlacDecoder());
    else if (sniffMp3(magic, n))
        dec_.reset(new ae::Mp3Decoder());
    if (!dec_) {
        LOGE("%s: neither FLAC nor MP3 (magic %02x %02x %02x %02x)", path.c_str(), magic[0],
             magic[1], magic[2], magic[3]);
        ::close(fd);
        return false;
    }
    // Both decoders dup() the fd, so ours is closed right after.
    const bool ok = dec_->open(fd, 0, -1);
    ::close(fd);
    if (!ok) {
        LOGE("%s: decoder refused the file", path.c_str());
        dec_.reset();
        return false;
    }
    const ae::AudioFormat f = dec_->format();
    if (f.sampleRate <= 0 || f.channels <= 0 || f.isFloat || f.isDsd ||
        f.subslotBytes < 2 || f.subslotBytes > 4) {
        LOGE("%s: unsupported format %d Hz/%d ch/%d bytes", path.c_str(), f.sampleRate,
             f.channels, f.subslotBytes);
        dec_->close();
        dec_.reset();
        return false;
    }
    rate_ = f.sampleRate;
    channels_ = f.channels;
    bits_ = f.bitDepth > 0 ? f.bitDepth : 8 * f.subslotBytes;
    subslot_ = f.subslotBytes;
    LOGI("%s: %d Hz, %d ch, %d bit", path.c_str(), rate_, channels_, bits_);
    return true;
}

int FileSource::read(int16_t* out, int maxFrames) {
    if (!dec_ || maxFrames <= 0) return -1;
    const int frameBytes = subslot_ * channels_;
    const size_t want = (size_t)maxFrames * frameBytes;
    if (raw_.size() < want + frameBytes) raw_.resize(want + frameBytes);
    // Top up to whole frames; a decoder may hand back a partial frame.
    const int r = dec_->read(raw_.data() + rawLen_, (int)(want - rawLen_));
    if (r == -1 && !loop_) {
        // A one-shot clip: hand out what is left (whole frames only), then report the end.
        if (rawLen_ < (size_t)frameBytes) { ended_ = true; return 0; }
    } else if (r == -1) {
        // End of stream: loop. Two EOS in a row with nothing between means the file
        // yields no audio at all, which is an error rather than an infinite spin.
        if (!producedSinceLoop_) {
            LOGE("end of stream with no audio decoded");
            return -1;
        }
        producedSinceLoop_ = false;
        rawLen_ = 0;
        if (!dec_->seekMs(0)) {
            LOGE("seek to start failed");
            return -1;
        }
        return 0;
    }
    if (r < -1) return -1;
    rawLen_ += (size_t)(r < 0 ? 0 : r);   // r == -1 here only for a one-shot clip at its end
    const int frames = (int)(rawLen_ / frameBytes);
    if (frames <= 0) return 0;
    // Convert to int16. Samples are little-endian, sign-extended from bitDepth.
    const int samples = frames * channels_;
    const uint8_t* p = raw_.data();
    for (int i = 0; i < samples; ++i, p += subslot_) {
        int32_t v = 0;
        for (int b = 0; b < subslot_; ++b) v |= (int32_t)p[b] << (8 * b);
        const int shift = 32 - 8 * subslot_;
        v = (int32_t)((uint32_t)v << shift) >> shift;   // sign-extend the container
        // Scale the significant bits to 16: 24-bit >> 8, 8-bit << 8, 16-bit as is.
        if (bits_ > 16) v >>= (bits_ - 16);
        else if (bits_ < 16) v <<= (16 - bits_);
        if (v > 32767) v = 32767;
        if (v < -32768) v = -32768;
        out[i] = (int16_t)v;
    }
    const size_t used = (size_t)frames * frameBytes;
    std::memmove(raw_.data(), raw_.data() + used, rawLen_ - used);
    rawLen_ -= used;
    producedSinceLoop_ = true;
    return frames;
}
