// A ViceHook.dll with the functions TimeControl uses. Including ViceHook's own main.h, the compiler holds them to its types.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <main.h>

#include <algorithm>
#include <mutex>

#include "FakeGame.h"

namespace {
FakeGame* g = nullptr;
struct Script { void (*main)(); void* fiber; uint64_t wakeAt; };
std::vector<Script> g_scripts, g_pending;
std::mutex g_lock;  // scripts and key handlers may be registered from any thread
Script* g_current = nullptr;
void (*g_unload)() = nullptr;
std::vector<KeyboardHandler> g_keys;
void* g_back = nullptr;
bool g_inScript = false;
uint64_t g_id, g_result[4];
std::vector<uint64_t> g_args;
int g_blocked = 0;
}  // namespace

VH_API void scriptRegister(HMODULE, void (*main)()) {
    const std::lock_guard<std::mutex> hold(g_lock);
    g_pending.push_back({main, nullptr, 0});
}
VH_API void scriptWait(DWORD ms) {
    g_current->wakeAt = GetTickCount64() + ms;
    SwitchToFiber(g_back);
}
VH_API void nativeInit(uint64_t id) { g_id = id, g_args.clear(); }
VH_API void nativePush64(uint64_t cell) { g_args.push_back(cell); }
VH_API uint64_t* nativeCall() {
    if (!g_inScript) g->outOfPlace = true;
    g_result[0] = g->call(g_id, g_args);
    return g_result;
}
VH_API BOOL nativeExists(uint64_t id) { return FakeGame::names().count(id) != 0; }
VH_API void keyboardHandlerRegister(KeyboardHandler h) {
    const std::lock_guard<std::mutex> hold(g_lock);
    g_keys.push_back(h);
}
VH_API void keyboardHandlerUnregister(KeyboardHandler h) {
    const std::lock_guard<std::mutex> hold(g_lock);
    g_keys.erase(std::remove(g_keys.begin(), g_keys.end(), h), g_keys.end());
}
VH_API void blockGameKey(int) { g_blocked++; }
VH_API void drawRect(float x, float y, float w, float h, uint32_t) { if (x >= 0 && y >= 0 && x + w <= 1 && y + h <= 1) g->rects++; }
VH_API void drawText(const char* s, float, float, float, uint32_t, int) { g->texts.push_back(s); }
VH_API void showNotification(const char* s) { g->toasts.push_back(s); }
VH_API void logLine(const char* s) { g->logs.push_back(s); }
VH_API void unloadHandlerRegister(HMODULE, void (*h)()) { g_unload = h; }
VH_API int inputClaim(HMODULE, const char*, const int* keys, int count, const char*) { return count == 1 ? keys[0] : 0; }
VH_API void inputRelease(int) {}
VH_API int inputConflicts(int id, char* out, int cap) {
    if (id != VK_F10) return 0;
    strncpy_s(out, static_cast<size_t>(cap), "larp (its menu)", _TRUNCATE);
    return 1;
}

// For HostTests.
extern "C" {
__declspec(dllexport) void fakeStart(FakeGame* game) { g = game; }
__declspec(dllexport) void fakeFrame() {
    if (!g_back) g_back = ConvertThreadToFiber(nullptr);
    {
        const std::lock_guard<std::mutex> hold(g_lock);
        g_scripts.insert(g_scripts.end(), g_pending.begin(), g_pending.end());
        g_pending.clear();
    }
    g_blocked = 0;
    for (Script& s : g_scripts) {
        if (GetTickCount64() < s.wakeAt) continue;
        if (!s.fiber) s.fiber = CreateFiber(0, [](void*) { g_current->main(); }, nullptr);
        g_current = &s;
        g_inScript = true;
        SwitchToFiber(s.fiber);
        g_inScript = false;
    }
}
__declspec(dllexport) void fakeKey(int vk, int down) {
    std::vector<KeyboardHandler> to;
    {
        const std::lock_guard<std::mutex> hold(g_lock);
        to = g_keys;
    }
    for (const KeyboardHandler k : to) k(static_cast<DWORD>(vk), 1, 0, FALSE, FALSE, !down, !down);
}
__declspec(dllexport) int fakeBlocked() { return g_blocked; }
__declspec(dllexport) void fakeUnload() {
    g_inScript = true;
    if (g_unload) g_unload();
    g_inScript = false;
}
}
