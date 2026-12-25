#include "clock/tone.hh"

#include <cmath>

namespace sc {

namespace {
constexpr double kPi        = 3.14159265358979323846;
constexpr double kFreqHz    = 880.0;
constexpr double kAmplitude = 0.5 * 32767.0;
}  // namespace

void renderTone(int16_t* out, int frames, int channels, int sampleRate, int64_t& phaseFrames) {
    if (sampleRate <= 0 || channels <= 0 || frames <= 0) return;
    // Slots of 100 ms: 0,2,4,6 are beeps; 1,3,5,7 gaps; then 600 ms (6 slots) silent.
    // Computed in frames from the rate so 1.4 s is exact at 44100 and 48000.
    const int64_t slot   = sampleRate / 10;
    const int64_t period = (int64_t)sampleRate * 14 / 10;
    const double  ramp   = sampleRate * 0.005;   // 5 ms
    int64_t p = ((phaseFrames % period) + period) % period;
    for (int f = 0; f < frames; ++f) {
        const int64_t k = p / slot;
        int16_t s = 0;
        if (k < 8 && (k % 2) == 0) {
            // Each beep starts at sine phase 0, so every beep is the same waveform.
            const int64_t q = p - k * slot;
            double env = 1.0;
            if (q < ramp)
                env = 0.5 * (1.0 - std::cos(kPi * q / ramp));
            else if (slot - 1 - q < ramp)
                env = 0.5 * (1.0 - std::cos(kPi * (double)(slot - 1 - q) / ramp));
            const double v = kAmplitude * env * std::sin(2.0 * kPi * kFreqHz * q / sampleRate);
            s = (int16_t)std::lround(v);
        }
        for (int c = 0; c < channels; ++c) out[(int64_t)f * channels + c] = s;
        if (++p == period) p = 0;
    }
    phaseFrames = p;
}

}  // namespace sc
