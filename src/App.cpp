#include "App.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <cstdio>

namespace tc {

using namespace natives;

namespace {
constexpr uint64_t kInPlayAfterMs = 1000;  // nothing in the way for this long, as in VicePlayMP
constexpr uint64_t kToggleMs = 200;
constexpr uint64_t kSaveAfterMs = 800;     // one write for a held key

bool gameInFront() {
    DWORD process = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &process);
    return process == GetCurrentProcessId();
}
}  // namespace

class App::GameClock : public Game {
public:
    explicit GameClock(Host& h) : h_(h) {}
    int second() override { return get(kGetHours) * 3600 + get(kGetMinutes) * 60 + get(kGetSeconds); }
    void setSecond(int s) override {
        const uint64_t a[] = {static_cast<uint64_t>(s / 3600), static_cast<uint64_t>(s / 60 % 60), static_cast<uint64_t>(s % 60), 0};
        h_.call(kSetTime, a, 4);
    }
    bool paused() override { return get(kIsPaused) != 0; }
    void setPaused(bool on) override {
        const uint64_t a[] = {on ? 1ull : 0ull, 0};
        h_.call(kPause, a, 2);
    }
    int msPerMinute() override { return get(kGetMs); }
    void setMsPerMinute(int ms) override {
        const uint64_t a[] = {static_cast<uint64_t>(ms)};
        h_.call(kSetMs, a, 1);
    }
    void resetMsPerMinute() override { h_.call(kResetMs, nullptr, 0); }
    int pcSecond() override {
        SYSTEMTIME t;
        GetLocalTime(&t);
        return t.wHour * 3600 + t.wMinute * 60 + t.wSecond;
    }

private:
    int get(const Native& n) { return static_cast<int>(static_cast<uint32_t>(h_.call(n, nullptr, 0))); }
    Host& h_;
};

App::App(Host& host, std::wstring folder)
    : host_(host), iniPath_(folder + L"TimeControl.ini"), logPath_(folder + L"TimeControl.log"), game_(std::make_unique<GameClock>(host)),
      clock_(std::make_unique<Clock>(*game_)), menu_(std::make_unique<Menu>(*clock_, config_)) {
    DeleteFileW(logPath_.c_str());  // one start's worth
    std::string problems;
    const bool isNew = GetFileAttributesW(iniPath_.c_str()) == INVALID_FILE_ATTRIBUTES;
    config_ = loadConfig(iniPath_, problems);
    if (!problems.empty()) {
        log("TimeControl.ini: " + problems + "; the default is used");
        host_.toast("Time Control: " + problems + " in TimeControl.ini");
    }
    if (isNew && !saveConfig(iniPath_, config_)) log("TimeControl.ini can't be written: changes last until the game closes");
    clock_->setSpeed(Speed::Custom, config_.customMs);  // remembered for when it is chosen
    clock_->setSpeed(config_.speed, config_.customMs);
    clock_->setKeep(config_.keepTime);
    clock_->setMatchPc(config_.matchPc);
    menuKeyChanged();
    log(std::string("running on ") + host_.name() + ", " + keyName(config_.menuKey) + " opens the menu");
}

App::~App() = default;

void App::log(const std::string& line) {
    host_.log(line);
    FILE* f = _wfopen(logPath_.c_str(), L"a");
    if (!f) return;
    SYSTEMTIME t;
    GetLocalTime(&t);
    fprintf(f, "%04d-%02d-%02d %02d:%02d:%02d %s\n", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, line.c_str());
    fclose(f);
}

void App::menuKeyChanged() {
    const std::string who = host_.claimKey(config_.menuKey);
    menu_->setKeyNote(who.empty() ? "" : "Also used by " + who);
    if (!who.empty()) log(keyName(config_.menuKey) + " is also used by " + who);
}

bool App::lookForNatives() {
    if (ready_ || failed_) return ready_;
    std::string missing;
    for (const Native& n : {kGetHours, kGetMinutes, kGetSeconds, kSetTime, kGetMs, kSetMs, kResetMs, kIsPaused, kPause})
        if (!host_.has(n)) missing += std::string(missing.empty() ? "" : ", ") + n.name;
    if (missing.empty()) return ready_ = true;
    failed_ = true;
    log("this game build or script hook lacks " + missing + ": the clock is left alone");
    host_.toast("Time Control can't run here: see TimeControl.log");
    return false;
}

bool App::inPlay(uint64_t now) {
    const auto is = [&](const Native& n) { return host_.has(n) && static_cast<uint32_t>(host_.call(n, nullptr, 0)) != 0; };
    const bool stop = is(kLoading) || is(kSwitching) || is(kFadedOut);
    // A cutscene may take the camera while playing: that alone doesn't end it.
    const bool clear = !stop && (inPlay_ || !host_.has(kPlayCamera) || is(kPlayCamera));
    if (!clear || clearSince_ == 0) clearSince_ = now;
    return inPlay_ = clear && (inPlay_ || now - clearSince_ >= kInPlayAfterMs);
}

void App::tick() {
    if (!lookForNatives()) return;
    const uint64_t now = GetTickCount64();
    if (now >= serverLookAt_) {
        serverLookAt_ = now + 1000;
        serverMod_ = GetModuleHandleW(L"VicePlayMP.Host.asi") != nullptr;
    }
    clock_->tick(now, inPlay(now), serverMod_);

    if (clock_->owner() != ownerTold_ && !clock_->checking()) {
        ownerTold_ = clock_->owner();
        log(ownerTold_ == Owner::Us ? "the clock is ours to set again"
                  : ownerTold_ == Owner::Server ? "a VicePlayMP server sets the time: hands off until it stops"
                                                : "something else keeps changing the clock back: hands off");
        if (ownerTold_ == Owner::Server && !menu_->open()) host_.toast("The server sets the time now");
    }

    bool changed = false;
    for (const Press& p : keys_.take(now, gameInFront(), menu_->open() ? menu_->repeating() : std::vector<int>{})) {
        if (p.vk == config_.menuKey && !menu_->choosingKey()) {
            if (p.repeat || now - toggledAt_ < kToggleMs) continue;
            toggledAt_ = now;
            if (menu_->open()) menu_->hide();
            else menu_->show(now);
            continue;
        }
        if (!menu_->open()) continue;
        const int before = config_.menuKey;
        changed |= menu_->press(p);
        if (config_.menuKey != before) {
            toggledAt_ = now;
            menuKeyChanged();
        }
    }
    if (changed) saveAt_ = now + kSaveAfterMs;
    if (saveAt_ != 0 && now >= saveAt_) {
        saveAt_ = 0;
        if (!saveConfig(iniPath_, config_)) log("TimeControl.ini can't be written");
    }

    // The game doesn't get the menu's keys, nor the release of one that closed it.
    if (menu_->open()) hiding_ = true;
    else if (hiding_ && !keys_.anyDown(menu_->keys())) hiding_ = false;
    if (menu_->choosingKey()) {
        std::vector<int> all;
        for (int vk = 8; vk < 255; vk++) all.push_back(vk);
        host_.keepFromGame(all);
    } else if (hiding_) {
        host_.keepFromGame(menu_->keys());
    }
    if (!host_.note.empty()) {
        log(host_.note);
        host_.note.clear();
    }
    host_.draw(menu_->draw());
}

void App::release() {
    if (saveAt_ != 0) saveConfig(iniPath_, config_);
    saveAt_ = 0;
    if (ready_) clock_->release();
}

}  // namespace tc
