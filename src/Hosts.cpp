#include "Hosts.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <cstdio>

// Who loads this file differs. A script hook that loads it calls one of the entry points below. But LarpCity, LarpMoreBetter
// and other game ports have a mods loader of their own, which loads every .dll and .asi in the mods folder by name:
// TimeControl.asi before ViceHook.dll. ViceHook then finds it "already loaded" and calls none of its entry points (main.h,
// ViceHookOnLoad). So DllMain starts a thread that looks for ViceHook.dll and has the plugin start itself there, unless a
// script hook has started it by then. V.I.S.E.'s ViceHook.dll works the same for this.
//
// The entry points. ViceHook calls ViceHookOnLoad (since 0.9.1) and then also vise_plugin_init, as it can host V.I.S.E.
// plugins: by then the plugin runs already, and says so. V.I.S.E. itself calls only vise_plugin_init, ScriptHook VI only
// shvi_plugin_load.
#include "../third_party/shvi/shvi.h"
#include "../third_party/vise/vise.h"

namespace tc {

void* thisModule() {
    HMODULE m = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&thisModule), &m);
    return m;
}

namespace {
std::wstring folderOf(HMODULE m) {
    wchar_t path[1024];
    const DWORD n = GetModuleFileNameW(m, path, 1024);
    const std::wstring s(path, n);
    return s.substr(0, s.find_last_of(L"\\/") + 1);
}
}  // namespace

std::wstring pluginFolder() {
    std::wstring folder = folderOf(static_cast<HMODULE>(thisModule()));
    // V.I.S.E. runs a copy from plugins\.vise-hot, so that the file can be replaced while the game runs.
    const std::wstring hot = L".vise-hot\\";
    if (folder.size() > hot.size() && folder.compare(folder.size() - hot.size(), hot.size(), hot) == 0)
        folder.resize(folder.size() - hot.size());
    return folder;
}

float windowAspect() {
    static float aspect = 16.f / 9;
    const HWND w = GetForegroundWindow();
    DWORD process = 0;
    GetWindowThreadProcessId(w, &process);
    RECT r{};
    if (process == GetCurrentProcessId() && GetClientRect(w, &r) && r.right > 0 && r.bottom > 0)
        aspect = static_cast<float>(r.right) / static_cast<float>(r.bottom);
    return aspect;
}

namespace {
HANDLE g_hookCame = nullptr;  // set when a script hook calls: the thread below is no longer needed
HANDLE g_claim = nullptr;     // exists while this copy runs

std::wstring nameInThisGame(const wchar_t* what) {
    return L"Local\\TimeControl." + std::to_wstring(GetCurrentProcessId()) + L"." + what;
}
bool isThere(const wchar_t* what) {
    const HANDLE h = OpenEventW(SYNCHRONIZE, FALSE, nameInThisGame(what).c_str());
    if (h) CloseHandle(h);
    return h != nullptr;
}
void giveUpGame() {
    if (g_claim) CloseHandle(g_claim);
    g_claim = nullptr;
}

constexpr DWORD kFirstLookMs = 2000, kLookEveryMs = 500;
constexpr uint64_t kSayMs = 60000, kGiveUpMs = 600000;  // ViceHook too waits 10 minutes for the game

void say(const char* line) {
    FILE* f = _wfopen((pluginFolder() + L"TimeControl.log").c_str(), L"w");
    if (!f) return;
    fprintf(f, "%s\n", line);
    fclose(f);
}

DWORD WINAPI lookForHook(void* module) {
    const uint64_t from = GetTickCount64();
    bool seen = false, said = false;
    for (DWORD wait = kFirstLookMs; WaitForSingleObject(g_hookCame, wait) == WAIT_TIMEOUT; wait = kLookEveryMs) {
        const uint64_t passed = GetTickCount64() - from;
        if (GetModuleHandleW(L"ViceHook.dll")) {
            // The first time it may still be loading: its DllMain has to be done.
            if (seen && startOnViceHookByItself() != SelfStart::NoHookYet) break;
            seen = true;
        } else if (passed > kSayMs && !said) {
            said = true;
            if (!isThere(L"hook") && !isThere(L"self"))
                say("TimeControl.asi is loaded, but no script hook has started it and there is no ViceHook.dll in the game: is one installed?");
        }
        if (passed > kGiveUpMs) break;
    }
    FreeLibraryAndExitThread(static_cast<HMODULE>(module), 0);
}

void hookCame() {
    if (g_hookCame) SetEvent(g_hookCame);
}
}  // namespace

bool claimGame(bool byHook) {
    const HANDLE lock = CreateMutexW(nullptr, FALSE, nameInThisGame(L"lock").c_str());
    if (lock) WaitForSingleObject(lock, 2000);
    // A script hook that reloads the plugin may still have the copy from before: only one that started itself is in the way.
    const bool ours = !g_claim && !isThere(L"self") && (byHook || !isThere(L"hook"));
    if (ours) g_claim = CreateEventW(nullptr, TRUE, FALSE, nameInThisGame(byHook ? L"hook" : L"self").c_str());
    if (lock) {
        ReleaseMutex(lock);
        CloseHandle(lock);
    }
    return ours;
}

bool started() { return runsOnViceHook() || runsOnVise() || runsOnShvi(); }

}  // namespace tc

using tc::started;

extern "C" {

__declspec(dllexport) void ViceHookOnLoad() {
    tc::hookCame();
    if (started() || !tc::claimGame(true)) return;
    if (!tc::startOnViceHook()) tc::giveUpGame();
}

__declspec(dllexport) vise_status_t VISE_CALL vise_plugin_init(const vise_host_api_v1* host, vise_plugin_info_v1* info) {
    if (!host || !info || host->abi_major != VISE_ABI_MAJOR) return VISE_ERR_ABI_MISMATCH;
    info->size = sizeof(*info);
    info->abi_major = VISE_ABI_MAJOR;
    info->abi_minor = 4;  // the newest part it can't do without
    info->name = {tc::kName, sizeof(tc::kName) - 1};
    info->version = {tc::kVersion, sizeof(tc::kVersion) - 1};
    info->author = {"VicePlayMP", 10};
    tc::hookCame();
    if (started() || !tc::claimGame(true)) return VISE_OK;
    if (tc::startOnVise(host)) return VISE_OK;
    tc::giveUpGame();
    return VISE_ERR_NOT_SUPPORTED;
}

SHVI_PLUGIN_EXPORT int shvi_plugin_load(const shvi_api* api) {
    if (!api || api->abi_major != SHVI_ABI_MAJOR) return SHVI_E_ABI_MISMATCH;
    tc::hookCame();
    if (started() || !tc::claimGame(true)) return SHVI_OK;
    if (tc::startOnShvi(api)) return SHVI_OK;
    tc::giveUpGame();
    return SHVI_E_UNSUPPORTED;
}

SHVI_PLUGIN_EXPORT void shvi_plugin_unload(void) { tc::stopOnShvi(); }

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, void*) {
    if (reason == DLL_PROCESS_ATTACH) {
        // The thread holds the module, so that its code stays until it ends; it ends as soon as a script hook calls.
        HMODULE held = nullptr;
        tc::g_hookCame = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (tc::g_hookCame && GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(module), &held)) {
            if (const HANDLE t = CreateThread(nullptr, 0, tc::lookForHook, held, 0, nullptr)) CloseHandle(t);
            else FreeLibrary(held);
        }
    } else if (reason == DLL_PROCESS_DETACH) {
        tc::giveUpGame();
        if (tc::g_hookCame) CloseHandle(tc::g_hookCame);
    }
    return TRUE;
}

}  // extern "C"
