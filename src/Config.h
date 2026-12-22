// TimeControl.ini, beside TimeControl.asi.
#pragma once
#include <string>

#include "Clock.h"

namespace tc {

constexpr int kDefaultMenuKey = 0x21;  // PgUp: VODKA has F11

struct Config {
    int menuKey = kDefaultMenuKey;
    int up = 0x26, down = 0x28, left = 0x25, right = 0x27, select = 0x0D, back = 0x08;
    Speed speed = Speed::Game;
    int customMs = 5000;
    bool keepTime = false, matchPc = false;
};

// Reads the file. A value that is missing or makes no sense keeps its default, and is named in PROBLEMS.
Config loadConfig(const std::wstring& path, std::string& problems);
// Writes the values the menu changes, and leaves the comments and the rest of the file as they are. A missing file is
// made anew, with its comments. False when it can't be written.
bool saveConfig(const std::wstring& path, const Config& c);

// Whether the menu may be opened with that key; if not, WHY says so.
bool mayOpenMenu(const Config& c, int vk, std::string& why);

}  // namespace tc
