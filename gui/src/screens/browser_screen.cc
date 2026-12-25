// Screen: Browser (M2, UI.md). Choose a FLAC/MP3 file from shared storage, with a
// 10-second preview on the alarm stream. Without all-files access it explains why
// and offers "Grant access".
#include <algorithm>
#include <cstdio>

#include "canvas.hh"
#include "text_compat.hh"   // textOf(canvas): text left Canvas (vk_canvas_text)
#include "clock_view.hh"
#include "hit_ids.hh"
#include "storage.hh"

void ClockView::openBrowser() {
    if (editingLabel_) stopLabelEdit();
    hasAccess_ = storage::refreshAccess(host_->nativeApp());
    browserRoot_ = sc::normalizePath(storage::externalRoot().empty() ? "/storage/emulated/0"
                                                                     : storage::externalRoot());
    const std::string music = browserRoot_ + "/Music";
    browserSel_.clear();
    browserNote_.clear();
    listScroll_ = 0;
    screen_ = Screen::Browser;
    hits_.clear();
    pending_.id = -1;
    browserLoad(storage::isDirectory(music) ? music : browserRoot_);
}

void ClockView::browserLoad(const std::string& dir) {
    browserDir_ = sc::isWithin(dir, browserRoot_) ? sc::normalizePath(dir) : browserRoot_;
    browserItems_.clear();
    browserListed_ = false;
    if (!hasAccess_) {
        markDirty();
        return;
    }
    std::vector<sc::DirItem> raw;
    std::string err;
    if (storage::listDir(browserDir_, raw, err)) {
        browserItems_ = sc::filterAndSort(std::move(raw));
        browserListed_ = true;
    } else {
        std::printf("browser: cannot list %s: %s\n", browserDir_.c_str(), err.c_str());
        std::fflush(stdout);
    }
    markDirty();
}

void ClockView::browserUp() {
    stopPreview();
    browserSel_.clear();
    if (sc::normalizePath(browserDir_) == browserRoot_) {
        closeBrowser();   // Up at the root is Cancel (UI.md)
        return;
    }
    listScroll_ = 0;
    browserLoad(sc::parentWithin(browserDir_, browserRoot_));
}

void ClockView::startPreview(const std::string& path) {
    browserNote_.clear();
    // The same Ringer, so the preview plays on the alarm stream at alarm volume.
    ringer_.start(path);
    previewing_ = true;
    previewStartMs_ = nowMs();
    markDirty();
}

void ClockView::stopPreview() {
    if (previewing_) ringer_.stop();
    previewing_ = false;
    markDirty();
}

void ClockView::closeBrowser() {
    stopPreview();
    browserSel_.clear();
    screen_ = Screen::Edit;
    listScroll_ = 0;
    hits_.clear();
    pending_.id = -1;
    markDirty();
}

void ClockView::drawBrowser(Canvas& c) {
    using namespace ui;
    c.rect(0, 0, W_, H_, kBg);

    // ── top bar: ‹ Up  and the path relative to the storage root ──
    const float y0 = topInset_ + pad_ * 0.5f;
    const Rect up{pad_, y0, std::max(88.f * dp_, rowH_ * 1.8f), rowH_};
    textLeftIn(c, up, up.x, "\xE2\x80\xB9 Up", m_.text.body, kAccent, FontStyle::Roman);
    hits_.add(ids::kHitUp, up);
    std::string rel = browserDir_.size() > browserRoot_.size()
                          ? browserDir_.substr(browserRoot_.size())
                          : std::string("/");
    const float px = up.x + up.w + pad_;
    rel = truncateLeft(c, rel, W_ - pad_ - px, m_.text.secondary, FontStyle::Roman);
    textLeftIn(c, up, px, rel, m_.text.secondary, kDim, FontStyle::Roman);
    float y = y0 + rowH_ + pad_ * 0.25f;
    c.rect(pad_, y, W_ - 2.f * pad_, std::max(1.f, dp_), kPanel);
    y += pad_ * 0.25f;

    // ── bottom bar (only with a file tapped): preview line + Cancel / Select ──
    float listBottom = H_ - pad_;
    if (!browserSel_.empty()) {
        const float bh = rowH_;
        const Rect cancel{pad_, H_ - pad_ - bh, (W_ - 3.f * pad_) * 0.5f, bh};
        const Rect select{cancel.x + cancel.w + pad_, cancel.y, cancel.w, bh};
        button(c, cancel, "Cancel", m_.text.body, kPanel, kText, bh * 0.5f);
        button(c, select, "Select", m_.text.body, kAccent, kOnAccent, bh * 0.5f);
        hits_.add(ids::kHitPreviewCancel, cancel);
        hits_.add(ids::kHitSelect, select);
        const float ly = cancel.y - pad_ * 0.5f - m_.text.secondary * 1.6f;
        std::string line = (previewing_ ? "\xE2\x99\xAA " : "") + soundName(browserSel_) +
                           (previewing_ ? " (preview)" : "");
        line = truncateRight(c, line, W_ - 2.f * pad_, m_.text.secondary, FontStyle::Roman);
        textOf(c).textStyled(line, pad_, ly, m_.text.secondary, kAccent, FontStyle::Roman);
        listBottom = ly - pad_ * 0.5f;
        if (!browserNote_.empty()) {
            const std::string n = truncateRight(c, browserNote_, W_ - 2.f * pad_,
                                                 m_.text.caption, FontStyle::Roman);
            const float ny = ly - m_.text.caption * 1.8f;
            textOf(c).textStyled(n, pad_, ny, m_.text.caption, kDim, FontStyle::Roman);
            listBottom = ny - pad_ * 0.5f;
        }
    }

    // ── list ──
    listArea_ = Rect{0, y, W_, std::max(0.f, listBottom - y)};
    const float rh = rowH_;
    // Row 0 is always "Built-in tone"; then the directory, unless access is missing.
    const size_t n = hasAccess_ ? browserItems_.size() : 0;
    const float contentH = rh * (float)(n + 1);
    listMaxScroll_ = std::max(0.f, contentH - listArea_.h);
    listScroll_ = std::clamp(listScroll_, 0.f, listMaxScroll_);
    c.setClip(listArea_.x, listArea_.y, listArea_.w, listArea_.h);
    auto rowRect = [&](size_t i) {
        return Rect{pad_, listArea_.y + rh * (float)i - listScroll_, W_ - 2.f * pad_, rh};
    };
    auto addRowHit = [&](int id, Rect r) {
        const float top = std::max(r.y, listArea_.y);
        const float bot = std::min(r.y + r.h, listArea_.y + listArea_.h);
        if (bot > top) hits_.add(id, Rect{r.x, top, r.w, bot - top}, true);
    };
    {
        const Rect r = rowRect(0);
        const bool cur = draft_.sound.empty();
        textLeftIn(c, r, r.x, "\xE2\x99\xAA Built-in tone", m_.text.body, cur ? kAccent : kText,
                   FontStyle::Roman);
        addRowHit(ids::kHitBuiltIn, r);
    }
    for (size_t i = 0; i < n; ++i) {
        const Rect r = rowRect(i + 1);
        if (r.y + r.h < listArea_.y || r.y > listArea_.y + listArea_.h) continue;
        const sc::DirItem& it = browserItems_[i];
        const std::string full = browserDir_ + "/" + it.name;
        const bool sel = !it.isDir && full == browserSel_;
        if (sel) c.rect(r.x, r.y + 2.f, r.w, r.h - 4.f, kPanel, 8.f * dp_);
        const std::string label =
            std::string(it.isDir ? "\xE2\x80\xBA " : "\xE2\x99\xAA ") + it.name;
        const Color col = it.isDir ? kText : (full == draft_.sound ? kAccent : kText);
        textLeftIn(c, r, r.x + pad_ * 0.25f,
                   truncateRight(c, label, r.w - pad_, m_.text.body, FontStyle::Roman),
                   m_.text.body, col, FontStyle::Roman);
        addRowHit(ids::kHitEntryBase + (int)i, r);
    }
    c.clearClip();

    // ── no access / empty / error ──
    const float msgY = listArea_.y + rh * 1.5f;
    if (!hasAccess_) {
        const char* l1 = "Clock needs \"All files access\"";
        const char* l2 = "to play your music.";
        for (int k = 0; k < 2; ++k) {
            const char* s = k ? l2 : l1;
            const float w = textOf(c).textWidthStyled(s, m_.text.body, FontStyle::Roman);
            textOf(c).textStyled(s, (W_ - w) * 0.5f, msgY + m_.text.body * 1.5f * k, m_.text.body, kText,
                         FontStyle::Roman);
        }
        const Rect grant{W_ * 0.2f, msgY + m_.text.body * 4.f, W_ * 0.6f, rowH_};
        button(c, grant, "Grant access", m_.text.body, kAccent, kOnAccent, rowH_ * 0.5f);
        hits_.add(ids::kHitGrant, grant);
        const char* l3 = "(Built-in tone works without it.)";
        const float w = textOf(c).textWidthStyled(l3, m_.text.secondary, FontStyle::Roman);
        textOf(c).textStyled(l3, (W_ - w) * 0.5f, grant.y + grant.h + pad_, m_.text.secondary, kDim,
                     FontStyle::Roman);
    } else if (browserItems_.empty()) {
        const char* s = browserListed_ ? "No music here" : "Can't open this folder";
        const float w = textOf(c).textWidthStyled(s, m_.text.body, FontStyle::Roman);
        textOf(c).textStyled(s, (W_ - w) * 0.5f, msgY, m_.text.body, kDim, FontStyle::Roman);
    }
}

void ClockView::tapBrowser(int id) {
    switch (id) {
        case ids::kHitUp: browserUp(); return;
        case ids::kHitGrant: storage::requestAccess(host_->nativeApp()); return;
        case ids::kHitBuiltIn:
            stopPreview();
            draft_.sound.clear();
            closeBrowser();
            return;
        case ids::kHitPreviewCancel:
            stopPreview();
            browserSel_.clear();
            return;
        case ids::kHitSelect:
            stopPreview();
            // Into the draft; Edit's Save persists it (ADR-019).
            if (!browserSel_.empty()) draft_.sound = browserSel_;
            closeBrowser();
            return;
        default: break;
    }
    if (id >= ids::kHitEntryBase) {
        const size_t i = (size_t)(id - ids::kHitEntryBase);
        if (i >= browserItems_.size()) return;
        const sc::DirItem it = browserItems_[i];
        const std::string full = browserDir_ + "/" + it.name;
        if (it.isDir) {
            stopPreview();
            browserSel_.clear();
            listScroll_ = 0;
            browserLoad(full);
        } else {
            browserSel_ = full;
            startPreview(full);
        }
    }
}
