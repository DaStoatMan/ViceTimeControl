#include "Keys.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>

namespace tc {

namespace {
struct Named { const char* name; int vk; };
constexpr Named kNamed[] = {
    {"Up", VK_UP}, {"Down", VK_DOWN}, {"Left", VK_LEFT}, {"Right", VK_RIGHT}, {"Enter", VK_RETURN},
    {"Backspace", VK_BACK}, {"Escape", VK_ESCAPE}, {"Space", VK_SPACE}, {"Tab", VK_TAB}, {"Insert", VK_INSERT},
    {"Delete", VK_DELETE}, {"Home", VK_HOME}, {"End", VK_END}, {"PgUp", VK_PRIOR}, {"PgDn", VK_NEXT},
    {"Pause", VK_PAUSE}, {"Scroll Lock", VK_SCROLL}, {"Caps Lock", VK_CAPITAL}, {"Num Lock", VK_NUMLOCK},
    {"Num *", VK_MULTIPLY}, {"Num +", VK_ADD}, {"Num -", VK_SUBTRACT}, {"Num .", VK_DECIMAL}, {"Num /", VK_DIVIDE},
};
// Other names people write in the ini.
constexpr Named kAlso[] = {
    {"Page Up", VK_PRIOR}, {"Page Down", VK_NEXT}, {"PgDown", VK_NEXT}, {"Ins", VK_INSERT}, {"Del", VK_DELETE},
    {"Return", VK_RETURN}, {"Esc", VK_ESCAPE}, {"Back", VK_BACK}, {"Spacebar", VK_SPACE}, {"CapsLock", VK_CAPITAL},
};
constexpr uint64_t kFirstRepeatMs = 400, kRepeatMs = 80;
}  // namespace

std::string keyName(int vk) {
    for (const Named& n : kNamed)
        if (n.vk == vk) return n.name;
    char b[16];
    if (vk >= VK_F1 && vk <= VK_F24) snprintf(b, sizeof b, "F%d", vk - VK_F1 + 1);
    else if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) snprintf(b, sizeof b, "Num %d", vk - VK_NUMPAD0);
    else if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) snprintf(b, sizeof b, "%c", vk);
    else snprintf(b, sizeof b, "0x%02X", vk);
    return b;
}

int keyFromName(const std::string& text) {
    const auto plain = [](const std::string& s) {
        std::string out;
        for (const unsigned char c : s)
            if (!std::isspace(c)) out += static_cast<char>(std::tolower(c));
        return out;
    };
    const std::string want = plain(text);
    if (want.empty()) return 0;
    for (int vk = 1; vk < 255; vk++)
        if (plain(keyName(vk)) == want) return vk;
    for (const Named& n : kAlso)
        if (plain(n.name) == want) return n.vk;
    if (want.rfind("0x", 0) == 0) {
        char* end = nullptr;
        const long v = strtol(want.c_str() + 2, &end, 16);
        if (*end == 0 && v > 0 && v < 255) return static_cast<int>(v);
    }
    return 0;
}

void Keys::report(int vk, bool down) {
    if (vk <= 0 || vk > 255) return;
    const std::lock_guard<std::mutex> hold(lock_);
    if (changes_.size() < 256) changes_.push_back({vk, down});
}

std::vector<Press> Keys::take(uint64_t now, bool inFront, const std::vector<int>& repeating) {
    std::vector<Change> changes;
    {
        const std::lock_guard<std::mutex> hold(lock_);
        changes.swap(changes_);
    }
    std::vector<Press> out;
    if (!inFront) {
        down_.fill(false);
        held_ = 0;
        return out;
    }
    for (const Change& c : changes) {
        const bool was = down_[static_cast<size_t>(c.vk)];
        down_[static_cast<size_t>(c.vk)] = c.down;
        if (c.down && !was) {  // Windows' own repeats are more downs: not presses
            out.push_back({c.vk, 0});
            const bool repeats = std::find(repeating.begin(), repeating.end(), c.vk) != repeating.end();
            held_ = repeats ? c.vk : 0;
            repeats_ = 0;
            nextRepeat_ = now + kFirstRepeatMs;
        } else if (!c.down && c.vk == held_) {
            held_ = 0;
        }
    }
    if (held_ != 0 && now >= nextRepeat_) {
        out.push_back({held_, ++repeats_});
        nextRepeat_ = now + kRepeatMs;
    }
    return out;
}

bool Keys::anyDown(const std::vector<int>& keys) const {
    return std::any_of(keys.begin(), keys.end(), [&](int vk) { return vk > 0 && vk < 256 && down_[static_cast<size_t>(vk)]; });
}

}  // namespace tc
