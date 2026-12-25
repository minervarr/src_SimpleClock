#include "clock/file_filter.hh"

#include <algorithm>
#include <cctype>

namespace sc {

namespace {
bool endsWithNoCase(std::string_view s, std::string_view suffix) {
    if (s.size() < suffix.size()) return false;
    for (size_t i = 0; i < suffix.size(); ++i) {
        const char a = (char)std::tolower((unsigned char)s[s.size() - suffix.size() + i]);
        if (a != suffix[i]) return false;
    }
    return true;
}

bool lessNoCase(const std::string& a, const std::string& b) {
    const size_t n = std::min(a.size(), b.size());
    for (size_t i = 0; i < n; ++i) {
        const int x = std::tolower((unsigned char)a[i]), y = std::tolower((unsigned char)b[i]);
        if (x != y) return x < y;
    }
    if (a.size() != b.size()) return a.size() < b.size();
    return a < b;   // stable tie-break for names differing only in case
}
}  // namespace

bool isAudioFile(std::string_view name) {
    // The extension must follow a non-empty stem.
    return (name.size() > 5 && endsWithNoCase(name, ".flac")) ||
           (name.size() > 4 && endsWithNoCase(name, ".mp3"));
}

std::vector<DirItem> filterAndSort(std::vector<DirItem> items) {
    std::vector<DirItem> dirs, files;
    for (auto& it : items) {
        if (it.name.empty() || it.name[0] == '.') continue;
        if (it.isDir) dirs.push_back(std::move(it));
        else if (isAudioFile(it.name)) files.push_back(std::move(it));
    }
    auto cmp = [](const DirItem& a, const DirItem& b) { return lessNoCase(a.name, b.name); };
    std::sort(dirs.begin(), dirs.end(), cmp);
    std::sort(files.begin(), files.end(), cmp);
    dirs.insert(dirs.end(), std::make_move_iterator(files.begin()),
                std::make_move_iterator(files.end()));
    return dirs;
}

std::string normalizePath(const std::string& path) {
    std::vector<std::string> parts;
    size_t i = 0;
    while (i < path.size()) {
        size_t j = path.find('/', i);
        if (j == std::string::npos) j = path.size();
        std::string seg = path.substr(i, j - i);
        if (seg == "..") {
            if (!parts.empty()) parts.pop_back();
        } else if (!seg.empty() && seg != ".") {
            parts.push_back(std::move(seg));
        }
        i = j + 1;
    }
    std::string out;
    for (const auto& p : parts) out += "/" + p;
    return out.empty() ? "/" : out;
}

bool isWithin(const std::string& path, const std::string& root) {
    const std::string p = normalizePath(path), r = normalizePath(root);
    if (r == "/") return true;
    return p == r || (p.size() > r.size() && p.compare(0, r.size(), r) == 0 && p[r.size()] == '/');
}

std::string parentWithin(std::string path, std::string root) {
    const std::string r = normalizePath(root);
    const std::string p = normalizePath(path);
    if (!isWithin(p, r) || p == r) return r;
    const size_t slash = p.find_last_of('/');
    std::string parent = slash == 0 ? "/" : p.substr(0, slash);
    return isWithin(parent, r) ? parent : r;
}

}  // namespace sc
