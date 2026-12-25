#pragma once
// Tiny hit-test widgets drawn on Canvas (ADR-008), and the one place the
// tap-versus-drag rule lives (UI.md §Tap and drag rule).
#include <cstdint>
#include <string>
#include <vector>

#include "canvas.hh"
#include "text_font.hh"   // FontStyle

namespace ui {

// UI.md §Colours.
constexpr Color kBg      = {0x0A / 255.f, 0x0A / 255.f, 0x0A / 255.f, 1.f};
constexpr Color kPanel   = {0x16 / 255.f, 0x16 / 255.f, 0x16 / 255.f, 1.f};
constexpr Color kText    = {0xED / 255.f, 0xED / 255.f, 0xED / 255.f, 1.f};
constexpr Color kDim     = {0x8A / 255.f, 0x8A / 255.f, 0x8A / 255.f, 1.f};
constexpr Color kAccent  = {0x4F / 255.f, 0xC3 / 255.f, 0xF7 / 255.f, 1.f};
constexpr Color kDanger  = {0xEF / 255.f, 0x53 / 255.f, 0x50 / 255.f, 1.f};
constexpr Color kRingBg  = {0x10 / 255.f, 0x18 / 255.f, 0x20 / 255.f, 1.f};
constexpr Color kOnAccent = {0x0A / 255.f, 0x0A / 255.f, 0x0A / 255.f, 1.f};

struct Hit {
    int  id;
    Rect r;
    bool inScroll;   // inside a scrollable list: resolved after 150 ms unless it drags
};

class HitList {
public:
    void clear() { hits_.clear(); }
    void add(int id, Rect r, bool inScroll = false) { hits_.push_back({id, r, inScroll}); }
    // The LAST added hit containing the point wins, so later (top-most) drawing wins.
    const Hit* test(float x, float y) const;

private:
    std::vector<Hit> hits_;
};

// A press inside a scroll area, waiting to learn whether it is a tap or a drag.
struct PendingTap {
    int     id = -1;
    int64_t atMs = 0;
};
constexpr int64_t kTapResolveMs = 150;

// ── drawing helpers ──
// Canvas text puts the baseline at y + size; capitals of New Computer Modern rise
// about 0.68 em above it, so a line is visually centred at y + 0.66 * size.
float textTopForCenter(float centerY, float size);
void textCenteredIn(Canvas& c, const Rect& r, std::string_view s, float size, Color col,
                    FontStyle style);
void textLeftIn(Canvas& c, const Rect& r, float x, std::string_view s, float size, Color col,
                FontStyle style);
void button(Canvas& c, const Rect& r, std::string_view label, float size, Color fill,
            Color textCol, float radius);
// A pill switch; `on` fills it with the accent and moves the knob right.
void toggle(Canvas& c, const Rect& r, bool on);
// A round day chip: filled accent when selected.
void dayChip(Canvas& c, const Rect& r, std::string_view label, float size, bool on);
// Truncate s from the LEFT with a leading "…" so it fits maxW.
std::string truncateLeft(Canvas& c, const std::string& s, float maxW, float size,
                         FontStyle style);
// Truncate s from the RIGHT with a trailing "…" so it fits maxW.
std::string truncateRight(Canvas& c, const std::string& s, float maxW, float size,
                          FontStyle style);

}  // namespace ui
