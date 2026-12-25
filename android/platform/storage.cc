#include "storage.hh"

#include <android_native_app_glue.h>
#include <sys/stat.h>

#include "activity_bridge.hh"      // activity::external_storage_root (app_shell)
#include "arc/fs/paths.hh"
#include "arc/fs/volume.hh"
#include "arc/fs/walk.hh"
#include "storage_permission.hh"   // has_all_files_access / request_all_files_access

namespace storage {

void init(void* nativeApp) {
    auto* app = static_cast<android_app*>(nativeApp);
    if (!app) return;
    const char* priv = app->activity->internalDataPath;
    // externalRoot "" = arc's own default. ensureLayout(All) is deliberately never
    // called: it would create folders in shared storage (FRAMEWORK.md).
    arc::fs::setPlatformDirs(arc::fs::PlatformDirs{priv ? priv : "", ""});
    refreshAccess(nativeApp);
}

bool refreshAccess(void* nativeApp) {
    auto* app = static_cast<android_app*>(nativeApp);
    const bool ok = app && has_all_files_access(app);
    arc::fs::setAllFilesAccess(ok);
    return ok;
}

void requestAccess(void* nativeApp) {
    if (auto* app = static_cast<android_app*>(nativeApp)) request_all_files_access(app);
}

std::string externalRoot() { return activity::external_storage_root(); }

bool isDirectory(const std::string& path) {
    struct stat st;
    return ::stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

bool listDir(const std::string& path, std::vector<sc::DirItem>& out, std::string& err) {
    out.clear();
    auto r = arc::fs::listDir(path);
    if (!r.ok()) {
        err = r.error().message;
        return false;
    }
    for (const arc::fs::Entry& e : r.value())
        out.push_back(sc::DirItem{arc::fs::filename(e.path), e.isDir});
    return true;
}

}  // namespace storage
