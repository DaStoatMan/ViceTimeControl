#include "Menu.h"

#include <algorithm>
#include <cmath>

namespace tc {

namespace {
struct Preset { const char* name; Speed speed; int ms; };
constexpr Preset kPresets[] = {
    {"Game's own", Speed::Game, 0},
    {"Stopped", Speed::Stopped, 0},
    {"10 minute day", Speed::Custom, msPerMinuteOf(10)},
    {"24 minute day", Speed::Custom, msPerMinuteOf(24)},
    {"48 minute day", Speed::Custom, msPerMinuteOf(48)},
    {"2 hour day (VicePlayMP's)", Speed::Custom, msPerMinuteOf(120)},
    {"4 hour day", Speed::Custom, msPerMinuteOf(240)},
    {"12 hour day", Speed::Custom, msPerMinuteOf(720)},
    {"Real time", Speed::Custom, msPerMinuteOf(1440)},
};
constexpr int kPresetCount = static_cast<int>(sizeof(kPresets) / sizeof(*kPresets));

struct Time { const char* name; int second; };
constexpr Time kTimes[] = {
    {"Early morning", 6 * 3600}, {"Morning", 9 * 3600}, {"Noon", 12 * 3600}, {"Afternoon", 15 * 3600},
    {"Evening", 18 * 3600}, {"Night", 22 * 3600}, {"Midnight", 0},
};
constexpr int kTimeCount = static_cast<int>(sizeof(kTimes) / sizeof(*kTimes));

constexpr const char* kLabels[] = {"Speed", "Seconds per game minute", "Hour", "Minute", "Set the clock to", "Jump to",
                                   "Keep my time", "Match my PC's clock", "Menu key"};

int wrap(int v, int n) { return ((v % n) + n) % n; }

int presetNow(const Clock& c) {
    for (int i = 0; i < kPresetCount; i++)
        if (kPresets[i].speed == c.speed() && (c.speed() != Speed::Custom || kPresets[i].ms == c.customMs())) return i;
    return -1;
}

// A step that suits the number: fine for a fast clock, coarse for a slow one. The result is a multiple of it.
int stepped(int ms, int direction, int repeat) {
    const int from = direction > 0 ? ms : ms - 1;
    int step = from < 2000 ? 50 : from < 20000 ? 100 : from < 120000 ? 1000 : from < 600000 ? 10000 : 60000;
    if (repeat > 20) step *= 5;
    const int next = direction > 0 ? (ms / step + 1) * step : ((ms + step - 1) / step - 1) * step;
    return std::clamp(next, kFastestMs, kSlowestMs);
}

constexpr uint32_t kBack = 0x10131AE6, kHead = 0x1B2230F2, kBar = 0x2F6FEDFF, kText = 0xF2F4F8FF, kDim = 0x8D95A5FF,
                   kSoft = 0xC3CAD6FF, kWarnBack = 0x5A3A0CF2, kWarn = 0xFFD98AFF;
}  // namespace

void Menu::show(uint64_t now) {
    open_ = true;
    choosing_ = false;
    edited_ = -1;
    keyError_.clear();
    clock_.look(now);
}

void Menu::hide() { open_ = choosing_ = false; }

std::vector<int> Menu::keys() const {
    // The number pad's digits, and its Enter (the same key code as the other).
    return {config_.up, config_.down, config_.left, config_.right, config_.select, config_.back, 0x68, 0x62, 0x64, 0x66, 0x65, 0x60,
            config_.menuKey};
}

std::vector<int> Menu::repeating() const {
    if (choosing_) return {};
    return {config_.up, config_.down, config_.left, config_.right, 0x68, 0x62, 0x64, 0x66};
}

bool Menu::locked(int row) const {
    if (row == kKey) return false;
    return clock_.owner() == Owner::Server || (clock_.matchPc() && row != kMatch);
}

int Menu::shownSecond() const { return edited_ >= 0 ? edited_ : clock_.second() / 60 * 60; }

bool Menu::press(const Press& p) {
    if (choosing_) {
        if (p.repeat) return false;
        if (p.vk == 0x1B) {  // Escape
            choosing_ = false;
            keyError_.clear();
            return false;
        }
        std::string why;
        if (!mayOpenMenu(config_, p.vk, why)) {
            keyError_ = why;
            return false;
        }
        choosing_ = false;
        keyError_.clear();
        config_.menuKey = p.vk;
        return true;
    }
    const auto is = [&](int key, int pad) { return p.vk == key || p.vk == pad; };
    if (is(config_.up, 0x68) || is(config_.down, 0x62)) {
        row_ = wrap(row_ + (is(config_.up, 0x68) ? -1 : 1), kRows);
        return false;
    }
    if (is(config_.back, 0x60)) {
        if (!p.repeat) hide();
        return false;
    }
    if (locked(row_)) return false;
    if (is(config_.left, 0x64)) return change(-1, p.repeat);
    if (is(config_.right, 0x66)) return change(1, p.repeat);
    if (is(config_.select, 0x65) && !p.repeat) return select();
    return false;
}

bool Menu::change(int direction, int repeat) {
    switch (row_) {
        case kSpeed: {
            int i = presetNow(clock_);
            if (i < 0) {  // between two: on to the next slower or faster one
                i = 2;
                while (i < kPresetCount && kPresets[i].ms < clock_.customMs()) i++;
                if (direction < 0) i--;
                i = std::clamp(i, 2, kPresetCount - 1);
            } else {
                i = wrap(i + direction, kPresetCount);
            }
            clock_.setSpeed(kPresets[i].speed, kPresets[i].ms);
            break;
        }
        case kSeconds: {
            // From the speed that is on now, so that the first step doesn't jump.
            const int from = clock_.speed() == Speed::Custom ? clock_.customMs()
                : clock_.speed() == Speed::Game && clock_.msPerMinute() > 0 ? clock_.msPerMinute() : clock_.customMs();
            clock_.setSpeed(Speed::Custom, stepped(from, direction, repeat));
            break;
        }
        case kHour:
            edited_ = wrap(shownSecond() + direction * 3600, kDaySeconds);
            return false;
        case kMinute: {
            const int s = shownSecond();  // stays within the hour
            const int step = repeat > 10 ? 5 : 1;
            int minute = s / 60 % 60;
            minute = step == 1 ? minute + direction : direction > 0 ? (minute / 5 + 1) * 5 : ((minute + 4) / 5 - 1) * 5;
            edited_ = s / 3600 * 3600 + wrap(minute, 60) * 60;
            return false;
        }
        case kJump:
            jump_ = wrap(jump_ + direction, kTimeCount);
            return false;
        case kKeep:
        case kMatch:
            if (repeat) return false;
            return select();
        default:
            return false;
    }
    config_.speed = clock_.speed();
    config_.customMs = clock_.customMs();
    return true;
}

bool Menu::select() {
    switch (row_) {
        case kHour:
        case kMinute:
        case kSet:
            clock_.jumpTo(shownSecond());
            edited_ = -1;
            return false;
        case kJump:
            clock_.jumpTo(kTimes[jump_].second);
            edited_ = -1;
            return false;
        case kKeep:
            clock_.setKeep(!clock_.keep());
            config_.keepTime = clock_.keep();
            return true;
        case kMatch:
            clock_.setMatchPc(!clock_.matchPc());
            config_.matchPc = clock_.matchPc();
            edited_ = -1;
            return true;
        case kKey:
            choosing_ = true;
            keyError_.clear();
            return false;
        default:
            return false;
    }
}

std::string Menu::value(int row) const {
    switch (row) {
        case kSpeed: {
            if (clock_.matchPc()) return "Real time";
            const int i = presetNow(clock_);
            return i < 0 ? dayText(clock_.customMs()) + " day" : kPresets[i].name;
        }
        case kSeconds:
            if (clock_.matchPc()) return secondsText(60000);
            return clock_.speed() == Speed::Stopped ? "-" : secondsText(clock_.speed() == Speed::Custom ? clock_.customMs() : clock_.msPerMinute());
        case kHour: return clockText(shownSecond()).substr(0, 2);
        case kMinute: return clockText(shownSecond()).substr(3);
        case kSet: return clockText(shownSecond());
        case kJump: return std::string(kTimes[jump_].name) + ", " + clockText(kTimes[jump_].second);
        case kKeep: return clock_.keep() ? "On" : "Off";
        case kMatch: return clock_.matchPc() ? "On" : "Off";
        case kKey: return choosing_ ? "Press a key" : keyName(config_.menuKey);
        default: return {};
    }
}

std::string Menu::help() const {
    if (choosing_) return keyError_.empty() ? "Press the new key. Escape keeps the old one." : keyError_ + ". Press another.";
    switch (row_) {
        case kSpeed: return "How fast the clock runs.";
        case kSeconds: return "Real seconds a minute of the game takes. Hold for bigger steps.";
        case kHour:
        case kMinute:
        case kSet: return "Pick a time, then press " + keyName(config_.select) + " to set it.";
        case kJump: return "Press " + keyName(config_.select) + " to jump there.";
        case kKeep: return "Goes back to your time after a bed or a mission moves it.";
        case kMatch: return clock_.matchPc() ? "Off: your own speed comes back, and the time runs on from here."
                                             : "The game shows the same time as your PC, in real time.";
        case kKey: return keyNote_.empty() ? "Press " + keyName(config_.select) + " to choose another key." : keyNote_;
        default: return {};
    }
}

Drawing Menu::draw() const {
    Drawing d;
    if (!open_) return d;
    constexpr float x = 48, w = 520, pad = 18, rowH = 40, headH = 118, helpH = 44;
    float y = 48;
    const auto rect = [&](float rx, float ry, float rw, float rh, uint32_t c) { d.push_back({rx, ry, rw, rh, c, {}, 0, false}); };
    const auto text = [&](float tx, float ty, float size, uint32_t c, const std::string& s, int align, bool bold = false) {
        d.push_back({tx, ty, 0, size, c, s, align, bold});
    };

    const bool foreign = clock_.owner() != Owner::Us;
    const float noteH = foreign ? 40.f : 0.f;
    rect(x, y, w, headH, kHead);
    rect(x, y + headH, w, noteH + static_cast<float>(kRows) * rowH + helpH, kBack);
    text(x + pad, y + 14, 22, kSoft, "Time Control", 0, true);
    text(x + pad, y + 42, 56, kText, clockText(clock_.second()), 0, true);
    if (clock_.paused()) {
        text(x + w - pad, y + 58, 20, kSoft, "The clock stands still", 2);
    } else {
        text(x + w - pad, y + 48, 20, kSoft, rateText(clock_.msPerMinute()), 2);
        text(x + w - pad, y + 74, 20, kSoft, "A day takes " + dayText(clock_.msPerMinute()), 2);
    }
    y += headH;
    if (foreign) {
        rect(x, y, w, noteH, kWarnBack);
        text(x + pad, y + 10, 19, kWarn,
             clock_.checking() ? "Checking whether a server sets the time..."
             : clock_.owner() == Owner::Server ? "The server sets the time while you are connected."
                                               : "Something else keeps changing the clock back.", 0);
        y += noteH;
    }
    for (int i = 0; i < kRows; i++, y += rowH) {
        const bool here = i == row_;
        if (here) rect(x, y, w, rowH, locked(i) ? 0x3A4252FF : kBar);
        const uint32_t c = locked(i) ? kDim : kText;
        text(x + pad, y + 9, 21, c, kLabels[i], 0, here);
        const bool turns = here && !locked(i) && i != kSet && i != kKey;
        text(x + w - pad, y + 9, 21, c, turns ? "<  " + value(i) + "  >" : value(i), 2, here);
    }
    text(x + pad, y + 12, 18, kSoft, !locked(row_) ? help() : clock_.owner() == Owner::Server ? "It's yours again after you disconnect."
                                        : "Turn off Match my PC's clock to change this.", 0);
    return d;
}

}  // namespace tc
