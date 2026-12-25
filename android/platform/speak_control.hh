#pragma once
// Speak-the-time controls the app (activity) side uses (ADR-022). Plain C++ header: no
// JNI types (CLAUDE.md rule 2).
#include <string>
#include <vector>

#include "clock/speak.hh"

// The folder the clips are read from: the user's choice, or the default
// /storage/emulated/0/simpleClock/voice (all-files access exists since M2, ADR-011).
std::string speakVoiceDir(const sc::SpeakSettings& s);

// Where the clips shipped inside the APK are unpacked: <stateDir>/voice_bundled (ADR-023).
// The service has no AssetManager, so the activity unpacks them and everyone else reads files.
std::string bundledVoiceDir(const std::string& stateDir);

// Copies assets/voice/* to bundledVoiceDir(stateDir) when missing or of a different size.
// Needs the activity (nativeApp = Host::nativeApp()); cheap when already unpacked.
void prepareBundledClips(void* nativeApp, const std::string& stateDir);

// Makes the OS match the settings: enabled -> arm the next quarter's alarm and start the
// keep-alive foreground service; disabled -> cancel the alarm and stop the service
// (unless an alarm is ringing, which owns it). nativeApp = Host::nativeApp().
void applySpeak(void* nativeApp, const sc::SpeakSettings& s);

// Opens the system dialog "Allow this app to ignore battery optimization".
void requestBatteryExemption(void* nativeApp);
