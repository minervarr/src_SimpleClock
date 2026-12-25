#include "widgets.hh"
#include "text_compat.hh"   // textOf(canvas): text left Canvas (vk_canvas_text)

namespace ui {

const Hit* HitList::test(float x, float y) const {
    for (auto it = hits_.rbegin(); it != hits_.rend(); ++it)
        if (it->r.contains(x, y)) return &*it;
    return nullptr;
}

float textTopForCenter(float centerY, float size) { return centerY - 0.66f * size; }

void textCenteredIn(Canvas& c, const Rect& r, std::string_view s, float size, Color col,
                    FontStyle style) {
    const float w = textOf(c).textWidthStyled(s, size, style);
    textOf(c).textStyled(s, r.x + (r.w - w) * 0.5f, textTopForCenter(r.y + r.h * 0.5f, size), size,
                 col, style);
}

void textLeftIn(Canvas& c, const Rect& r, float x, std::string_view s, float size, Color col,
                FontStyle style) {
    textOf(c).textStyled(s, x, textTopForCenter(r.y + r.h * 0.5f, size), size, col, style);
}

void button(Canvas& c, const Rect& r, std::string_view label, float size, Color fill,
            Color textCol, float radius) {
    c.rect(r.x, r.y, r.w, r.h, fill, radius);
    textCenteredIn(c, r, label, size, textCol, FontStyle::Roman);
}

void toggle(Canvas& c, const Rect& r, bool on) {
    const float rad = r.h * 0.5f;
    c.rect(r.x, r.y, r.w, r.h, on ? kAccent : Color{0.24f, 0.24f, 0.24f, 1.f}, rad);
    const float k = r.h - 6.f;
    const float kx = on ? r.x + r.w - 3.f - k : r.x + 3.f;
    c.rect(kx, r.y + 3.f, k, k, on ? kOnAccent : kDim, k * 0.5f);
}

void dayChip(Canvas& c, const Rect& r, std::string_view label, float size, bool on) {
    const float rad = (r.w < r.h ? r.w : r.h) * 0.5f;
    if (on)
        c.rect(r.x, r.y, r.w, r.h, kAccent, rad);
    else
        c.rectOutline(r.x, r.y, r.w, r.h, kDim, rad, 2.f);
    textCenteredIn(c, r, label, size, on ? kOnAccent : kText, FontStyle::Roman);
}

namespace {
// Byte offset of the start of each UTF-8 codepoint.
std::vector<size_t> cpStarts(const std::string& s) {
    std::vector<size_t> out;
    for (size_t i = 0; i < s.size(); ++i)
        if ((static_cast<unsigned char>(s[i]) & 0xC0) != 0x80) out.push_back(i);
    return out;
}
}  // namespace

std::string truncateLeft(Canvas& c, const std::string& s, float maxW, float size,
                         FontStyle style) {
    if (textOf(c).textWidthStyled(s, size, style) <= maxW) return s;
    const std::vector<size_t> st = cpStarts(s);
    for (size_t k = 1; k < st.size(); ++k) {
        std::string t = "\xE2\x80\xA6" + s.substr(st[k]);
        if (textOf(c).textWidthStyled(t, size, style) <= maxW) return t;
    }
    return "\xE2\x80\xA6";
}

std::string truncateRight(Canvas& c, const std::string& s, float maxW, float size,
                          FontStyle style) {
    if (textOf(c).textWidthStyled(s, size, style) <= maxW) return s;
    const std::vector<size_t> st = cpStarts(s);
    for (size_t k = st.size(); k-- > 1;) {
        std::string t = s.substr(0, st[k]) + "\xE2\x80\xA6";
        if (textOf(c).textWidthStyled(t, size, style) <= maxW) return t;
    }
    return "\xE2\x80\xA6";
}

}  // namespace ui
