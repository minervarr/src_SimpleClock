// Screen: Main (UI.md). The clock, the next-alarm line, the alarm list, the
// exact-alarm banner, the reboot notice and the + button.
#include <algorithm>
#include <cstdio>

#include "canvas.hh"
#include "text_compat.hh"   // textOf(canvas): text left Canvas (vk_canvas_text)
#include "clock_view.hh"
#include "hit_ids.hh"

namespace {
const char* const kWeekdayNames[] = {"Monday", "Tuesday", "Wednesday", "Thursday",
                                     "Friday", "Saturday", "Sunday"};
const char* const kMonthNames[] = {"January", "February", "March", "April", "May", "June",
                                   "July", "August", "September", "October", "November",
                                   "December"};
}  // namespace

void ClockView::drawMain(Canvas& c) {
    using namespace ui;
    c.rect(0, 0, W_, H_, kBg);   // the render pass clears to black; this gives #0A0A0A

    const int64_t now = nowMs();
    const sc::LocalTime lt = tc_.toLocal(now);
    char hm[8], ss[8], date[64];
    std::snprintf(hm, sizeof hm, "%02d:%02d", lt.hour, lt.minute);
    std::snprintf(ss, sizeof ss, ":%02d", lt.second);
    std::snprintf(date, sizeof date, "%s, %d %s", kWeekdayNames[lt.weekday], lt.day,
                  kMonthNames[lt.month - 1]);

    // ── clock ──
    float y = topInset_ + pad_ * 2.f;
    const float small = m_.text.title;
    float big = m_.text.header * 3.f;
    {
        // Keep HH:MM + :ss inside the width on a narrow screen.
        const float wAt = textOf(c).textWidthStyled(hm, big, FontStyle::Math) +
                          textOf(c).textWidthStyled(ss, small, FontStyle::Math);
        if (wAt > W_ - 2.f * pad_) big *= (W_ - 2.f * pad_) / wAt;
    }
    const float wBig = textOf(c).textWidthStyled(hm, big, FontStyle::Math);
    const float wSmall = textOf(c).textWidthStyled(ss, small, FontStyle::Math);
    const float x0 = (W_ - (wBig + wSmall)) * 0.5f;
    textOf(c).textStyled(hm, x0, y, big, kText, FontStyle::Math);
    textOf(c).textStyled(ss, x0 + wBig, y + big - small, small, kDim, FontStyle::Math);
    y += big * 1.35f;
    {
        const float w = textOf(c).textWidthStyled(date, m_.text.body, FontStyle::Roman);
        textOf(c).textStyled(date, (W_ - w) * 0.5f, y, m_.text.body, kDim, FontStyle::Roman);
    }
    y += m_.text.body * 1.8f;

    // ── next alarm ──
    const sc::NextFire nf = sc::nextFire(alarms_, snooze_, now, tc_);
    if (nf.atMs >= 0) {
        std::string s = (nf.isSnooze ? "Snoozed, rings in " : "Next alarm in ") +
                        durationText(nf.atMs - now);
        const float w = textOf(c).textWidthStyled(s, m_.text.secondary, FontStyle::Roman);
        textOf(c).textStyled(s, (W_ - w) * 0.5f, y, m_.text.secondary, kAccent, FontStyle::Roman);
    }
    y += m_.text.secondary * 2.0f;
    c.rect(pad_, y, W_ - 2.f * pad_, std::max(1.f, dp_), kPanel);
    y += pad_ * 0.5f;

    // ── speak the time (ADR-022): tap the row for its settings, the switch for on/off ──
    {
        const Rect row{pad_, y, W_ - 2.f * pad_, rowH_ * 1.1f};
        c.rect(row.x, row.y, row.w, row.h, kPanel, 10.f * dp_);
        const Rect tog{row.x + row.w - pad_ - 52.f * dp_, row.y + (row.h - 30.f * dp_) * 0.5f,
                       52.f * dp_, 30.f * dp_};
        textLeftIn(c, Rect{row.x, row.y - row.h * 0.18f, row.w, row.h}, row.x + pad_,
                   "Speak the time", m_.text.body, speak_.enabled ? kText : kDim,
                   FontStyle::Roman);
        std::string sub = windowText(speak_);
        if (speak_.enabled && !speakMissing_.empty())
            sub = std::to_string(speakMissing_.size()) + " voice clips missing";
        sub = truncateRight(c, sub, tog.x - row.x - pad_ * 2.f, m_.text.caption, FontStyle::Roman);
        textLeftIn(c, Rect{row.x, row.y + row.h * 0.22f, row.w, row.h}, row.x + pad_, sub,
                   m_.text.caption,
                   speak_.enabled && !speakMissing_.empty() ? kDanger : kDim, FontStyle::Roman);
        toggle(c, tog, speak_.enabled);
        hits_.add(ids::kHitSpeakRow, row);
        hits_.add(ids::kHitSpeakToggle, Rect{tog.x - pad_, row.y, tog.w + 2.f * pad_, row.h});
        y += row.h + pad_ * 0.5f;
    }

    // ── footer (bottom-up): + button, reboot notice, exact-alarm banner ──
    const float addD = std::max(56.f * dp_, rowH_ * 1.1f);
    const float addX = W_ - pad_ - addD, addY = H_ - pad_ - addD;
    float footerTop = addY - pad_ * 0.5f;
    const float noteSize = m_.text.caption;
    const float noteY = H_ - pad_ - noteSize * 2.6f;
    textOf(c).textStyled("Open Clock once after a reboot", pad_, noteY, noteSize, kDim, FontStyle::Roman);
    textOf(c).textStyled("to re-arm alarms", pad_, noteY + noteSize * 1.4f, noteSize, kDim,
                 FontStyle::Roman);
    if (!exactOk_) {
        const Rect banner{pad_, footerTop - rowH_ * 1.3f, W_ - 2.f * pad_, rowH_ * 1.2f};
        c.rect(banner.x, banner.y, banner.w, banner.h, Color{0.25f, 0.12f, 0.12f, 1.f},
               8.f * dp_);
        const float s = m_.text.secondary;
        textOf(c).textStyled("! Exact alarms are off \xE2\x80\x94", banner.x + pad_,
                     banner.y + banner.h * 0.5f - s * 1.15f, s, kText, FontStyle::Roman);
        textOf(c).textStyled("tap to allow", banner.x + pad_, banner.y + banner.h * 0.5f + s * 0.05f, s,
                     kText, FontStyle::Roman);
        hits_.add(ids::kHitExactBanner, banner);
        footerTop = banner.y - pad_ * 0.5f;
    }

    // ── alarm list ──
    listArea_ = Rect{0, y, W_, std::max(0.f, footerTop - y)};
    const float rh = rowH_ * 1.25f;
    const float contentH = rh * (float)alarms_.items.size();
    listMaxScroll_ = std::max(0.f, contentH - listArea_.h);
    listScroll_ = std::clamp(listScroll_, 0.f, listMaxScroll_);
    if (alarms_.items.empty()) {
        const char* s = "No alarms. Tap + to add one.";
        const float w = textOf(c).textWidthStyled(s, m_.text.body, FontStyle::Roman);
        textOf(c).textStyled(s, (W_ - w) * 0.5f, y + rowH_, m_.text.body, kDim, FontStyle::Roman);
    }
    c.setClip(listArea_.x, listArea_.y, listArea_.w, listArea_.h);
    for (size_t i = 0; i < alarms_.items.size(); ++i) {
        const sc::Alarm& a = alarms_.items[i];
        const Rect row{pad_, listArea_.y + rh * (float)i - listScroll_, W_ - 2.f * pad_,
                       rh - 6.f * dp_};
        if (row.y + row.h < listArea_.y || row.y > listArea_.y + listArea_.h) continue;
        c.rect(row.x, row.y, row.w, row.h, kPanel, 10.f * dp_);
        char t[8];
        std::snprintf(t, sizeof t, "%02d:%02d", a.hour, a.minute);
        const float ts = m_.text.title * 1.25f;
        textLeftIn(c, row, row.x + pad_, t, ts, a.enabled ? kText : kDim, FontStyle::Math);
        const float tw = textOf(c).textWidthStyled(t, ts, FontStyle::Math);
        std::string sub = daysSummary(a.days);
        if (!a.sound.empty()) sub += "  \xE2\x99\xAA";   // ♪: a music file is set (M2)
        if (!a.label.empty()) sub += "  " + a.label;
        const Rect tog{row.x + row.w - pad_ - 52.f * dp_, row.y + (row.h - 30.f * dp_) * 0.5f,
                       52.f * dp_, 30.f * dp_};
        const float subX = row.x + pad_ * 2.f + tw;
        sub = truncateRight(c, sub, tog.x - pad_ - subX, m_.text.secondary, FontStyle::Roman);
        textLeftIn(c, row, subX, sub, m_.text.secondary, kDim, FontStyle::Roman);
        toggle(c, tog, a.enabled);
        // Clip the hit rects to the visible list so a half-hidden row can't steal a tap
        // meant for the footer.
        Rect vis = row;
        const float top = std::max(vis.y, listArea_.y);
        const float bot = std::min(vis.y + vis.h, listArea_.y + listArea_.h);
        vis.y = top;
        vis.h = std::max(0.f, bot - top);
        hits_.add(ids::kHitRowBase + (int)i, vis, true);
        Rect tv{tog.x - pad_, vis.y, tog.w + 2.f * pad_, vis.h};
        hits_.add(ids::kHitToggleBase + (int)i, tv, true);
    }
    c.clearClip();

    // + drawn last so it sits over the list.
    c.rect(addX, addY, addD, addD, kAccent, addD * 0.5f);
    const float bar = addD * 0.42f, th = std::max(2.f, 3.f * dp_);
    c.rect(addX + (addD - bar) * 0.5f, addY + (addD - th) * 0.5f, bar, th, kOnAccent);
    c.rect(addX + (addD - th) * 0.5f, addY + (addD - bar) * 0.5f, th, bar, kOnAccent);
    hits_.add(ids::kHitAdd, Rect{addX, addY, addD, addD});
}

void ClockView::tapMain(int id) {
    if (id == ids::kHitAdd) {
        openEdit(-1);
    } else if (id == ids::kHitSpeakRow) {
        openSpeak();
    } else if (id == ids::kHitSpeakToggle) {
        speak_.enabled = !speak_.enabled;
        applySpeakNow();
    } else if (id == ids::kHitExactBanner) {
        if (scheduler_) scheduler_->openExactAlarmSettings();
    } else if (id >= ids::kHitToggleBase && id < ids::kHitToggleBase + 1000) {
        const size_t i = (size_t)(id - ids::kHitToggleBase);
        if (i < alarms_.items.size()) {
            sc::Alarm& a = alarms_.items[i];
            a.enabled = !a.enabled;
            if (!a.enabled && snooze_.alarmId == a.id) {
                snooze_ = sc::Snooze{};
                saveSnooze();
            }
            saveAlarms();
            reschedule();
        }
    } else if (id >= ids::kHitRowBase && id < ids::kHitRowBase + 1000) {
        const size_t i = (size_t)(id - ids::kHitRowBase);
        if (i < alarms_.items.size()) openEdit(alarms_.items[i].id);
    }
}
