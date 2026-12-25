#include "back_key.hh"

#include <android/input.h>
#include <android_native_app_glue.h>

namespace {
// One activity, one glue thread: file-static state is enough, and the glue's own
// userData slot already belongs to AndroidHost.
int32_t (*g_prev)(android_app*, AInputEvent*) = nullptr;
std::function<bool()> g_wants;
std::function<void()> g_onBack;
bool g_consuming = false;   // this Back press was claimed on key-down

int32_t onInput(android_app* app, AInputEvent* ev) {
    if (AInputEvent_getType(ev) == AINPUT_EVENT_TYPE_KEY &&
        AKeyEvent_getKeyCode(ev) == AKEYCODE_BACK) {
        const int32_t action = AKeyEvent_getAction(ev);
        if (action == AKEY_EVENT_ACTION_DOWN) {
            if (AKeyEvent_getRepeatCount(ev) == 0) g_consuming = g_wants && g_wants();
            return g_consuming ? 1 : 0;
        }
        if (action == AKEY_EVENT_ACTION_UP) {
            const bool mine = g_consuming;
            g_consuming = false;
            if (mine && g_onBack) g_onBack();
            return mine ? 1 : 0;
        }
    }
    return g_prev ? g_prev(app, ev) : 0;
}
}  // namespace

void installBackKeyHandler(void* nativeApp, std::function<bool()> wantsBack,
                           std::function<void()> onBack) {
    auto* app = static_cast<android_app*>(nativeApp);
    if (!app) return;
    g_wants = std::move(wantsBack);
    g_onBack = std::move(onBack);
    if (app->onInputEvent != onInput) {
        g_prev = app->onInputEvent;
        app->onInputEvent = onInput;
    }
}
