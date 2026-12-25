// Screen: Ring (UI.md). Big time, label, Snooze and Dismiss. Both act on press.
#include <cstdio>

#include "canvas.hh"
#include "text_compat.hh"   // textOf(canvas): text left Canvas (vk_canvas_text)
#include "clock_view.hh"
#include "hit_ids.hh"

void ClockView::drawRing(Canvas& c) {
    using namespace ui;
    c.rect(0, 0, W_, H_, kRingBg);

    const sc::LocalTime lt = tc_.toLocal(nowMs());
    char hm[8];
    std::snprintf(hm, sizeof hm, "%02d:%02d", lt.hour, lt.minute);
    float big = m_.text.header * 4.f;
    {
        const float w = textOf(c).textWidthStyled(hm, big, FontStyle::Math);
        if (w > W_ - 2.f * pad_) big *= (W_ - 2.f * pad_) / w;
    }
    float y = topInset_ + H_ * 0.10f;
    {
        const float w = textOf(c).textWidthStyled(hm, big, FontStyle::Math);
        textOf(c).textStyled(hm, (W_ - w) * 0.5f, y, big, kText, FontStyle::Math);
    }
    y += big * 1.4f;

    std::string label = "Alarm";
    for (int id : ringIds_)
        if (const sc::Alarm* a = alarms_.find(id); a && !a->label.empty()) {
            label = a->label;
            break;
        }
    label = truncateRight(c, label, W_ - 2.f * pad_, m_.text.title, FontStyle::Roman);
    {
        const float w = textOf(c).textWidthStyled(label, m_.text.title, FontStyle::Roman);
        textOf(c).textStyled(label, (W_ - w) * 0.5f, y, m_.text.title, kText, FontStyle::Roman);
    }
    y += m_.text.title * 2.f;
    if (!ringNote_.empty()) {
        const std::string n =
            truncateRight(c, ringNote_, W_ - 2.f * pad_, m_.text.secondary, FontStyle::Roman);
        const float w = textOf(c).textWidthStyled(n, m_.text.secondary, FontStyle::Roman);
        textOf(c).textStyled(n, (W_ - w) * 0.5f, y, m_.text.secondary, kDim, FontStyle::Roman);
    }

    const float bh = H_ * 0.22f;
    const Rect snooze{pad_ * 1.5f, H_ * 0.47f, W_ - pad_ * 3.f, bh};
    const Rect dismiss{pad_ * 1.5f, snooze.y + bh + pad_ * 1.5f, W_ - pad_ * 3.f, bh};
    c.rect(snooze.x, snooze.y, snooze.w, snooze.h, kPanel, 18.f * dp_);
    const float ts = m_.text.header * 1.2f;
    textCenteredIn(c, Rect{snooze.x, snooze.y, snooze.w, snooze.h * 0.8f}, "Snooze", ts, kText,
                   FontStyle::Roman);
    textCenteredIn(c, Rect{snooze.x, snooze.y + snooze.h * 0.35f, snooze.w, snooze.h * 0.6f},
                   "5 min", m_.text.body, kDim, FontStyle::Roman);
    button(c, dismiss, "Dismiss", ts, kAccent, kOnAccent, 18.f * dp_);
    hits_.add(ids::kHitSnooze, snooze);
    hits_.add(ids::kHitDismiss, dismiss);
}

void ClockView::tapRing(int id) {
    if (id == ids::kHitSnooze) snoozeRing();
    else if (id == ids::kHitDismiss) dismissRing();
}
