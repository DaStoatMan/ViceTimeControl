#include "Hosts.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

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

bool started() { return runsOnViceHook() || runsOnVise() || runsOnShvi(); }

}  // namespace tc

using tc::started;

extern "C" {

__declspec(dllexport) void ViceHookOnLoad() { tc::startOnViceHook(); }

__declspec(dllexport) vise_status_t VISE_CALL vise_plugin_init(const vise_host_api_v1* host, vise_plugin_info_v1* info) {
    if (!host || !info || host->abi_major != VISE_ABI_MAJOR) return VISE_ERR_ABI_MISMATCH;
    info->size = sizeof(*info);
    info->abi_major = VISE_ABI_MAJOR;
    info->abi_minor = 4;  // the newest part it can't do without
    info->name = {tc::kName, sizeof(tc::kName) - 1};
    info->version = {tc::kVersion, sizeof(tc::kVersion) - 1};
    info->author = {"VicePlayMP", 10};
    if (started()) return VISE_OK;
    return tc::startOnVise(host) ? VISE_OK : VISE_ERR_NOT_SUPPORTED;
}

SHVI_PLUGIN_EXPORT int shvi_plugin_load(const shvi_api* api) {
    if (!api || api->abi_major != SHVI_ABI_MAJOR) return SHVI_E_ABI_MISMATCH;
    if (started()) return SHVI_OK;
    return tc::startOnShvi(api) ? SHVI_OK : SHVI_E_UNSUPPORTED;
}

SHVI_PLUGIN_EXPORT void shvi_plugin_unload(void) { tc::stopOnShvi(); }

}  // extern "C"
