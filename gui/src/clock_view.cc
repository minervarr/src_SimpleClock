#include "clock_view.hh"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <stdexcept>

#include "app_paths.hh"
#include "back_key.hh"
#include "canvas.hh"
#include "clock/alarm_store.hh"
#include "clock/state_io.hh"
#include "hit_ids.hh"
#include "keys.hh"
#include "font_assets.hh"   // VfeAssets: canvas AssetReader -> vfe::AssetReader
#include "text_atlas.hh"   // vce::uploadTextAtlas
#include "text_compat.hh"
#include "storage.hh"
#include "ui_min_text_size.gen.h"   // kMinReadableTextSizePx (stand-in, see the header)

namespace {

constexpr const char* kTextFace = "fonts/NewCM10-Regular.otf";
constexpr const char* kMonoFace = "fonts/NewCMMono10-Regular.otf";

// stdout/stderr go to logcat through AndroidHost (tag simple_clock).
#define CLOG(...) (std::printf(__VA_ARGS__), std::printf("\n"), std::fflush(stdout))

}  // namespace

ClockView::ClockView() : tc_(sc::posixTimeConv()) {}
ClockView::~ClockView() = default;

// ── lifecycle ────────────────────────────────────────────────────────────────

bool ClockView::create(std::unique_ptr<Host> host) {
    host_ = std::move(host);
    if (!host_ || !host_->init(this)) {
        std::fprintf(stderr, "ClockView: host init failed\n");
        return false;
    }
    scheduler_ = std::make_unique<AlarmScheduler>(host_->nativeApp());
    intent_    = std::make_unique<IntentBridge>(host_->nativeApp());
    installBackKeyHandler(
        host_->nativeApp(),
        // Main leaves Back to the OS; every other screen handles it (UI.md §Input).
        [this] { return screen_ != Screen::Main; },
        [this] { onNavBack(); });
    // The ring thread reports a fallback through the Host's thread-safe event queue,
    // the only cross-thread entry into the app (ARCHITECTURE.md §Threads).
    Host* h = host_.get();
    ringer_.setFallbackCallback([h](const std::string&) { h->postAppEvent(ids::kEvRingerFallback); });

    loadState();
    // After init() (the surface provider wraps the now-created window), as
    // Matrix_Player's PlayerWindow::create does.
    if (!buildRenderer()) return false;
    return true;
}

bool ClockView::buildRenderer() {
    try {
        renderer_ = std::make_unique<Renderer>(host_->surfaceProvider(), host_->assetReader());
    } catch (const std::exception& e) {
        std::fprintf(stderr, "ClockView: Vulkan initialization failed: %s\n", e.what());
        host_->showErrorMessage("Vulkan initialization failed", e.what());
        return false;
    }
    loadFonts();
    onHostResized();
    return true;
}

void ClockView::loadFonts() {
    if (!textFont_.valid()) {
        // The font engine has its own asset seam; wrap the host's reader (in place).
        VfeAssets fontAssets(host_->assetReader());
        if (textFont_.open(fontAssets, kTextFace)) {
            // Matrix_Player reuses the Math slot for monospaced digits so the clock
            // does not jitter as digits change; the clock does the same.
            if (!textFont_.addStyle(fontAssets, kMonoFace, FontStyle::Math))
                std::fprintf(stderr, "ClockView: could not add %s\n", kMonoFace);
        } else {
            std::fprintf(stderr, "ClockView: could not open %s\n", kTextFace);
        }
    }
}

// Bake printable ASCII at every size the screens use, so the first frame of a
// screen is complete instead of missing glyphs for one frame (UI.md: no waiting).
void ClockView::prebakeGlyphs() {
    if (!renderer_ || !textFont_.valid()) return;
    std::vector<uint32_t> cps;
    for (uint32_t c = 32; c < 127; ++c) cps.push_back(c);
    for (uint32_t c : {0x2013u /*–*/, 0x2014u /*—*/, 0x2026u /*…*/, 0x266Au /*♪*/,
                       0x203Au /*›*/, 0x2039u /*‹*/})
        cps.push_back(c);
    const float sizes[] = {m_.text.caption, m_.text.secondary, m_.text.body,
                           m_.text.title, m_.text.header, m_.text.header * 2.0f,
                           m_.text.header * 3.0f, m_.text.header * 4.0f};
    std::vector<int> px;
    for (float s : sizes) px.push_back((int)(s + 0.5f));
    // Sharp path: bake the sizes up front, then hand the font to the renderer. The
    // non-const overload makes draw() bake any size we missed (no host loop).
    (void)textFont_.ensureGlyphs(cps, px);
    vce::uploadTextAtlas(*renderer_, textFont_);
}

void ClockView::run() {
    while (running_) {
        resolvePending();
        const bool canDraw = dirty_ && haveSurface_ && renderer_;
        // While a press is pending the loop must not block (UI.md tap rule).
        host_->pump(canDraw || pending_.id >= 0);
        if (host_->quitRequested()) break;
        // Input, resize and expose events make the host owe a frame (render on demand).
        if (host_->takeFrameRequest()) dirty_ = true;
        // Re-tested AFTER pump(): the surface can vanish inside it (app_shell rule).
        if (dirty_ && haveSurface_ && renderer_) {
            dirty_ = false;
            draw();
            // A size the cache did not have was baked inside draw(); it shows one frame
            // later, so arm exactly that one frame (no continuous loop).
            if (renderer_ && renderer_->takeTextAtlasBaked()) dirty_ = true;
        }
    }
}

void ClockView::shutdown() {
    running_ = false;
    // The ring service owns a ring it started: the sound must outlive this activity.
    // The fallback callback captures host_, which is going away.
    ringer_.setFallbackCallback(nullptr);
    if (!ring_service::active()) ringer_.stop();
    if (host_) host_->stopTimer(ids::kTickTimer);
    renderer_.reset();
}

void ClockView::onHostReady() {
    CLOG("ClockView: host ready (%zu alarms)", alarms_.items.size());
    storage::init(host_->nativeApp());
    hasAccess_ = storage::refreshAccess(host_->nativeApp());
    host_->startTimer(ids::kTickTimer, 1000);
    intent_->requestNotificationPermission();   // Android 13+: the full-screen intent needs it
    // Cold start: anything carrying a fire extra launched us (foreground_ is false).
    checkFire();
    reschedule();
    if (speak_.enabled) applySpeak(host_->nativeApp(), speak_);   // keep-alive + next quarter
    markDirty();
}

void ClockView::onHostResized() {
    if (!renderer_) return;
    renderer_->notifyResized();
    layoutMetrics();
    prebakeGlyphs();
    markDirty();
}

void ClockView::layoutMetrics() {
    W_ = (float)renderer_->width();
    H_ = (float)renderer_->height();
    m_ = computeUiMetrics(std::min(W_, H_), kMinReadableTextSizePx);
    const float dpi = host_->displayDpi();
    dp_ = dpi > 0 ? dpi / 160.f : std::min(W_, H_) / 360.f;
    pad_ = 16.f * dp_;
    rowH_ = std::max(48.f * dp_, 2.6f * m_.text.body);
    topInset_ = (float)host_->safeInsets().top;
}

void ClockView::onAppForegrounded() {
    // Warm fire: onNewIntent -> setIntent put the extra on getIntent() before RESUME.
    checkFire();
    foreground_ = true;
    host_->startTimer(ids::kTickTimer, 1000);
    // Coming back from Settings is when all-files access can have changed (M2.4).
    hasAccess_ = storage::refreshAccess(host_->nativeApp());
    if (screen_ == Screen::Browser) browserLoad(browserDir_);
    reschedule();   // re-arm on every foreground (ADR-005, ADR-010)
    if (speak_.enabled) applySpeak(host_->nativeApp(), speak_);
    refreshSpeakClips();
    markDirty();
}

void ClockView::onAppBackgrounded() {
    foreground_ = false;
    pausedAtMs_ = nowMs();
    pending_.id = -1;
    if (editingLabel_) stopLabelEdit();
    if (previewing_) stopPreview();
    // A ring keeps its tick: the 10-minute timeout must still fire (ADR-012).
    if (screen_ != Screen::Ring) host_->stopTimer(ids::kTickTimer);
}

void ClockView::onHostFocusGained() {
    // A fire delivered while we were already in the foreground arrives here only
    // (onAppForegrounded may not fire). takeFireExtra() makes this idempotent.
    checkFire();
    markDirty();
}

void ClockView::onSurfaceLost() {
    // Keep the Renderer (and its device): only the surface is going away.
    haveSurface_ = false;
    surfaceOnly_ = true;
}

bool ClockView::onSurfaceRecreated() {
    if (renderer_ && surfaceOnly_) {
        surfaceOnly_ = false;
        if (renderer_->recreate_surface()) {
            haveSurface_ = true;
            onHostResized();
            return true;
        }
        renderer_.reset();
    }
    surfaceOnly_ = false;
    if (!renderer_ && !buildRenderer()) return false;
    haveSurface_ = true;
    markDirty();
    return true;
}

void ClockView::onTimer(int) {
    resolvePending();
    if (previewing_ && nowMs() - previewStartMs_ >= 10000) stopPreview();   // 10 s preview
    checkServiceRing();   // the service may have started a ring the intent never told us about
    if (screen_ == Screen::Ring && nowMs() - ringStartMs_ >= sc::kRingTimeoutMs) {
        CLOG("ClockView: ring timed out after %lld ms -- dismissing",
             (long long)(nowMs() - ringStartMs_));
        dismissRing();
    }
    markDirty();
}

void ClockView::onAppEvent(int id, intptr_t, intptr_t) {
    if (id == ids::kEvRingerFallback && screen_ == Screen::Ring) {
        ringNote_ = "Couldn't play " + soundName(ringSound()) + " \xE2\x80\x94 using tone";
        markDirty();
    } else if (id == ids::kEvRingerFallback && previewing_) {
        browserNote_ = "Couldn't play " + soundName(browserSel_) + " \xE2\x80\x94 using tone";
        markDirty();
    }
}

// ── persistence ──────────────────────────────────────────────────────────────

int64_t ClockView::nowMs() const {
    using namespace std::chrono;
    return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
}

void ClockView::loadState() {
    sc::State st = sc::loadState(app_paths::stateDir());
    alarms_ = std::move(st.alarms);
    snooze_ = st.snooze;
    speak_ = sc::loadSpeak(app_paths::stateDir());
    refreshSpeakClips();
    CLOG("ClockView: loaded %zu alarms, snooze=%d", alarms_.items.size(), snooze_.alarmId);
}

void ClockView::saveAlarms() {
    if (!sc::saveAlarms(app_paths::stateDir(), alarms_))
        CLOG("ClockView: could not write alarms.txt");
}

void ClockView::saveSnooze() {
    if (!sc::saveSnooze(app_paths::stateDir(), snooze_))
        CLOG("ClockView: could not write snooze.txt");
}

void ClockView::reschedule() {
    if (!scheduler_) return;
    const int64_t now = nowMs();
    const sc::NextFire nf = sc::nextFire(alarms_, snooze_, now, tc_);
    bool ok = true;
    if (nf.atMs >= 0) {
        ok = scheduler_->schedule(nf.atMs);
        const sc::LocalTime lt = tc_.toLocal(nf.atMs);
        std::string list;
        for (int id : nf.alarmIds) list += (list.empty() ? "" : ",") + std::to_string(id);
        CLOG("next fire %04d-%02d-%02d %02d:%02d ids=[%s]%s%s", lt.year, lt.month, lt.day,
             lt.hour, lt.minute, list.c_str(), nf.isSnooze ? " (snooze)" : "",
             ok ? "" : " REFUSED by the OS");
    } else {
        scheduler_->cancel();
        CLOG("next fire none -- OS alarm cancelled");
    }
    exactOk_ = ok && scheduler_->canScheduleExact();
}

// ── fire / ring ──────────────────────────────────────────────────────────────

void ClockView::checkServiceRing() {
    if (screen_ == Screen::Ring || !ring_service::active()) return;
    std::vector<int> ids = ring_service::activeIds();
    ids.erase(std::remove_if(ids.begin(), ids.end(),
                             [this](int id) { return !alarms_.find(id); }), ids.end());
    if (ids.empty()) return;
    enterRing(ids, /*launchedByAlarm=*/false);
}

void ClockView::checkFire() {
    if (!intent_) return;
    const std::optional<int64_t> t = intent_->takeFireExtra();
    if (!t) {
        checkServiceRing();
        return;
    }
    const int64_t now = nowMs();
    if (now - *t > sc::kRingTimeoutMs) {
        // A stale intent (e.g. the activity restored from recents): only re-arm.
        CLOG("fire extra %lld is stale (%lld ms old) -- ignored", (long long)*t,
             (long long)(now - *t));
        reschedule();
        return;
    }
    const std::vector<int> due = sc::dueForFire(alarms_, snooze_, *t, tc_);
    if (due.empty()) {
        CLOG("fire extra %lld matches no alarm (edited or deleted?) -- not ringing",
             (long long)*t);
        reschedule();
        return;
    }
    // Delivering onNewIntent to a RESUMED singleTask activity pauses and resumes it
    // around the call, so a pause a moment ago means the user was already in the app
    // (inferred from the documented onNewIntent contract; not yet seen on a device).
    const bool wasInApp = foreground_ || (pausedAtMs_ > 0 && now - pausedAtMs_ < 1500);
    enterRing(due, /*launchedByAlarm=*/!wasInApp);
}

void ClockView::enterRing(const std::vector<int>& ids, bool launchedByAlarm) {
    if (screen_ == Screen::Ring) {
        // Already ringing: fold the new alarms into this ring.
        for (int id : ids)
            if (std::find(ringIds_.begin(), ringIds_.end(), id) == ringIds_.end())
                ringIds_.push_back(id);
        reschedule();
        markDirty();
        return;
    }
    if (editingLabel_) stopLabelEdit();
    if (previewing_) stopPreview();   // the ring takes over the Ringer
    if (screen_ == Screen::Browser) closeBrowser();
    ringIds_ = ids;
    ringStartMs_ = nowMs();
    launchedByAlarm_ = launchedByAlarm;
    ringNote_.clear();
    screen_ = Screen::Ring;
    hits_.clear();
    pending_.id = -1;
    std::string list;
    for (int id : ids) list += (list.empty() ? "" : ",") + std::to_string(id);
    CLOG("RING ids=[%s] launchedByAlarm=%d", list.c_str(), launchedByAlarm ? 1 : 0);
    // The service usually started the sound already (ADR-021); do not restart it.
    if (!ring_service::active()) ringer_.start(ringSound());
    ring_service::adopt();   // from here the activity owns the timeout and the bookkeeping
    host_->setKeepAwake(true);
    host_->startTimer(ids::kTickTimer, 1000);
    // Re-arm now, so a later alarm is not lost if this ring is never answered.
    reschedule();
    markDirty();
}

std::string ClockView::ringSound() const {
    for (int id : ringIds_)
        if (const sc::Alarm* a = alarms_.find(id)) return a->sound;
    return {};
}

void ClockView::stopRingSound() {
    ringer_.stop();
    ring_service::clear();
    if (intent_) intent_->stopAlarmService();
}

void ClockView::dismissRing() {
    stopRingSound();
    sc::afterRing(alarms_, ringIds_);
    snooze_ = sc::Snooze{};
    saveAlarms();
    saveSnooze();
    reschedule();
    CLOG("ring dismissed");
    leaveRing();
}

void ClockView::snoozeRing() {
    stopRingSound();
    if (!ringIds_.empty()) {
        snooze_ = sc::Snooze{ringIds_[0], nowMs() + sc::kSnoozeMs};
        // The snooze stands for the whole group, but it records one id; the other
        // alarms of this ring are finished now (ADR-017).
        std::vector<int> rest(ringIds_.begin() + 1, ringIds_.end());
        sc::afterRing(alarms_, rest);
        saveAlarms();
    }
    saveSnooze();
    reschedule();
    CLOG("ring snoozed until %lld", (long long)snooze_.untilMs);
    leaveRing();
}

void ClockView::leaveRing() {
    host_->setKeepAwake(false);
    screen_ = Screen::Main;
    ringIds_.clear();
    ringNote_.clear();
    hits_.clear();
    pending_.id = -1;
    if (!foreground_) host_->stopTimer(ids::kTickTimer);
    if (launchedByAlarm_ && intent_) intent_->moveTaskToBack();
    launchedByAlarm_ = false;
    markDirty();
}

// ── input ────────────────────────────────────────────────────────────────────

void ClockView::onLButtonDown(int x, int y) {
    const float fx = (float)x, fy = (float)y;
    dragTarget_ = ids::kDragNone;
    wheelAccum_ = 0;
    if ((screen_ == Screen::Main || screen_ == Screen::Browser) && listArea_.contains(fx, fy))
        dragTarget_ = ids::kDragList;
    if (screen_ == Screen::Edit) {
        // Wheel columns: left half hour, right half minute (drawEdit sets listArea_
        // to the wheel band).
        if (listArea_.contains(fx, fy))
            dragTarget_ = fx < W_ * 0.5f ? ids::kDragHour : ids::kDragMinute;
    }
    const ui::Hit* h = hits_.test(fx, fy);
    if (editingLabel_ && (!h || h->id != ids::kHitLabel)) stopLabelEdit();
    if (!h) return;
    if (h->inScroll) {
        pending_ = ui::PendingTap{h->id, nowMs()};
    } else {
        pending_.id = -1;
        fireHit(h->id);
    }
}

void ClockView::resolvePending() {
    if (pending_.id >= 0 && nowMs() - pending_.atMs >= ui::kTapResolveMs) {
        const int id = pending_.id;
        pending_.id = -1;
        fireHit(id);
    }
}

void ClockView::onMouseWheel(int, int, int delta) {
    pending_.id = -1;   // it is a drag, not a tap
    if (dragTarget_ == ids::kDragList) {
        listScroll_ = std::clamp(listScroll_ - (float)delta, 0.f, listMaxScroll_);
        markDirty();
    } else if (dragTarget_ == ids::kDragHour || dragTarget_ == ids::kDragMinute) {
        // Dragging down shows earlier values, like a physical wheel.
        wheelAccum_ += (float)delta;
        const float step = std::max(8.f, rowH_ * 0.5f);
        int steps = 0;
        while (wheelAccum_ >= step) { wheelAccum_ -= step; --steps; }
        while (wheelAccum_ <= -step) { wheelAccum_ += step; ++steps; }
        if (steps != 0) {
            if (dragTarget_ == ids::kDragHour)
                draft_.hour = ((draft_.hour + steps) % 24 + 24) % 24;
            else
                draft_.minute = ((draft_.minute + steps) % 60 + 60) % 60;
            markDirty();
        }
    }
}

void ClockView::onDragEnd(int, int) {
    pending_.id = -1;
    // Values are always whole, so the "snap" is dropping the sub-step remainder.
    wheelAccum_ = 0;
    dragTarget_ = ids::kDragNone;
}

void ClockView::onNavBack() {
    switch (screen_) {
        case Screen::Ring: break;   // ignored while ringing (UI.md)
        case Screen::Edit:
            if (editingLabel_) stopLabelEdit();
            else goToMain();
            break;
        case Screen::Main: break;   // the OS default happens (back_key.cc)
        case Screen::Browser: browserUp(); break;   // Up, then Cancel at the root
        case Screen::Speak: leaveSpeak(); break;
    }
}

void ClockView::onTextEditPortable(const std::string& text, size_t) {
    if (!editingLabel_) return;
    draft_.label = text;
    markDirty();
}

void ClockView::onKeyDownPortable(int k) {
    if (editingLabel_ && (k == key::Enter || k == key::Escape)) stopLabelEdit();
}

void ClockView::stopLabelEdit() {
    editingLabel_ = false;
    host_->hideKeyboard();
    markDirty();
}

void ClockView::fireHit(int id) {
    switch (screen_) {
        case Screen::Main: tapMain(id); break;
        case Screen::Edit: tapEdit(id); break;
        case Screen::Ring: tapRing(id); break;
        case Screen::Browser: tapBrowser(id); break;
        case Screen::Speak: tapSpeak(id); break;
    }
    markDirty();
}

void ClockView::goToMain() {
    if (editingLabel_) stopLabelEdit();
    screen_ = Screen::Main;
    hits_.clear();
    pending_.id = -1;
    markDirty();
}

void ClockView::openEdit(int alarmId) {
    const sc::Alarm* a = alarmId >= 0 ? alarms_.find(alarmId) : nullptr;
    if (a) {
        draft_ = *a;
        draftIsNew_ = false;
    } else {
        // New: the next whole hour, once, enabled (UI.md).
        const sc::LocalTime lt = tc_.toLocal(nowMs());
        draft_ = sc::Alarm{};
        draft_.hour = (lt.hour + 1) % 24;
        draft_.minute = 0;
        draft_.days = 0;
        draft_.enabled = true;
        draftIsNew_ = true;
    }
    screen_ = Screen::Edit;
    hits_.clear();
    pending_.id = -1;
    markDirty();
}

void ClockView::saveEdit() {
    draft_.hour = std::clamp(draft_.hour, 0, 23);
    draft_.minute = std::clamp(draft_.minute, 0, 59);
    draft_.days &= sc::kAllDays;
    draft_.enabled = true;   // saving an alarm means wanting it to ring
    if (draftIsNew_) {
        alarms_.add(draft_);
    } else {
        alarms_.update(draft_);
        // An edited alarm drops its pending snooze: the user re-decided its time.
        if (snooze_.alarmId == draft_.id) {
            snooze_ = sc::Snooze{};
            saveSnooze();
        }
    }
    saveAlarms();
    reschedule();
    goToMain();
}

void ClockView::deleteEdit() {
    if (!draftIsNew_) {
        alarms_.remove(draft_.id);
        if (snooze_.alarmId == draft_.id) {
            snooze_ = sc::Snooze{};
            saveSnooze();
        }
        saveAlarms();
        reschedule();
    }
    goToMain();
}

// ── text helpers ─────────────────────────────────────────────────────────────

std::string ClockView::daysSummary(uint8_t days) {
    days &= sc::kAllDays;
    if (days == 0) return "Once";
    if (days == sc::kAllDays) return "Every day";
    if (days == 0x1F) return "Mon\xE2\x80\x93" "Fri";
    if (days == 0x60) return "Weekends";
    static const char* const names[] = {"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"};
    std::string s;
    for (int d = 0; d < 7; ++d)
        if (days & (1u << d)) s += (s.empty() ? "" : " ") + std::string(names[d]);
    return s;
}

std::string ClockView::durationText(int64_t ms) {
    int64_t mins = (ms + 59999) / 60000;   // round up: "in 1 min", never "in 0 min"
    if (mins < 1) mins = 1;
    const int64_t d = mins / 1440, h = (mins % 1440) / 60, mi = mins % 60;
    char buf[48];
    if (d > 0)
        std::snprintf(buf, sizeof buf, "%lld d %lld h", (long long)d, (long long)h);
    else if (h > 0)
        std::snprintf(buf, sizeof buf, "%lld h %lld min", (long long)h, (long long)mi);
    else
        std::snprintf(buf, sizeof buf, "%lld min", (long long)mi);
    return buf;
}

std::string ClockView::soundName(const std::string& sound) const {
    if (sound.empty()) return "Built-in tone";
    const size_t slash = sound.find_last_of('/');
    return slash == std::string::npos ? sound : sound.substr(slash + 1);
}

// ── frame ────────────────────────────────────────────────────────────────────

void ClockView::draw() {
    if ((float)renderer_->width() != W_ || (float)renderer_->height() != H_) layoutMetrics();

    frameCurves_.clear();
    frameShapes_.clear();
    textQuads_.clear();
    Canvas c(frameCurves_, renderer_->width(), renderer_->height(), 0, 0, 0, 0);
    c.useShapes(&frameShapes_);
    if (textFont_.valid()) textOf(c).useTextAtlas(&textFont_, &textQuads_);

    hits_.clear();
    switch (screen_) {
        case Screen::Main: drawMain(c); break;
        case Screen::Edit: drawEdit(c); break;
        case Screen::Ring: drawRing(c); break;
        case Screen::Browser: drawBrowser(c); break;
        case Screen::Speak: drawSpeak(c); break;
    }

    renderer_->draw(frameCurves_, 0, {}, {}, textQuads_, frameShapes_);
    if (renderer_->deviceLost()) {
        // The device is gone (not just the surface): rebuild, as Matrix_Player does.
        std::fprintf(stderr, "ClockView: device lost -- rebuilding renderer\n");
        renderer_.reset();
        surfaceOnly_ = false;
        if (haveSurface_ && buildRenderer()) markDirty();
    }
}
