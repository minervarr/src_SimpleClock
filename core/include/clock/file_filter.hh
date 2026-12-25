#pragma once
// (M2) Listing rules for the in-app music browser (ADR-011).
#include <string>
#include <string_view>
#include <vector>

namespace sc {

// .flac / .mp3, case-insensitive.
bool isAudioFile(std::string_view name);

struct DirItem {
    std::string name;
    bool        isDir = false;
};

// Directories first, then audio files, each sorted case-insensitively. Hidden
// entries (leading '.') and non-audio files are removed.
std::vector<DirItem> filterAndSort(std::vector<DirItem> items);

// The parent of `path`, never above `root`. Paths are normalised lexically ('.',
// '..', repeated and trailing '/'); a path outside root yields root.
std::string parentWithin(std::string path, std::string root);

// Lexical normalisation used by parentWithin (exposed for the browser).
std::string normalizePath(const std::string& path);
// True if `path` is `root` or below it (both normalised).
bool isWithin(const std::string& path, const std::string& root);

}  // namespace sc
