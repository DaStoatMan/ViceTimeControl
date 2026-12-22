// Keys: their names, and turning the presses a script hook reports into the menu's.
#pragma once
#include <array>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace tc {

std::string keyName(int vk);              // "F11", "PgUp", "0x92" for one without a name
int keyFromName(const std::string& name);  // 0 when it isn't one; any case

struct Press {
    int vk;
    int repeat;  // 0 for the press itself, then 1, 2, ... while it is held
};

// Presses come in on whatever thread the script hook uses, and are taken out once a frame.
class Keys {
public:
    void report(int vk, bool down);
    // New presses, and repeats of the one key in REPEATING that was pressed last. IN_FRONT: the game's window has the
    // keyboard; without it every key counts as released, as its release goes to another window.
    std::vector<Press> take(uint64_t now, bool inFront, const std::vector<int>& repeating);
    bool anyDown(const std::vector<int>& keys) const;

private:
    struct Change { int vk; bool down; };
    std::mutex lock_;
    std::vector<Change> changes_;
    std::array<bool, 256> down_{};
    int held_ = 0, repeats_ = 0;
    uint64_t nextRepeat_ = 0;
};

}  // namespace tc
