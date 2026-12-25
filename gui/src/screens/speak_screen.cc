// Screen: Speak the time (ADR-022). On/off, the From/To window in 15-minute steps, the
// voice-folder status and the battery-optimization button. Back saves (UI.md: no
// separate Save, there is nothing to cancel that a tap cannot undo).
#include <algorithm>
#include <cstdio>

#include "app_paths.hh"
#include "canvas.hh"
#include "text_compat.hh"   // textOf(canvas): text left Canvas (vk_canvas_text)
#include "clock_view.hh"
#include "hit_ids.hh"

#define CLOG(...) (std::printf(__VA_ARGS__), std::printf("\n"), std::fflush(stdout))

namespace {
std::string hhmm(int min) {
    char b[8];
    std::snprintf(b, sizeof b, "%02d:%02d", min / 60, min % 60);
    return b;
}
}  // namespace

std::string ClockView::windowText(const sc::SpeakSettings& s) {
    if (s.fromMin == s.toMin) return "All day, every 15 min";
    return hhmm(s.fromMin) + " - " + hhmm(s.toMin) + ", every 15 min";
}

void ClockView::refreshSpeakClips() {
    prepareBundledClips(host_->nativeApp(), app_paths::stateDir());
    speakMissing_ = Speaker::missingClips(speakVoiceDir(speak_),
                                          bundledVoiceDir(app_paths::stateDir()));
}

void ClockView::applySpeakNow() {
    if (!sc::saveSpeak(app_paths::stateDir(), speak_)) CLOG("could not write speak.txt");
    applySpeak(host_->nativeApp(), speak_);
    refreshSpeakClips();
}

void ClockView::openSpeak() {
    refreshSpeakClips();
    screen_ = Screen::Speak;
    hits_.clear();
    pending_.id = -1;
    markDirty();
}

void ClockView::leaveSpeak() {
    applySpeakNow();
    goToMain();
}

void ClockView::drawSpeak(Canvas& c) {
    using namespace ui;
    c.rect(0, 0, W_, H_, kBg);
    float y = topInset_ + pad_ * 0.5f;

    const float bw = std::max(96.f * dp_, rowH_ * 2.f);
    const Rect done{W_ - pad_ - bw, y, bw, rowH_};
    {
        const float w = textOf(c).textWidthStyled("Done", m_.text.body, FontStyle::Roman);
        textLeftIn(c, done, done.x + done.w - w, "Done", m_.text.body, kAccent, FontStyle::Roman);
    }
    hits_.add(ids::kHitSpeakDone, done);
    textLeftIn(c, Rect{pad_, y, W_ / 2.f, rowH_}, pad_, "Speak the time", m_.text.title, kText,
               FontStyle::Roman);
    y += rowH_ + pad_;

    // ── on/off ──
    {
        const Rect row{pad_, y, W_ - 2.f * pad_, rowH_ * 1.1f};
        c.rect(row.x, row.y, row.w, row.h, kPanel, 10.f * dp_);
        textLeftIn(c, row, row.x + pad_, "Enabled", m_.text.body, kText, FontStyle::Roman);
        const Rect tog{row.x + row.w - pad_ - 52.f * dp_, row.y + (row.h - 30.f * dp_) * 0.5f,
                       52.f * dp_, 30.f * dp_};
        toggle(c, tog, speak_.enabled);
        hits_.add(ids::kHitSpeakEnable, row);
        y += row.h + pad_;
    }

    // ── window: From / To, hour and minute steppers (minute in 15 steps) ──
    for (int b = 0; b < 2; ++b) {
        const int v = b == 0 ? speak_.fromMin : speak_.toMin;
        const Rect row{pad_, y, W_ - 2.f * pad_, rowH_ * 1.3f};
        c.rect(row.x, row.y, row.w, row.h, kPanel, 10.f * dp_);
        textLeftIn(c, row, row.x + pad_, b == 0 ? "From" : "To", m_.text.body, kDim,
                   FontStyle::Roman);
        const float bs = row.h * 0.62f;   // stepper button square
        float x = row.x + row.w - pad_;
        // right to left: [-] mm [+]  :  [-] hh [+]
        auto stepper = [&](int part, int plusId, int minusId, const char* txt) {
            const float tw = textOf(c).textWidthStyled(txt, m_.text.title, FontStyle::Math);
            x -= bs;
            Rect plus{x, row.y + (row.h - bs) * 0.5f, bs, bs};
            c.rect(plus.x, plus.y, plus.w, plus.h, kBg, 8.f * dp_);
            textCenteredIn(c, plus, "+", m_.text.title, kAccent, FontStyle::Roman);
            hits_.add(plusId, Rect{plus.x - 2.f * dp_, row.y, plus.w + 4.f * dp_, row.h});
            x -= tw + pad_ * 0.5f;
            textLeftIn(c, row, x, txt, m_.text.title, kText, FontStyle::Math);
            x -= pad_ * 0.5f + bs;
            Rect minus{x, row.y + (row.h - bs) * 0.5f, bs, bs};
            c.rect(minus.x, minus.y, minus.w, minus.h, kBg, 8.f * dp_);
            textCenteredIn(c, minus, "-", m_.text.title, kAccent, FontStyle::Roman);
            hits_.add(minusId, Rect{minus.x - 2.f * dp_, row.y, minus.w + 4.f * dp_, row.h});
            (void)part;
        };
        char hh[4], mm[4];
        std::snprintf(hh, sizeof hh, "%02d", v / 60);
        std::snprintf(mm, sizeof mm, "%02d", v % 60);
        stepper(1, ids::kHitSpeakStep + b * 4 + 2, ids::kHitSpeakStep + b * 4 + 3, mm);
        x -= pad_ * 0.5f;
        stepper(0, ids::kHitSpeakStep + b * 4 + 0, ids::kHitSpeakStep + b * 4 + 1, hh);
        y += row.h + pad_ * 0.6f;
    }
    {
        const std::string s = speak_.fromMin > speak_.toMin
                                  ? "The window crosses midnight."
                                  : (speak_.fromMin == speak_.toMin ? "From = To means all day."
                                                                    : "Outside it, silence.");
        const float w = textOf(c).textWidthStyled(s, m_.text.caption, FontStyle::Roman);
        textOf(c).textStyled(s, (W_ - w) * 0.5f, y, m_.text.caption, kDim, FontStyle::Roman);
        y += m_.text.caption * 2.2f;
    }

    // ── what it does ──
    const char* const notes[] = {"Says the time (24 h, local) on the quarter hour,",
                                 "only while the screen is off. It uses the alarm",
                                 "volume, never the media volume."};
    for (const char* n : notes) {
        textOf(c).textStyled(n, pad_, y, m_.text.secondary, kDim, FontStyle::Roman);
        y += m_.text.secondary * 1.5f;
    }
    y += pad_ * 0.5f;

    // ── voice clips ──
    {
        const std::string dir = truncateLeft(c, speakVoiceDir(speak_), W_ - 2.f * pad_,
                                             m_.text.caption, FontStyle::Roman);
        textOf(c).textStyled("Voice folder", pad_, y, m_.text.secondary, kText, FontStyle::Roman);
        y += m_.text.secondary * 1.5f;
        textOf(c).textStyled(dir, pad_, y, m_.text.caption, kDim, FontStyle::Roman);
        y += m_.text.caption * 1.7f;
        std::string st;
        if (speakMissing_.empty()) {
            st = "All 30 clips found.";
        } else {
            st = std::to_string(speakMissing_.size()) + " of 30 clips missing: ";
            for (size_t i = 0; i < speakMissing_.size() && i < 6; ++i)
                st += (i ? " " : "") + speakMissing_[i];
            if (speakMissing_.size() > 6) st += " ...";
        }
        st = truncateRight(c, st, W_ - 2.f * pad_, m_.text.caption, FontStyle::Roman);
        textOf(c).textStyled(st, pad_, y, m_.text.caption, speakMissing_.empty() ? kAccent : kDanger,
                     FontStyle::Roman);
        y += m_.text.caption * 1.7f;
        const char* nm = "Files: son_las h00..h23 horas y minutos treinta cuarenta (.flac or .mp3)";
        textOf(c).textStyled(truncateRight(c, nm, W_ - 2.f * pad_, m_.text.caption, FontStyle::Roman),
                     pad_, y, m_.text.caption, kDim, FontStyle::Roman);
        y += m_.text.caption * 2.4f;
    }

    // ── battery ──
    const Rect bat{W_ * 0.1f, std::min(y, H_ - pad_ - rowH_), W_ * 0.8f, rowH_};
    button(c, bat, "Allow background use", m_.text.body, kPanel, kAccent, rowH_ * 0.5f);
    hits_.add(ids::kHitSpeakBattery, bat);
}

void ClockView::tapSpeak(int id) {
    if (id == ids::kHitSpeakDone) { leaveSpeak(); return; }
    if (id == ids::kHitSpeakEnable) { speak_.enabled = !speak_.enabled; return; }
    if (id == ids::kHitSpeakBattery) { requestBatteryExemption(host_->nativeApp()); return; }
    if (id < ids::kHitSpeakStep || id >= ids::kHitSpeakStep + 8) return;
    const int n = id - ids::kHitSpeakStep, bound = n / 4, op = n % 4;
    int& v = bound == 0 ? speak_.fromMin : speak_.toMin;
    constexpr int kDay = 24 * 60;
    const int delta = op == 0 ? 60 : op == 1 ? -60 : op == 2 ? sc::kSpeakStepMin : -sc::kSpeakStepMin;
    v = ((v + delta) % kDay + kDay) % kDay;
}
