// Screen: Edit (UI.md). Hour and minute wheels with steppers, day chips, label,
// the live "Rings in" preview, Save / Cancel / Delete.
#include <algorithm>
#include <cstdio>

#include "canvas.hh"
#include "text_compat.hh"   // textOf(canvas): text left Canvas (vk_canvas_text)
#include "clock_view.hh"
#include "hit_ids.hh"

namespace {
void arrow(Canvas& c, const Rect& r, bool up, Color col) {
    const float cx = r.x + r.w * 0.5f, cy = r.y + r.h * 0.5f;
    const float hw = std::min(r.w, r.h) * 0.28f, hh = hw * 0.8f;
    if (up)
        c.triangle(cx - hw, cy + hh * 0.5f, cx + hw, cy + hh * 0.5f, cx, cy - hh, col);
    else
        c.triangle(cx - hw, cy - hh * 0.5f, cx + hw, cy - hh * 0.5f, cx, cy + hh, col);
}
}  // namespace

void ClockView::drawEdit(Canvas& c) {
    using namespace ui;
    c.rect(0, 0, W_, H_, kBg);

    // When the keyboard is up, slide everything up so the label row stays visible.
    const float kb = (float)host_->keyboardInset();
    float y0 = topInset_ + pad_ * 0.5f;

    // ── top bar ──
    const float bw = std::max(96.f * dp_, rowH_ * 2.f);
    const Rect cancel{pad_, y0, bw, rowH_};
    const Rect save{W_ - pad_ - bw, y0, bw, rowH_};
    textLeftIn(c, cancel, cancel.x, "Cancel", m_.text.body, kText, FontStyle::Roman);
    {
        const float w = textOf(c).textWidthStyled("Save", m_.text.body, FontStyle::Roman);
        textLeftIn(c, save, save.x + save.w - w, "Save", m_.text.body, kAccent, FontStyle::Roman);
    }
    hits_.add(ids::kHitCancel, cancel);
    hits_.add(ids::kHitSave, save);

    // Below the top bar, the body can shift up for the keyboard.
    const float labelRowY = H_ * 0.55f;
    const float shift =
        (editingLabel_ && kb > 0) ? std::max(0.f, labelRowY + rowH_ + pad_ - (H_ - kb)) : 0.f;
    float y = y0 + rowH_ + pad_ - shift;

    // ── wheels ──
    const float digit = m_.text.header * 2.5f;
    const float stepH = rowH_;
    const float colW = W_ * 0.30f;
    const float hourCx = W_ * 0.5f - colW * 0.62f, minCx = W_ * 0.5f + colW * 0.62f;
    const Rect hUp{hourCx - colW * 0.5f, y, colW, stepH};
    const Rect mUp{minCx - colW * 0.5f, y, colW, stepH};
    const float digitsY = y + stepH + pad_ * 0.5f;
    const Rect hDn{hUp.x, digitsY + digit * 1.25f + pad_ * 0.5f, colW, stepH};
    const Rect mDn{mUp.x, hDn.y, colW, stepH};
    arrow(c, hUp, true, kDim);
    arrow(c, mUp, true, kDim);
    arrow(c, hDn, false, kDim);
    arrow(c, mDn, false, kDim);
    hits_.add(ids::kHitHourUp, hUp);
    hits_.add(ids::kHitMinuteUp, mUp);
    hits_.add(ids::kHitHourDown, hDn);
    hits_.add(ids::kHitMinuteDown, mDn);
    char hh[4], mm[4];
    std::snprintf(hh, sizeof hh, "%02d", draft_.hour);
    std::snprintf(mm, sizeof mm, "%02d", draft_.minute);
    const Rect hDig{hUp.x, digitsY, colW, digit * 1.25f};
    const Rect mDig{mUp.x, digitsY, colW, digit * 1.25f};
    c.rect(hDig.x, hDig.y, hDig.w, hDig.h, kPanel, 12.f * dp_);
    c.rect(mDig.x, mDig.y, mDig.w, mDig.h, kPanel, 12.f * dp_);
    textCenteredIn(c, hDig, hh, digit, kText, FontStyle::Math);
    textCenteredIn(c, mDig, mm, digit, kText, FontStyle::Math);
    textCenteredIn(c, Rect{hDig.x + hDig.w, hDig.y, mDig.x - hDig.x - hDig.w, hDig.h}, ":",
                   digit, kDim, FontStyle::Math);
    // The drag band for the wheels (onLButtonDown reads it as listArea_).
    listArea_ = Rect{0, hUp.y, W_, hDn.y + hDn.h - hUp.y};
    y = hDn.y + hDn.h + pad_;

    // ── day chips ──
    static const char* const kDayLetters[] = {"M", "T", "W", "T", "F", "S", "S"};
    const float gap = 8.f * dp_;
    const float chip = std::min(rowH_, (W_ - 2.f * pad_ - 6.f * gap) / 7.f);
    float cx = (W_ - (7.f * chip + 6.f * gap)) * 0.5f;
    for (int d = 0; d < 7; ++d) {
        const Rect r{cx, y, chip, chip};
        dayChip(c, r, kDayLetters[d], m_.text.body, (draft_.days >> d) & 1u);
        hits_.add(ids::kHitDayBase + d, r);
        cx += chip + gap;
    }
    y += chip + pad_ * 0.5f;
    {
        const std::string s = daysSummary(draft_.days);
        const float w = textOf(c).textWidthStyled(s, m_.text.secondary, FontStyle::Roman);
        textOf(c).textStyled(s, (W_ - w) * 0.5f, y, m_.text.secondary, kDim, FontStyle::Roman);
        y += m_.text.secondary * 2.f;
    }

    // ── label ──
    y = std::max(y, labelRowY - shift);
    const Rect labelRow{pad_, y, W_ - 2.f * pad_, rowH_};
    textLeftIn(c, labelRow, labelRow.x, "Label", m_.text.body, kDim, FontStyle::Roman);
    const float fieldX = labelRow.x + std::max(90.f * dp_, m_.text.body * 4.f);
    const Rect field{fieldX, labelRow.y + 4.f * dp_, labelRow.x + labelRow.w - fieldX,
                     rowH_ - 8.f * dp_};
    c.rect(field.x, field.y, field.w, field.h, kPanel, 8.f * dp_);
    if (editingLabel_) c.rectOutline(field.x, field.y, field.w, field.h, kAccent, 8.f * dp_, 2.f);
    {
        std::string shown = draft_.label;
        Color col = kText;
        if (shown.empty() && !editingLabel_) {
            shown = "Optional";
            col = kDim;
        }
        if (editingLabel_) shown += "|";
        shown = truncateLeft(c, shown, field.w - pad_, m_.text.body, FontStyle::Roman);
        textLeftIn(c, field, field.x + pad_ * 0.5f, shown, m_.text.body, col, FontStyle::Roman);
    }
    hits_.add(ids::kHitLabel, labelRow);
    y += rowH_ + pad_ * 0.5f;

    // ── sound (M2) ──
    {
        const Rect row{pad_, y, W_ - 2.f * pad_, rowH_};
        textLeftIn(c, row, row.x, "Sound", m_.text.body, kDim, FontStyle::Roman);
        const float vx = fieldX;
        const float chevW = textOf(c).textWidthStyled("\xE2\x80\xBA", m_.text.title, FontStyle::Roman);
        std::string name = soundName(draft_.sound);
        name = truncateRight(c, name, row.x + row.w - vx - chevW - pad_, m_.text.body,
                             FontStyle::Roman);
        textLeftIn(c, row, vx, name, m_.text.body, kText, FontStyle::Roman);
        textLeftIn(c, row, row.x + row.w - chevW, "\xE2\x80\xBA", m_.text.title, kDim,
                   FontStyle::Roman);
        hits_.add(ids::kHitSound, row);
        y += rowH_ + pad_ * 0.5f;
    }

    // ── rings in (live preview) ──
    {
        sc::Alarm probe = draft_;
        probe.enabled = true;
        const int64_t now = nowMs();
        const int64_t at = sc::nextFireMs(probe, now, tc_);
        if (at >= 0) {
            const std::string s = "Rings in " + durationText(at - now);
            const float w = textOf(c).textWidthStyled(s, m_.text.secondary, FontStyle::Roman);
            textOf(c).textStyled(s, (W_ - w) * 0.5f, y + pad_, m_.text.secondary, kAccent,
                         FontStyle::Roman);
        }
        y += m_.text.secondary * 2.f + pad_;
    }

    // ── delete (existing alarms only) ──
    if (!draftIsNew_) {
        const Rect del{W_ * 0.25f, std::max(y + pad_, H_ - pad_ * 2.f - rowH_ - shift), W_ * 0.5f,
                       rowH_};
        button(c, del, "Delete", m_.text.body, kDanger, kText, rowH_ * 0.5f);
        hits_.add(ids::kHitDelete, del);
    }
}

void ClockView::tapEdit(int id) {
    switch (id) {
        case ids::kHitCancel: goToMain(); return;
        case ids::kHitSave: saveEdit(); return;
        case ids::kHitDelete: deleteEdit(); return;
        case ids::kHitHourUp: draft_.hour = (draft_.hour + 1) % 24; return;
        case ids::kHitHourDown: draft_.hour = (draft_.hour + 23) % 24; return;
        case ids::kHitMinuteUp: draft_.minute = (draft_.minute + 1) % 60; return;
        case ids::kHitMinuteDown: draft_.minute = (draft_.minute + 59) % 60; return;
        case ids::kHitSound: openBrowser(); return;
        case ids::kHitLabel:
            if (!editingLabel_) {
                editingLabel_ = true;
                host_->showKeyboard(draft_.label, draft_.label.size());
            }
            return;
        default: break;
    }
    if (id >= ids::kHitDayBase && id < ids::kHitDayBase + 7)
        draft_.days ^= (uint8_t)(1u << (id - ids::kHitDayBase));
}
