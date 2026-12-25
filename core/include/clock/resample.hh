#pragma once
// (M2) Linear interpolating resampler for interleaved int16, used when AAudio grants a
// rate other than the file's (ADR-011). State carries across chunks: the output is
// identical whatever chunk sizes the input arrives in.
#include <cstdint>
#include <vector>

namespace sc {

class LinearResampler {
public:
    LinearResampler(int inRate, int outRate, int channels);

    // Consumes `frames` input frames and APPENDS the produced frames to `out`.
    void process(const int16_t* in, int frames, std::vector<int16_t>& out);
    void reset();

    int inRate() const { return in_; }
    int outRate() const { return out_; }
    int channels() const { return ch_; }

private:
    int in_, out_, ch_;
    int64_t base_ = 0;       // global index of the first frame of the next input chunk
    int64_t nextOut_ = 0;    // global index of the next output frame
    std::vector<int16_t> prev_;   // the last frame of the previous chunk (global base_-1)
    bool havePrev_ = false;
};

}  // namespace sc
