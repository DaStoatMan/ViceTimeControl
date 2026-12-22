#include "Config.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "Keys.h"

namespace tc {

namespace {
// The same text as TimeControl.ini in this folder (a test compares them).
constexpr char kDefaultFile[] =
#include "DefaultIni.inc"
    ;

std::wstring wide(const std::string& s) { return std::wstring(s.begin(), s.end()); }  // ASCII only

std::string read(const std::wstring& path, const wchar_t* section, const wchar_t* key) {
    wchar_t b[128];
    const DWORD n = GetPrivateProfileStringW(section, key, L"", b, 128, path.c_str());
    std::string out;
    for (DWORD i = 0; i < n && b[i] != L';'; i++) out += b[i] < 128 ? static_cast<char>(b[i]) : '?';
    while (!out.empty() && (out.back() == ' ' || out.back() == '\t')) out.pop_back();
    return out;
}

bool write(const std::wstring& path, const wchar_t* section, const wchar_t* key, const std::string& value) {
    return WritePrivateProfileStringW(section, key, (L" " + wide(value)).c_str(), path.c_str()) != FALSE;
}
}  // namespace

Config loadConfig(const std::wstring& path, std::string& problems) {
    Config c;
    const auto bad = [&](const char* what, const std::string& value) {
        problems += std::string(problems.empty() ? "" : "; ") + what + " can't be '" + value + "'";
    };
    const auto key = [&](const wchar_t* section, const wchar_t* name, const char* what, int& vk) {
        const std::string v = read(path, section, name);
        if (v.empty()) return;
        if (const int k = keyFromName(v)) vk = k;
        else bad(what, v);
    };
    key(L"keys", L"up", "up", c.up);
    key(L"keys", L"down", "down", c.down);
    key(L"keys", L"left", "left", c.left);
    key(L"keys", L"right", "right", c.right);
    key(L"keys", L"select", "select", c.select);
    key(L"keys", L"back", "back", c.back);
    int menu = c.menuKey;
    key(L"keys", L"menu", "menu", menu);
    std::string why;
    if (mayOpenMenu(c, menu, why)) c.menuKey = menu;
    else bad("menu", keyName(menu));

    if (const std::string v = read(path, L"clock", L"seconds_per_minute"); !v.empty()) {
        char* end = nullptr;
        const double s = strtod(v.c_str(), &end);
        const double ms = s * 1000;
        if (*end == 0 && std::isfinite(s) && ms >= kFastestMs - 0.5 && ms <= kSlowestMs + 0.5) c.customMs = static_cast<int>(std::lround(ms));
        else bad("seconds_per_minute", v);
    }
    if (const std::string v = read(path, L"clock", L"speed"); v == "custom") c.speed = Speed::Custom;
    else if (v == "stopped") c.speed = Speed::Stopped;
    else if (!v.empty() && v != "game") bad("speed", v);
    const auto flag = [&](const wchar_t* name, const char* what, bool& on) {
        if (const std::string v = read(path, L"clock", name); v == "true" || v == "1") on = true;
        else if (!v.empty() && v != "false" && v != "0") bad(what, v);
    };
    flag(L"keep_time", "keep_time", c.keepTime);
    flag(L"match_pc_clock", "match_pc_clock", c.matchPc);
    return c;
}

bool saveConfig(const std::wstring& path, const Config& c) {
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) {
        FILE* f = _wfopen(path.c_str(), L"w");
        if (!f) return false;
        fputs(kDefaultFile, f);
        fclose(f);
    }
    char seconds[24];
    snprintf(seconds, sizeof seconds, "%.3f", c.customMs / 1000.0);
    bool ok = write(path, L"keys", L"menu", keyName(c.menuKey));
    ok &= write(path, L"clock", L"speed", c.speed == Speed::Custom ? "custom" : c.speed == Speed::Stopped ? "stopped" : "game");
    ok &= write(path, L"clock", L"seconds_per_minute", seconds);
    ok &= write(path, L"clock", L"keep_time", c.keepTime ? "true" : "false");
    ok &= write(path, L"clock", L"match_pc_clock", c.matchPc ? "true" : "false");
    return ok;
}

bool mayOpenMenu(const Config& c, int vk, std::string& why) {
    if (vk == c.up || vk == c.down || vk == c.left || vk == c.right || vk == c.select || vk == c.back
        || (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9)) {
        why = keyName(vk) + " is used inside the menu";
        return false;
    }
    const bool plain = vk > 7 && vk < 255 && vk != VK_ESCAPE && vk != VK_SHIFT && vk != VK_CONTROL && vk != VK_MENU
        && vk != VK_LWIN && vk != VK_RWIN && vk != VK_APPS && (vk < VK_LSHIFT || vk > VK_RMENU) && (vk < 0xC3 || vk > 0xDA);
    if (!plain) why = "That key can't open a menu";
    return plain;
}

}  // namespace tc
