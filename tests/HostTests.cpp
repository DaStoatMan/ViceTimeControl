// Loads TimeControl.asi as each of the three script hooks does, opens its menu with keys and changes the clock.
// "port" is a game port (LarpCity, LarpMoreBetter) whose own mods loader loads the .asi before ViceHook does: nothing of the
// plugin is called. "twice" is that, and then ViceHook loads a copy of its own as well.
//   HostTests vicehook|vise|shvi|port|twice <TimeControl.asi> <the stand-in ViceHook.dll>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <fstream>
#include <functional>

#include "../third_party/shvi/shvi.h"
#include "../third_party/vise/vise.h"
#include "Check.h"
#include "FakeGame.h"

namespace {

FakeGame g_game;

struct Hook {
    std::function<void()> frame;
    std::function<void(int, int)> key;
    std::function<void()> unload = [] {};
    std::function<int()> blocked = [] { return 0; };
};

// A fiber for the plugin's script, as the hooks give it.
struct Fiber {
    void* back = ConvertThreadToFiber(nullptr);
    void* script = nullptr;
    std::function<void()> body;
    bool inside = false;
    void start(std::function<void()> f) {
        body = std::move(f);
        script = CreateFiber(0, [](void* self) {
            auto* me = static_cast<Fiber*>(self);
            me->body();
            for (;;) me->wait();
        }, this);
    }
    void run() {
        if (!script) return;
        inside = true;
        SwitchToFiber(script);
        inside = false;
    }
    void wait() { SwitchToFiber(back); }
};
Fiber* g_fiber = nullptr;

uint64_t native(uint64_t id, const std::vector<uint64_t>& a) {
    if (!g_fiber->inside) g_game.outOfPlace = true;
    return g_game.call(id, a);
}

// Has the plugin call FN where it imports the Windows function NAME.
bool patch(const char* name, void* fn, HMODULE module = nullptr) {
    auto* base = reinterpret_cast<uint8_t*>(module ? module : GetModuleHandleW(L"TimeControl.asi"));
    const auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
    auto* d = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
    bool patched = false;
    for (; d->Name; d++) {
        CHECK(_stricmp(reinterpret_cast<char*>(base + d->Name), "ViceHook.dll") != 0);  // it must load without
        auto* names = reinterpret_cast<IMAGE_THUNK_DATA*>(base + d->OriginalFirstThunk);
        auto* slots = reinterpret_cast<IMAGE_THUNK_DATA*>(base + d->FirstThunk);
        for (; names->u1.AddressOfData; names++, slots++) {
            if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) continue;
            if (strcmp(reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + names->u1.AddressOfData)->Name, name) != 0) continue;
            DWORD old;
            VirtualProtect(&slots->u1.Function, 8, PAGE_READWRITE, &old);
            slots->u1.Function = reinterpret_cast<ULONGLONG>(fn);
            patched = true;
        }
    }
    return patched;
}

// ---- ViceHook. The stand-in is never named ViceHook.dll on disk, so that nobody takes it for the real one.
HMODULE g_fakeViceHook;
HMODULE WINAPI moduleHandle(const wchar_t* name) {
    return name && _wcsicmp(name, L"ViceHook.dll") == 0 ? g_fakeViceHook : GetModuleHandleW(name);
}

Hook viceHook(const wchar_t* asi, const wchar_t* dll) {
    const HMODULE vh = g_fakeViceHook = LoadLibraryW(dll);
    CHECK(vh != nullptr);
    const auto fn = [](HMODULE m, const char* name) { return reinterpret_cast<void*>(GetProcAddress(m, name)); };
    reinterpret_cast<void (*)(FakeGame*)>(fn(vh, "fakeStart"))(&g_game);
    const HMODULE m = LoadLibraryW(asi);
    CHECK(m != nullptr);
    CHECK(patch("GetModuleHandleW", reinterpret_cast<void*>(&moduleHandle)));
    reinterpret_cast<void (*)()>(fn(m, "ViceHookOnLoad"))();
    // ViceHook then offers its V.I.S.E. host: the plugin mustn't start twice.
    vise_host_api_v1 host{};
    host.size = sizeof host;
    host.abi_major = VISE_ABI_MAJOR;
    vise_plugin_info_v1 info{};
    CHECK(reinterpret_cast<vise_status_t (*)(const vise_host_api_v1*, vise_plugin_info_v1*)>(fn(m, "vise_plugin_init"))(&host, &info) == VISE_OK);
    CHECK_EQ(std::string(info.name.data, info.name.len), "Time Control");
    return {reinterpret_cast<void (*)()>(fn(vh, "fakeFrame")), reinterpret_cast<void (*)(int, int)>(fn(vh, "fakeKey")),
            reinterpret_cast<void (*)()>(fn(vh, "fakeUnload")), reinterpret_cast<int (*)()>(fn(vh, "fakeBlocked"))};
}

// ---- ViceHook under a game port that loads the .asi files itself.
HMODULE g_secondCopy;
Hook port(const wchar_t* asi, const wchar_t* dll, const wchar_t* copy) {
    const auto fn = [](HMODULE m, const char* name) { return reinterpret_cast<void*>(GetProcAddress(m, name)); };
    CHECK(LoadLibraryW(asi) != nullptr);  // before ViceHook.dll, as T comes before V
    CHECK(patch("GetModuleHandleW", reinterpret_cast<void*>(&moduleHandle)));
    const HMODULE vh = g_fakeViceHook = LoadLibraryW(dll);
    CHECK(vh != nullptr);
    reinterpret_cast<void (*)(FakeGame*)>(fn(vh, "fakeStart"))(&g_game);
    if (copy) {
        g_secondCopy = LoadLibraryW(copy);
        CHECK(g_secondCopy != nullptr);
        CHECK(patch("GetModuleHandleW", reinterpret_cast<void*>(&moduleHandle), g_secondCopy));
        reinterpret_cast<void (*)()>(fn(g_secondCopy, "ViceHookOnLoad"))();
    }
    // Without a copy ViceHook logs "already loaded: not loaded again" and calls nothing.
    return {reinterpret_cast<void (*)()>(fn(vh, "fakeFrame")), reinterpret_cast<void (*)(int, int)>(fn(vh, "fakeKey")),
            [] {}, reinterpret_cast<int (*)()>(fn(vh, "fakeBlocked"))};
}

// ---- V.I.S.E.
vise_host_api_v1 g_vise;
vise_hud_fn g_hud;
vise_key_fn g_viseKey;

Hook vise(const wchar_t* asi, const wchar_t* dll) {
    const HMODULE m = LoadLibraryW(asi);
    CHECK(m != nullptr);
    // V.I.S.E. brings a ViceHook.dll of its own, which loads after the plugins here.
    static int (*allBlocked)();
    static int blockedBefore = 0, blockedNow = 0;
    CHECK(patch("GetModuleHandleW", reinterpret_cast<void*>(&moduleHandle)));
    auto& h = g_vise;
    h.size = sizeof h;
    h.abi_major = VISE_ABI_MAJOR;
    h.abi_minor = VISE_ABI_MINOR;
    h.log = [](void*, vise_log_level_t, vise_str_view_t s) { g_game.logs.emplace_back(s.data, s.len); };
    h.resolve_native_name = [](void*, vise_str_view_t name, uint64_t* id) -> vise_status_t {
        for (const auto& [i, n] : FakeGame::names())
            if (n == std::string(name.data, name.len)) return *id = i, VISE_OK;
        return VISE_ERR_NOT_FOUND;
    };
    h.invoke_native = [](void*, uint64_t id, vise_native_ctx_v1* c) -> vise_status_t {
        c->returns[0] = native(id, {c->args, c->args + c->arg_count});
        c->return_count = 1;
        return VISE_OK;
    };
    h.register_script = [](void*, vise_script_fn fn, void* user, vise_handle_t*) -> vise_status_t {
        g_fiber->start([=] { fn(user); });
        return VISE_OK;
    };
    h.script_wait = [](void*, double) -> vise_status_t { return g_fiber->wait(), VISE_OK; };
    h.register_hud = [](void*, vise_hud_fn fn, void*, vise_handle_t*) -> vise_status_t { return g_hud = fn, VISE_OK; };
    h.register_key = [](void*, vise_key_fn fn, void*, vise_handle_t*) -> vise_status_t { return g_viseKey = fn, VISE_OK; };
    vise_plugin_info_v1 info{};
    const auto init = reinterpret_cast<vise_status_t (*)(const vise_host_api_v1*, vise_plugin_info_v1*)>(
        reinterpret_cast<void*>(GetProcAddress(m, "vise_plugin_init")));
    CHECK(init(&h, &info) == VISE_OK && info.abi_major == VISE_ABI_MAJOR && info.size == sizeof info);
    g_fakeViceHook = LoadLibraryW(dll);
    CHECK(g_fakeViceHook != nullptr);
    allBlocked = reinterpret_cast<int (*)()>(reinterpret_cast<void*>(GetProcAddress(g_fakeViceHook, "fakeBlocked")));
    return {[] {
                blockedBefore = allBlocked();
                g_fiber->run();
                blockedNow = allBlocked() - blockedBefore;
                vise_draw_api_v1 d{};
                d.size = sizeof d;
                d.viewport_width = 2560;
                d.viewport_height = 1440;
                d.draw_rect = [](void*, float, float, float, float, float, float, float, float, float) { g_game.rects++; };
                d.draw_text_px = [](void*, float, float, vise_str_view_t s, float, int32_t, float, float, float, float, int32_t) {
                    g_game.texts.emplace_back(s.data, s.len);
                };
                g_hud(nullptr, &d);
            },
            [](int vk, int down) { g_viseKey(nullptr, static_cast<uint32_t>(vk), down, 0); }, [] {}, [] { return blockedNow; }};
}

// ---- ScriptHook VI, at ABI 1.7, as the original
shvi_api g_shvi;
shvi_keyboard_fn g_shviKey;
uint64_t g_id, g_result[4];
std::vector<uint64_t> g_args;
int g_controlsOff = 0;

uint64_t shviNative(uint64_t id) {
    for (const auto& [i, n] : FakeGame::names())
        if (shvi_engine_hash(n.c_str() + n.find("::") + 2) == id) return i;
    return 0;
}

Hook shvi(const wchar_t* asi) {
    const HMODULE m = LoadLibraryW(asi);
    CHECK(m != nullptr);
    auto& a = g_shvi;
    a.size = offsetof(shvi_api, input_block);
    a.abi_major = 1;
    a.abi_minor = 7;
    a.log = [](const char* s) { g_game.logs.push_back(s); };
    a.script_register = [](void* module, shvi_script_fn fn, void* user) {
        CHECK(module == GetModuleHandleW(L"TimeControl.asi"));
        g_fiber->start([=] { fn(user); });
        return SHVI_OK;
    };
    a.module_unregister = [](void*) { g_shviKey = nullptr; };
    a.script_wait = [](uint32_t) { g_fiber->wait(); };
    a.native_init = [](uint64_t id) { g_id = id, g_args.clear(); };
    a.native_push64 = [](uint64_t v) { g_args.push_back(v); };
    a.native_call = []() -> uint64_t* {
        if (g_id == shvi_engine_hash("UI_DRAW_RECT")) {
            CHECK(g_args.size() == 5 && shvi_u2f(g_args[0]) + shvi_u2f(g_args[2]) <= 1);
            g_game.rects++;
        } else if (g_id == shvi_engine_hash("UI_DRAW_TEXT")) {
            CHECK(g_args.size() == 7);
            g_game.texts.push_back(reinterpret_cast<const char*>(g_args[0]));
        } else if (g_id == shvi_engine_hash("UI_DISABLE_MENU_CONTROLS")) {
            g_controlsOff++;
        } else {
            g_result[0] = native(shviNative(g_id), g_args);
        }
        return g_result;
    };
    a.keyboard_register = [](shvi_keyboard_fn fn, void*) { return g_shviKey = fn, SHVI_OK; };
    a.native_exists = [](uint64_t id) { return shviNative(id) != 0 ? 1 : 0; };
    CHECK(reinterpret_cast<int (*)(const shvi_api*)>(reinterpret_cast<void*>(GetProcAddress(m, "shvi_plugin_load")))(&a) == SHVI_OK);
    return {[] { g_controlsOff = 0; g_fiber->run(); },
            [](int vk, int down) { if (g_shviKey) g_shviKey(static_cast<uint32_t>(vk), down, nullptr); }, [] {}, [] { return g_controlsOff; }};
}

bool has(const std::vector<std::string>& lines, const std::string& what) {
    return std::any_of(lines.begin(), lines.end(), [&](const std::string& s) { return s.find(what) != std::string::npos; });
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc != 4) return 2;
    const std::wstring hookName = argv[1];

    // Each run has its own folder, so that the ini and the log of one don't reach another.
    wchar_t self[MAX_PATH];
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    const std::wstring here(self);
    const std::wstring dir = here.substr(0, here.rfind(L'\\') + 1) + L"run-" + hookName + L"\\";
    CreateDirectoryW(dir.c_str(), nullptr);
    const std::wstring asi = dir + L"TimeControl.asi", dll = dir + L"FakeViceHook.dll", ini = dir + L"TimeControl.ini";
    DeleteFileW(ini.c_str());
    CHECK(CopyFileW(argv[2], asi.c_str(), FALSE) && CopyFileW(argv[3], dll.c_str(), FALSE));

    // Keys only count while a window of this process is in front, which a test can't promise. So the plugin is told that
    // one is: its GetForegroundWindow comes from here.
    const bool byPort = hookName == L"port" || hookName == L"twice", onViceHook = byPort || hookName == L"vicehook";
    const std::wstring copy = dir + L"copy.asi";
    if (hookName == L"twice") CHECK(CopyFileW(argv[2], copy.c_str(), FALSE));
    g_fiber = onViceHook ? nullptr : new Fiber;
    Hook hook = byPort ? port(asi.c_str(), dll.c_str(), hookName == L"twice" ? copy.c_str() : nullptr) : hookName == L"vicehook" ? viceHook(asi.c_str(), dll.c_str()) : hookName == L"vise" ? vise(asi.c_str(), dll.c_str()) : shvi(asi.c_str());

    static HWND window = CreateWindowW(L"STATIC", L"game", WS_OVERLAPPEDWINDOW, 0, 0, 1600, 900, nullptr, nullptr, nullptr, nullptr);
    CHECK(patch("GetForegroundWindow", reinterpret_cast<void*>(static_cast<HWND (*)()>([] { return window; }))));
    if (g_secondCopy) CHECK(patch("GetForegroundWindow", reinterpret_cast<void*>(static_cast<HWND (*)()>([] { return window; })), g_secondCopy));

    const auto run = [&](int ms) {
        for (int t = 0; t < ms; t += 10) {
            Sleep(10);
            if (!g_game.stopped) g_game.time = std::fmod(g_game.time + 10 * 60.0 / g_game.pace, 86400);
            g_game.texts.clear();
            g_game.rects = 0;
            hook.frame();
        }
    };
    const auto press = [&](int vk) {
        hook.key(vk, 1);
        run(20);
        hook.key(vk, 0);
        run(20);
    };

    if (byPort) run(9000);  // it first gives the script hook time to load a copy of its own
    CHECK(has(g_game.logs, "PgUp opens the menu"));
    CHECK(std::count_if(g_game.logs.begin(), g_game.logs.end(), [](const std::string& s) { return s.find("running on") != std::string::npos; }) == 1);
    CHECK(GetFileAttributesW(ini.c_str()) != INVALID_FILE_ATTRIBUTES);  // made beside the .asi
    run(1300);
    CHECK(g_game.pace == 2000 && g_game.texts.empty() && hook.blocked() == 0);

    press(VK_PRIOR);
    CHECK(has(g_game.texts, "Time Control") && has(g_game.texts, "Game's own") && g_game.rects > 2);
    CHECK(hook.blocked() > 0);  // the game doesn't get the menu's keys
    for (int i = 0; i < 5; i++) press(VK_RIGHT);
    CHECK(g_game.pace == 5000 && has(g_game.texts, "2 hour day") && has(g_game.texts, "12x real time"));
    for (int i = 0; i < 5; i++) press(VK_DOWN);
    press(VK_RIGHT);
    press(VK_RIGHT);
    press(VK_RETURN);
    CHECK(g_game.time >= 12 * 3600 && g_game.time < 12 * 3600 + 300);
    press(VK_UP);
    press(VK_UP);
    press(VK_UP);
    press(VK_UP);
    press(VK_UP);
    press(VK_LEFT);
    press(VK_LEFT);
    press(VK_LEFT);
    press(VK_LEFT);
    CHECK(g_game.stopped && has(g_game.texts, "The clock stands still"));
    press(VK_RIGHT);
    CHECK(!g_game.stopped && g_game.pace == 417);

    // The PC's clock
    press(VK_UP);
    press(VK_UP);
    press(VK_RETURN);
    SYSTEMTIME pc;
    GetLocalTime(&pc);
    const double off = std::abs(g_game.time - (pc.wHour * 3600 + pc.wMinute * 60 + pc.wSecond));
    CHECK(g_game.pace == 60000 && (off < 5 || off > 86395) && has(g_game.texts, "Real time"));
    press(VK_RETURN);
    CHECK(g_game.pace == 417);
    press(VK_DOWN);

    // Another key for the menu, kept in the file
    press(VK_RETURN);
    press(VK_F10);
    if (onViceHook) CHECK(has(g_game.texts, "Also used by larp (its menu)"));
    run(250);
    press(VK_PRIOR);
    CHECK(has(g_game.texts, "Time Control"));  // the old one does nothing
    press(VK_F10);
    CHECK(g_game.texts.empty());
    run(1000);
    std::ifstream f(ini);
    const std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    CHECK(text.find("F10") != std::string::npos && text.find("custom") != std::string::npos && text.find("0.417") != std::string::npos);
    f.close();

    std::ifstream logFile(dir + L"TimeControl.log");
    const std::string logged((std::istreambuf_iterator<char>(logFile)), std::istreambuf_iterator<char>());
    CHECK(logged.find("PgUp opens the menu") != std::string::npos);
    CHECK(hookName != L"vise" || logged.find("the game doesn't get the menu's keys") != std::string::npos);
    logFile.close();
    hook.unload();
    if (hookName == L"vicehook") CHECK(g_game.pace == 2000);  // the game's own speed is back
    if (hookName == L"vicehook") {  // and nothing keeps the file from being unloaded for a reload
        FreeLibrary(GetModuleHandleW(L"TimeControl.asi"));
        for (int i = 0; i < 100 && GetModuleHandleW(L"TimeControl.asi"); i++) Sleep(10);
        CHECK(GetModuleHandleW(L"TimeControl.asi") == nullptr);
    }
    CHECK(!g_game.outOfPlace && g_game.unknown == 0);
    for (const std::string& l : g_game.logs) printf("  log: %s\n", l.c_str());

    return finish(byPort ? "ViceHook, loaded by the port" : hookName == L"vicehook" ? "ViceHook" : hookName == L"vise" ? "V.I.S.E." : "ScriptHook VI");
}
