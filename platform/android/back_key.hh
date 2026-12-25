#pragma once
// Routes the Back key to the app. app_shell's AndroidHost handles only motion
// events and never calls AppView::onNavBack on Android, so an unhandled Back would
// let NativeActivity finish/background the activity even on the Ring screen.
// Workaround in app code (CLAUDE.md rule 5; Backlog: upstream to app_shell).
// Plain C++ header.
#include <functional>

// Wraps android_app::onInputEvent (installed by AndroidHost's constructor).
// `wantsBack()` is asked on key-down: true consumes the whole press and calls
// `onBack()` on key-up; false leaves Back to the OS default.
void installBackKeyHandler(void* nativeApp, std::function<bool()> wantsBack,
                           std::function<void()> onBack);
