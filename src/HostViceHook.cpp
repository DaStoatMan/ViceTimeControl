// ViceHook. Its functions are looked up by name rather than imported, so that the same file loads without ViceHook. The
// types come from its own main.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <main.h>

#include <mutex>

#include "App.h"
#include "Hosts.h"

namespace tc {
namespace {

#define TC_IMPORT(name) decltype(&::name) name = nullptr;
struct Api {
    TC_IMPORT(scriptRegister)
    TC_IMPORT(scriptWait)
    TC_IMPORT(nativeInit)
    TC_IMPORT(nativePush64)
    TC_IMPORT(nativeCall)
    TC_IMPORT(nativeExists)
    TC_IMPORT(keyboardHandlerRegister)
    TC_IMPORT(keyboardHandlerUnregister)
    TC_IMPORT(blockGameKey)
    TC_IMPORT(drawRect)
    TC_IMPORT(drawText)
    TC_IMPORT(showNotification)
    TC_IMPORT(logLine)
    // Newer ones, done without when missing.
    TC_IMPORT(unloadHandlerRegister)
    TC_IMPORT(inputClaim)
    TC_IMPORT(inputRelease)
    TC_IMPORT(inputConflicts)
};
#undef TC_IMPORT

Api vh;

class ViceHookHost final : public Host {
public:
    const char* name() const override { return "ViceHook"; }
    void log(const std::string& line) override { vh.logLine(("Time Control: " + line).c_str()); }
    void toast(const std::string& line) override { vh.showNotification(line.c_str()); }
    bool has(const Native& n) override { return vh.nativeExists(n.id) != FALSE; }
    uint64_t call(const Native& n, const uint64_t* args, int count) override {
        vh.nativeInit(n.id);
        for (int i = 0; i < count; i++) vh.nativePush64(args[i]);
        const uint64_t* r = vh.nativeCall();
        return r ? *r : 0;
    }
    void draw(const Drawing& d) override {
        const float w = kScreenHeight * windowAspect(), h = kScreenHeight;
        for (const Item& i : d) {
            if (i.text.empty()) vh.drawRect(i.x / w, i.y / h, i.w / w, i.h / h, i.rgba);
            else vh.drawText(i.text.c_str(), i.x / w, i.y / h, i.h / h, i.rgba, i.align);
        }
    }
    void keepFromGame(const std::vector<int>& keys) override {
        for (const int k : keys) vh.blockGameKey(k);
    }
    std::string claimKey(int vk) override {
        if (!vh.inputClaim || !vh.inputRelease || !vh.inputConflicts) return {};
        if (claim_ > 0) vh.inputRelease(claim_);
        claim_ = vh.inputClaim(static_cast<HMODULE>(thisModule()), kName, &vk, 1, "its menu");
        char who[256] = "";
        return claim_ > 0 && vh.inputConflicts(claim_, who, sizeof who) > 0 ? std::string(who) : std::string();
    }

private:
    int claim_ = 0;
};

ViceHookHost g_host;
App* g_app = nullptr;

void onKey(DWORD key, WORD, BYTE, BOOL, BOOL, BOOL, BOOL isUp) {
    if (g_app) g_app->keys().report(static_cast<int>(key), !isUp);
}

void scriptMain() {
    for (;;) {
        g_app->tick();
        vh.scriptWait(0);
    }
}

// Before a reload: natives still work here.
void onUnload() {
    vh.keyboardHandlerUnregister(onKey);
    g_app->release();
}

}  // namespace

namespace {

// Looks its functions up, once: the plugin's own thread and ViceHook's may both ask.
bool lookUp(HMODULE dll) {
    static std::mutex lock;
    static bool done = false;
    const std::lock_guard<std::mutex> hold(lock);
    if (done) return true;
    bool all = true;
    const auto get = [&](auto& fn, const char* name, bool needed = true) {
        fn = reinterpret_cast<std::remove_reference_t<decltype(fn)>>(reinterpret_cast<void*>(GetProcAddress(dll, name)));
        all &= fn || !needed;
    };
    get(vh.scriptRegister, "scriptRegister");
    get(vh.scriptWait, "scriptWait");
    get(vh.nativeInit, "nativeInit");
    get(vh.nativePush64, "nativePush64");
    get(vh.nativeCall, "nativeCall");
    get(vh.nativeExists, "nativeExists");
    get(vh.keyboardHandlerRegister, "keyboardHandlerRegister");
    get(vh.keyboardHandlerUnregister, "keyboardHandlerUnregister");
    get(vh.blockGameKey, "blockGameKey");
    get(vh.drawRect, "drawRect");
    get(vh.drawText, "drawText");
    get(vh.showNotification, "showNotification");
    get(vh.logLine, "logLine");
    get(vh.unloadHandlerRegister, "unloadHandlerRegister", false);
    get(vh.inputClaim, "inputClaim", false);
    get(vh.inputRelease, "inputRelease", false);
    get(vh.inputConflicts, "inputConflicts", false);
    if (!all) {
        if (vh.logLine) vh.logLine("Time Control: this ViceHook is too old (0.9.1 or newer is needed)");
        return false;
    }
    return done = true;
}

// Started by nobody else after this long in the game's frames. A script hook that loads the file calls it right away, but
// ViceHook's scripts may run before it has gone through its mods folder.
constexpr DWORD kGiveWayMs = 5000;

void selfMain() {
    vh.scriptWait(kGiveWayMs);
    if (!claimGame(false))
        for (;;) vh.scriptWait(60000);  // another copy runs; a script never ends
    // This file is in its own folder: nobody made a copy.
    g_app = new App(g_host, pluginFolder());
    g_host.note = "started by itself: the game port loaded TimeControl.asi, not the script hook";
    vh.keyboardHandlerRegister(onKey);
    scriptMain();
}

}  // namespace

bool startOnViceHook() {
    const HMODULE dll = GetModuleHandleW(L"ViceHook.dll");
    if (g_app || !dll || !lookUp(dll)) return false;
    // ViceHook may run a copy of the file from elsewhere; the ini is in the mods folder, where ViceHook.dll is.
    wchar_t path[1024];
    const std::wstring at(path, GetModuleFileNameW(dll, path, 1024));
    g_app = new App(g_host, at.substr(0, at.find_last_of(L"\\/") + 1));
    vh.keyboardHandlerRegister(onKey);
    if (vh.unloadHandlerRegister) vh.unloadHandlerRegister(static_cast<HMODULE>(thisModule()), onUnload);
    vh.scriptRegister(static_cast<HMODULE>(thisModule()), scriptMain);
    return true;
}

// ViceHook doesn't unload a file it didn't load, so there is nothing to do before a reload.
SelfStart startOnViceHookByItself() {
    const HMODULE dll = GetModuleHandleW(L"ViceHook.dll");
    if (!dll) return SelfStart::NoHookYet;
    if (!lookUp(dll)) return SelfStart::TooOld;
    vh.scriptRegister(static_cast<HMODULE>(thisModule()), selfMain);
    return SelfStart::Registered;
}

bool runsOnViceHook() { return g_app != nullptr; }

}  // namespace tc
