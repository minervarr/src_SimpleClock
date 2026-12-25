#include "clock/resample.hh"

namespace sc {

LinearResampler::LinearResampler(int inRate, int outRate, int channels)
    : in_(inRate > 0 ? inRate : 1), out_(outRate > 0 ? outRate : 1),
      ch_(channels > 0 ? channels : 1), prev_((size_t)ch_, 0) {}

void LinearResampler::reset() {
    base_ = 0;
    nextOut_ = 0;
    havePrev_ = false;
    std::fill(prev_.begin(), prev_.end(), (int16_t)0);
}

void LinearResampler::process(const int16_t* in, int frames, std::vector<int16_t>& out) {
    if (frames <= 0) return;
    if (in_ == out_) {
        out.insert(out.end(), in, in + (size_t)frames * ch_);
        return;
    }
    const int64_t end = base_ + frames;   // global index one past the last frame we hold
    auto frameAt = [&](int64_t g) -> const int16_t* {
        return g < base_ ? prev_.data() : in + (size_t)(g - base_) * ch_;
    };
    // Output frame j sits at input position j * in / out. It needs frames i and i+1,
    // so it can be produced once i+1 < end. Global indices make the result independent
    // of chunking. (int64 holds j * in for years of audio.)
    for (;;) {
        const int64_t num = nextOut_ * in_;
        const int64_t i = num / out_;
        const int64_t r = num % out_;   // fraction = r / out_
        // Frame i+1 is not here yet. (Exactly on frame i, r == 0, we could emit, but
        // one rule is simpler and costs one input frame of latency.) i >= base_-1 always
        // holds here, and frame base_-1 is prev_, so no frame before the first is read.
        if (i + 1 >= end) break;
        const int16_t* a = frameAt(i);
        const int16_t* b = frameAt(i + 1);
        for (int c = 0; c < ch_; ++c) {
            // a*(1-f) + b*f with f = r/out_, rounded to nearest. A convex combination,
            // so the result never leaves [min(a,b), max(a,b)]: no overflow at full scale.
            const int64_t v = (int64_t)a[c] * (out_ - r) + (int64_t)b[c] * r;
            const int64_t q = v >= 0 ? (v + out_ / 2) / out_ : -((-v + out_ / 2) / out_);
            out.push_back((int16_t)q);
        }
        ++nextOut_;
    }
    const int16_t* last = in + (size_t)(frames - 1) * ch_;
    prev_.assign(last, last + ch_);
    havePrev_ = true;
    base_ = end;
}

}  // namespace sc
