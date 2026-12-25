#pragma once
// The built-in alarm tone (ADR-007): 880 Hz, 4 x 100 ms beeps with 100 ms gaps,
// then 600 ms of silence; a 1.4 s pattern repeated. 0.5 FS with a 5 ms
// raised-cosine edge on each beep so it never clicks.
#include <cstdint>

namespace sc {

// Renders `frames` interleaved frames (every channel identical) at `sampleRate`.
// Stateless apart from `phaseFrames` (the position in the pattern, kept modulo the
// pattern length), so the output is identical whatever chunk sizes the caller uses.
void renderTone(int16_t* out, int frames, int channels, int sampleRate, int64_t& phaseFrames);

}  // namespace sc
