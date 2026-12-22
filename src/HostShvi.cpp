// ScriptHook VI, through its interface as V.I.S.E. describes it in shvi.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <map>

#include "../third_party/shvi/shvi.h"
#include "App.h"
#include "Hosts.h"

namespace tc {
namespace {

const shvi_api* g_shvi = nullptr;
App* g_app = nullptr;

class ShviHost final : public Host {
public:
    const char* name() const override { return "ScriptHook VI"; }
    void log(const std::string& line) override { g_shvi->log(("Time Control: " + line).c_str()); }
    void toast(const std::string& line) override {
        if (SHVI_API_HAS(g_shvi, notify) && g_shvi->notify) {
            g_shvi->notify(line.c_str(), 5000);
            return;
        }
        toast_ = line;
        toastUntil_ = GetTickCount64() + 5000;
    }
    bool has(const Native& n) override { return find(n) != 0; }
    uint64_t call(const Native& n, const uint64_t* args, int count) override {
        const uint64_t id = find(n);
        return id ? invoke(id, args, count) : 0;
    }
    void draw(const Drawing& d) override {
        for (const Item& i : d) item(i);
        if (GetTickCount64() < toastUntil_) item({48, 1080 - 140, 0, 24, 0xF2F4F8FF, toast_, 0, false});
    }
    void keepFromGame(const std::vector<int>& keys) override {
        // All menu keys, or the whole keyboard while a new key is chosen.
        if (keys.size() > 100 && SHVI_API_HAS(g_shvi, input_block) && g_shvi->input_block) g_shvi->input_block(SHVI_INPUT_BLOCK_KEYBOARD);
        else invoke(shvi_engine_hash("UI_DISABLE_MENU_CONTROLS"), nullptr, 0);
    }

private:
    // It knows natives by a hash of their name. The ones without an official name (they start with _) may be known by
    // their id only, or not at all: then has() says so and the plugin leaves the clock alone.
    uint64_t find(const Native& n) {
        const auto known = found_.find(n.id);
        if (known != found_.end()) return known->second;
        uint64_t id = 0;
        for (const uint64_t c : {shvi_engine_hash(n.name), n.id, shvi_engine_hash(n.name[0] == '_' ? n.name + 1 : n.name)}) {
            if (!g_shvi->native_exists(c)) continue;
            id = c;
            break;
        }
        return found_[n.id] = id;
    }
    static uint64_t invoke(uint64_t id, const uint64_t* args, int count) {
        g_shvi->native_init(id);
        for (int i = 0; i < count; i++) g_shvi->native_push64(args[i]);
        const uint64_t* r = g_shvi->native_call();
        return r ? *r : 0;
    }
    static void item(const Item& i) {
        const float w = kScreenHeight * windowAspect(), h = kScreenHeight;
        if (i.text.empty()) {
            const uint64_t a[] = {shvi_f2u(i.x / w), shvi_f2u(i.y / h), shvi_f2u(i.w / w), shvi_f2u(i.h / h), i.rgba};
            invoke(shvi_engine_hash("UI_DRAW_RECT"), a, 5);
        } else {
            constexpr float kLine = 0.06f;  // a line of scale 1, over the screen's height
            const uint64_t a[] = {shvi_p2u(i.text.c_str()), shvi_f2u(i.x / w), shvi_f2u(i.y / h), shvi_f2u(i.h / h / kLine),
                                  i.bold ? 1ull : 0ull, i.rgba, static_cast<uint64_t>(i.align)};
            invoke(shvi_engine_hash("UI_DRAW_TEXT"), a, 7);
        }
    }

    std::map<uint64_t, uint64_t> found_;
    std::string toast_;
    uint64_t toastUntil_ = 0;
};

ShviHost g_host;

void scriptMain(void*) {
    for (;;) {
        g_app->tick();
        g_shvi->script_wait(0);
    }
}
void onKey(uint32_t vk, int down, void*) {
    if (g_app) g_app->keys().report(static_cast<int>(vk), down != 0);
}

}  // namespace

bool startOnShvi(const shvi_api* api) {
    if (g_app) return false;
    if (!SHVI_API_HAS(api, native_exists) || !api->native_exists) {  // ABI 1.5
        if (SHVI_API_HAS(api, log) && api->log) api->log("Time Control: this ScriptHook VI is too old (ABI 1.5 or newer is needed)");
        return false;
    }
    g_shvi = api;
    g_app = new App(g_host, pluginFolder());
    return api->script_register(thisModule(), scriptMain, nullptr) == SHVI_OK && api->keyboard_register(onKey, nullptr) == SHVI_OK;
}

// No natives here: the clock's speed stays as it is until the game changes it.
void stopOnShvi() {
    if (g_app) g_shvi->module_unregister(thisModule());
}

bool runsOnShvi() { return g_app != nullptr; }

}  // namespace tc
