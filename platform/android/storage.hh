#pragma once
// (M2) Shared-storage access for the music browser (ADR-011). Plain C++ header:
// gui never sees android_app or JNI.
#include <string>
#include <vector>

#include "clock/file_filter.hh"   // sc::DirItem

namespace storage {

// arc::fs::setPlatformDirs({internalDataPath, ""}) and the all-files-access flag.
// Call once the host is ready; call refreshAccess() again after returning from
// Settings.
void init(void* nativeApp);
// Re-reads has_all_files_access() and hands it to arc::fs. Returns it.
bool refreshAccess(void* nativeApp);
// Opens the system "All files access" screen for this app.
void requestAccess(void* nativeApp);
// Environment.getExternalStorageDirectory(), e.g. /storage/emulated/0 ("" if unknown).
std::string externalRoot();
bool isDirectory(const std::string& path);
// The raw entries of a directory (names only, not filtered). False + `err` on failure.
bool listDir(const std::string& path, std::vector<sc::DirItem>& out, std::string& err);

}  // namespace storage
