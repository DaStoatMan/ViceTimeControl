// V.I.S.E. (letilav0/VISE). Scripts run in a fiber; drawing happens on another thread, which gets a copy of the menu.
// V.I.S.E.'s own interface can't keep a key from the game. The ViceHook.dll it brings for ViceHook's plugins can, so the
// menu's keys go through that one.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <cstddef>
#include <mutex>

#include "../third_party/vise/vise.h"
#include "App.h"
#include "Hosts.h"

namespace tc {
namespace {

const vise_host_api_v1* g_vise = nullptr;
App* g_app = nullptr;

vise_str_view_t view(const std::string& s) { return {s.data(), s.size()}; }

class ViseHost final : public Host {
public:
    const char* name() const override { return "V.I.S.E."; }
    void log(const std::string& line) override {
        const std::string s = "Time Control: " + line;
        g_vise->log(g_vise->ctx, VISE_LOG_INFO, view(s));
    }
    void toast(const std::string& line) override {
        const std::lock_guard<std::mutex> hold(lock_);
        toast_ = line;
        toastUntil_ = GetTickCount64() + 5000;
    }
    bool has(const Native& n) override {
        uint64_t id = 0;
        return g_vise->resolve_native_name(g_vise->ctx, view(std::string(n.space) + "::" + n.name), &id) == VISE_OK && id != 0;
    }
    uint64_t call(const Native& n, const uint64_t* args, int count) override {
        vise_native_ctx_v1 c{};
        c.size = sizeof c;
        c.arg_count = static_cast<uint32_t>(count);
        for (int i = 0; i < count; i++) c.args[i] = args[i];
        return g_vise->invoke_native(g_vise->ctx, n.id, &c) == VISE_OK && c.return_count > 0 ? c.returns[0] : 0;
    }
    void draw(const Drawing& d) override {
        const std::lock_guard<std::mutex> hold(lock_);
        drawing_ = d;
        drawnAt_ = GetTickCount64();
    }
    void keepFromGame(const std::vector<int>& keys) override {
        if (!block_) {
            const HMODULE bridge = GetModuleHandleW(L"ViceHook.dll");
            if (bridge) block_ = reinterpret_cast<void (*)(int)>(reinterpret_cast<void*>(GetProcAddress(bridge, "blockGameKey")));
            if (!saidBlock_) {
                saidBlock_ = true;
                note = (block_ ? "the game doesn't get the menu's keys while it is open, by V.I.S.E.'s ViceHook.dll"
                           : "V.I.S.E.'s ViceHook.dll isn't loaded, so the game gets the menu's keys as well");
            }
            if (!block_) return;
        }
        for (const int k : keys) block_(k);
    }

    void render(const vise_draw_api_v1* api) {
        Drawing d;
        {
            const std::lock_guard<std::mutex> hold(lock_);
            const uint64_t now = GetTickCount64();
            if (now - drawnAt_ < 1000) d = drawing_;  // a script that stopped leaves no menu behind
            if (now < toastUntil_) d.push_back({48, 1080 - 140, 0, 24, 0xF2F4F8FF, toast_, 0, false});
        }
        const float s = api->viewport_height / kScreenHeight;
        for (const Item& i : d) {
            const float r = (i.rgba >> 24) / 255.f, g = (i.rgba >> 16 & 255) / 255.f, b = (i.rgba >> 8 & 255) / 255.f,
                        a = (i.rgba & 255) / 255.f;
            if (i.text.empty()) {
                api->draw_rect(api->ctx, i.x * s, i.y * s, i.w * s, i.h * s, r, g, b, a, 0);
            } else if (api->size >= offsetof(vise_draw_api_v1, draw_text_px) + sizeof(api->draw_text_px)) {
                api->draw_text_px(api->ctx, i.x * s, i.y * s, view(i.text), i.h * s,
                                  i.bold ? VISE_TEXT_WEIGHT_SEMIBOLD : VISE_TEXT_WEIGHT_REGULAR, r, g, b, a, i.align);
            } else {
                float w = 0, h = 0;
                api->measure_text(api->ctx, view(i.text), 1, &w, &h);
                if (h > 0) api->draw_text(api->ctx, i.x * s, i.y * s, view(i.text), i.h * s / h, r, g, b, a, i.align);
            }
        }
    }

private:
    void (*block_)(int) = nullptr;
    bool saidBlock_ = false;
    std::mutex lock_;
    Drawing drawing_;
    uint64_t drawnAt_ = 0, toastUntil_ = 0;
    std::string toast_;
};

ViseHost g_host;

void VISE_CALL scriptMain(void*) {
    // The script ends when the host refuses to wait (it is stopping).
    do g_app->tick();
    while (g_vise->script_wait(g_vise->ctx, 0) == VISE_OK);
}
void VISE_CALL onHud(void*, const vise_draw_api_v1* draw) { g_host.render(draw); }
void VISE_CALL onKey(void*, uint32_t vk, int32_t down, uint32_t) { g_app->keys().report(static_cast<int>(vk), down != 0); }

}  // namespace

// There is no vise_plugin_shutdown: V.I.S.E. takes no native calls in it, so the clock's speed can't be put back there,
// and it removes the callbacks itself.
bool startOnVise(const vise_host_api_v1* host) {
    // Everything used is there from ABI 1.4 on. The table only grows, so its size says what it has.
    if (host->size < offsetof(vise_host_api_v1, unregister_key) + sizeof(host->unregister_key)) return false;
    if (g_app) return false;
    g_vise = host;
    g_app = new App(g_host, pluginFolder());
    vise_handle_t h{};
    return host->register_script(host->ctx, scriptMain, nullptr, &h) == VISE_OK
        && host->register_hud(host->ctx, onHud, nullptr, &h) == VISE_OK
        && host->register_key(host->ctx, onKey, nullptr, &h) == VISE_OK;
}

bool runsOnVise() { return g_app != nullptr; }

}  // namespace tc
