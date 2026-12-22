// The plugin itself, on any script hook.
#pragma once
#include <memory>
#include <string>
#include <vector>

#include "Clock.h"
#include "Config.h"
#include "Draw.h"
#include "Keys.h"
#include "Menu.h"

namespace tc {

// The natives used, by their ids. ViceHook's natives.h and VISE's vise_natives.hpp have the same ids for them.
struct Native { uint64_t id; const char* space; const char* name; };
namespace natives {
constexpr Native kGetHours{0x3D4E6E6637D30DF7ull, "CLOCK", "GET_CLOCK_HOURS"};
constexpr Native kGetMinutes{0x47DC2440B1E9DDCEull, "CLOCK", "GET_CLOCK_MINUTES"};
constexpr Native kGetSeconds{0x9D4A0F7F49EFE541ull, "CLOCK", "GET_CLOCK_SECONDS"};
constexpr Native kSetTime{0x04D21127C5AD3A60ull, "CLOCK", "SET_CLOCK_TIME"};                           // (h, m, s, BOOL)
constexpr Native kGetMs{0x9AFE13AD1B3472EDull, "CLOCK", "GET_MILLISECONDS_PER_GAME_MINUTE"};
constexpr Native kSetMs{0xB7253097FB1124C7ull, "CLOCK", "_SET_MILLISECONDS_PER_GAME_MINUTE"};          // (int)
constexpr Native kResetMs{0xD20E6BAF34F4CF18ull, "CLOCK", "_RESET_MILLISECONDS_PER_GAME_MINUTE"};
constexpr Native kIsPaused{0xE140157F368C1995ull, "CLOCK", "_IS_CLOCK_PAUSED"};
constexpr Native kPause{0x6D40C881B2E5A6F3ull, "CLOCK", "PAUSE_CLOCK"};                                // (BOOL, BOOL), only in a script
constexpr Native kLoading{0x6F9A64F38E2B40A7ull, "DLC", "GET_IS_LOADING_SCREEN_ACTIVE"};
constexpr Native kSwitching{0xAD6886E212DF34E0ull, "STREAMING", "IS_PLAYER_SWITCH_IN_PROGRESS"};
constexpr Native kFadedOut{0x20D007B80AB8D37Full, "CAMERA", "IS_SCREEN_FADED_OUT"};
constexpr Native kPlayCamera{0xB7CB1BED799F158Eull, "CAMERA", "IS_GAMEPLAY_CAM_RENDERING"};
}  // namespace natives

// A script hook.
class Host {
public:
    virtual ~Host() = default;
    virtual const char* name() const = 0;
    virtual void log(const std::string& line) = 0;
    virtual void toast(const std::string& line) = 0;
    virtual bool has(const Native& n) = 0;
    virtual uint64_t call(const Native& n, const uint64_t* args, int count) = 0;
    virtual void draw(const Drawing& d) = 0;                 // every frame; an empty one clears it
    virtual void keepFromGame(const std::vector<int>& keys) = 0;  // for this frame
    // Who else uses the key, or nothing.
    virtual std::string claimKey(int) { return {}; }
    std::string note;  // for the App to log
};

class App {
public:
    App(Host& host, std::wstring folder);
    ~App();
    void tick();     // every frame, in a script of the game
    void release();  // the plugin goes: the clock back to the game, in a script
    Keys& keys() { return keys_; }

private:
    class GameClock;
    void log(const std::string& line);  // to the script hook's log and to TimeControl.log
    bool lookForNatives();
    bool inPlay(uint64_t now);
    void menuKeyChanged();

    Host& host_;
    std::wstring iniPath_, logPath_;
    std::unique_ptr<GameClock> game_;
    std::unique_ptr<Clock> clock_;
    std::unique_ptr<Menu> menu_;
    Config config_;
    Keys keys_;
    bool ready_ = false, failed_ = false;
    bool inPlay_ = false, serverMod_ = false, hiding_ = false;
    uint64_t clearSince_ = 0, serverLookAt_ = 0, saveAt_ = 0, toggledAt_ = 0;
    Owner ownerTold_ = Owner::Us;
};

}  // namespace tc
