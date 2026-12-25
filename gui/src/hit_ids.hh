#pragma once
// App-owned ids: hit targets, the timer and cross-thread events (CLAUDE.md rule 6).

namespace ids {

// app_shell has ONE timerfd and does not honour ids, so this is the only timer the
// app ever starts (ADR-012).
constexpr int kTickTimer = 1;

// Host::postAppEvent ids.
constexpr int kEvRingerFallback = 1;   // ring thread: the file failed, the tone took over

// Drag targets on the Edit screen and Main list.
constexpr int kDragNone   = 0;
constexpr int kDragList   = 1;
constexpr int kDragHour   = 2;
constexpr int kDragMinute = 3;

// Hit ids.
enum : int {
    kHitNone = 0,
    // Main
    kHitAdd = 100,
    kHitExactBanner,
    kHitSpeakRow,       // open the Speak settings
    kHitSpeakToggle,    // the row's switch
    // Edit
    kHitCancel = 200,
    kHitSave,
    kHitDelete,
    kHitHourUp,
    kHitHourDown,
    kHitMinuteUp,
    kHitMinuteDown,
    kHitLabel,
    kHitSound,
    // Ring
    kHitSnooze = 300,
    kHitDismiss,
    // Speak settings (ADR-022)
    kHitSpeakDone = 500,
    kHitSpeakEnable,
    kHitSpeakBattery,
    kHitSpeakStep = 520,   // + bound*4 + {0 hour+, 1 hour-, 2 min+, 3 min-}; bound 0 = From, 1 = To
    // Browser
    kHitUp = 400,
    kHitGrant,
    kHitBuiltIn,
    kHitSelect,
    kHitPreviewCancel,
    // Per-row ranges (index added)
    kHitDayBase    = 1000,   // + weekday 0..6
    kHitRowBase    = 2000,   // + alarm index
    kHitToggleBase = 3000,   // + alarm index
    kHitEntryBase  = 10000,  // + browser item index
};

}  // namespace ids
