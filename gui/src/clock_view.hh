#pragma once
// ClockView: the whole app view. Screens, input and the frame loop.
// No OS headers here (CLAUDE.md rule 2): the OS is reached through app_shell's
// Host and the plain-C++ interfaces in platform/android/*.hh.

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "app_view.hh"
#include "host.hh"
#include "raster_font.hh"  // RasterFont: the TextFont every glyph quad comes from
#include "renderer.hh"
#include "ui_metrics.hh"

#include "clock/alarm.hh"
#include "clock/file_filter.hh"
#include "clock/schedule.hh"
#include "clock/speak.hh"

#include "alarm_scheduler.hh"
#include "intent_bridge.hh"
#include "ring_service.hh"
#include "ringer.hh"
#include "speak_control.hh"
#include "speaker.hh"
#include "widgets.hh"

class Canvas;

class ClockView : public AppView {
public:
    ClockView();
    ~ClockView() override;

    bool create(std::unique_ptr<Host> host);
    void run();
    void shutdown() override;

    // AppView
    void onHostReady() override;
    void onHostResized() override;
    void onHostLayoutInvalidated() override { markDirty(); }
    void onAppForegrounded() override;
    void onAppBackgrounded() override;
    void onHostFocusGained() override;
    void onSurfaceLost() override;
    bool onSurfaceRecreated() override;
    void onTimer(int id) override;
    void onAppEvent(int id, intptr_t p1, intptr_t p2) override;
    void onLButtonDown(int x, int y) override;
    void onLButtonDblClk(int x, int y) override { onLButtonDown(x, y); }
    void onMouseWheel(int x, int y, int delta) override;
    void onDragEnd(int dx, int dy) override;
    void onNavBack() override;
    void onTextEditPortable(const std::string& text, size_t cursorByte) override;
    void onKeyDownPortable(int key) override;

private:
    enum class Screen { Main, Edit, Ring, Browser, Speak };

    // ── rendering ──
    bool buildRenderer();
    void loadFonts();
    void prebakeGlyphs();
    void draw();
    void markDirty() { dirty_ = true; }
    void layoutMetrics();

    // ── state + persistence (ADR-009) ──
    void loadState();
    void saveAlarms();
    void saveSnooze();
    void reschedule();
    int64_t nowMs() const;

    // ── fire / ring (ARCHITECTURE.md §Alarm lifecycle) ──
    void checkFire();
    // The ring service is sounding but we got no fire extra (app in front, or opened
    // by hand while it rings): show the Ring screen for it.
    void checkServiceRing();
    void stopRingSound();   // Ringer + ring state + the Java service
    void enterRing(const std::vector<int>& ids, bool launchedByAlarm);
    void dismissRing();
    void snoozeRing();
    void leaveRing();
    std::string ringSound() const;

    // ── input ──
    void fireHit(int id);
    void resolvePending();
    void goToMain();
    void openEdit(int alarmId);   // -1 = new
    void saveEdit();
    void deleteEdit();
    void stopLabelEdit();

    // ── screens (gui/src/screens/*.cc) ──
    void drawMain(Canvas& c);
    void drawEdit(Canvas& c);
    void drawRing(Canvas& c);
    void drawBrowser(Canvas& c);
    void drawSpeak(Canvas& c);
    void tapMain(int id);
    void tapEdit(int id);
    void tapRing(int id);
    void tapBrowser(int id);
    void tapSpeak(int id);

    // ── browser (M2, gui/src/screens/browser_screen.cc) ──
    void openBrowser();
    void browserLoad(const std::string& dir);
    void browserUp();
    void startPreview(const std::string& path);
    void stopPreview();
    void closeBrowser();

    // ── speak the time (ADR-022, gui/src/screens/speak_screen.cc) ──
    void openSpeak();
    void leaveSpeak();            // saves, re-arms the OS alarm, back to Main
    void applySpeakNow();         // persist + make the OS match speak_
    void refreshSpeakClips();     // which of the 30 clips are missing
    static std::string windowText(const sc::SpeakSettings& s);   // "07:00 - 22:00"

    // ── text helpers ──
    static std::string daysSummary(uint8_t days);
    static std::string durationText(int64_t ms);   // "9 h 18 min"
    std::string soundName(const std::string& sound) const;

    std::unique_ptr<Host>     host_;
    std::unique_ptr<Renderer> renderer_;
    RasterFont textFont_;
    UiMetrics  m_{};
    // Layout scalars recomputed from the surface size (UI.md).
    float W_ = 0, H_ = 0, dp_ = 1, pad_ = 16, rowH_ = 48, topInset_ = 0;

    std::vector<float> frameCurves_, frameShapes_, textQuads_;

    bool running_     = true;
    bool dirty_       = true;
    bool haveSurface_ = true;    // false between onSurfaceLost and onSurfaceRecreated
    bool surfaceOnly_ = false;   // the surface went away but the device is kept
    bool foreground_  = false;   // between RESUME and PAUSE
    int64_t pausedAtMs_ = 0;     // when the last PAUSE arrived (0 = never)

    // ── model ──
    sc::TimeConv  tc_;
    sc::AlarmList alarms_;
    sc::Snooze    snooze_;
    std::unique_ptr<AlarmScheduler> scheduler_;
    std::unique_ptr<IntentBridge>   intent_;
    // The process-wide Ringer: the ring SERVICE may already be sounding when we get on
    // screen (ADR-021).
    Ringer& ringer_ = Ringer::shared();
    bool exactOk_ = true;   // canScheduleExact() and the last setAlarmClock succeeded

    // ── screen state ──
    Screen screen_ = Screen::Main;
    ui::HitList    hits_;
    ui::PendingTap pending_;
    float listScroll_ = 0, listMaxScroll_ = 0;
    Rect  listArea_{};
    int   dragTarget_ = 0;     // what a drag that started at the last press moves
    float wheelAccum_ = 0;

    // Edit
    sc::Alarm draft_;
    bool      draftIsNew_   = false;
    bool      editingLabel_ = false;

    // Ring
    std::vector<int> ringIds_;
    int64_t     ringStartMs_     = 0;
    bool        launchedByAlarm_ = false;
    std::string ringNote_;   // M2: "Couldn't play x — using tone"

    // Speak the time
    sc::SpeakSettings        speak_;
    std::vector<std::string> speakMissing_;

    // Browser (M2)
    bool        hasAccess_ = false;
    std::string browserRoot_, browserDir_, browserNote_;
    std::vector<sc::DirItem> browserItems_;
    bool        browserListed_ = false;   // the last listDir succeeded
    std::string browserSel_;              // absolute path of the tapped file
    bool        previewing_ = false;
    int64_t     previewStartMs_ = 0;
};
