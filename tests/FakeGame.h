// The part of the game the stand-in script hooks need: its clock natives, and what was drawn and logged.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>

struct FakeGame {
    double time = 8 * 3600;
    int pace = 2000;
    bool stopped = false, loading = false;
    std::vector<std::string> texts, logs, toasts;
    int rects = 0, unknown = 0;
    bool outOfPlace = false;  // a native was called where none may be

    static const std::map<uint64_t, std::string>& names() {
        static const std::map<uint64_t, std::string> n = {
            {0x3D4E6E6637D30DF7ull, "CLOCK::GET_CLOCK_HOURS"}, {0x47DC2440B1E9DDCEull, "CLOCK::GET_CLOCK_MINUTES"},
            {0x9D4A0F7F49EFE541ull, "CLOCK::GET_CLOCK_SECONDS"}, {0x04D21127C5AD3A60ull, "CLOCK::SET_CLOCK_TIME"},
            {0x9AFE13AD1B3472EDull, "CLOCK::GET_MILLISECONDS_PER_GAME_MINUTE"},
            {0xB7253097FB1124C7ull, "CLOCK::_SET_MILLISECONDS_PER_GAME_MINUTE"},
            {0xD20E6BAF34F4CF18ull, "CLOCK::_RESET_MILLISECONDS_PER_GAME_MINUTE"},
            {0xE140157F368C1995ull, "CLOCK::_IS_CLOCK_PAUSED"}, {0x6D40C881B2E5A6F3ull, "CLOCK::PAUSE_CLOCK"},
            {0x6F9A64F38E2B40A7ull, "DLC::GET_IS_LOADING_SCREEN_ACTIVE"},
            {0xAD6886E212DF34E0ull, "STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS"},
            {0x20D007B80AB8D37Full, "CAMERA::IS_SCREEN_FADED_OUT"}, {0xB7CB1BED799F158Eull, "CAMERA::IS_GAMEPLAY_CAM_RENDERING"}};
        return n;
    }
    uint64_t call(uint64_t id, const std::vector<uint64_t>& a) {
        const auto n = names().find(id);
        if (n == names().end()) return unknown++, 0;
        const std::string name = n->second.substr(n->second.find("::") + 2);
        const auto need = [&](size_t count) { if (a.size() != count) unknown++; return a.size() == count; };
        if (name == "GET_CLOCK_HOURS") return static_cast<uint64_t>(time) / 3600;
        if (name == "GET_CLOCK_MINUTES") return static_cast<uint64_t>(time) / 60 % 60;
        if (name == "GET_CLOCK_SECONDS") return static_cast<uint64_t>(time) % 60;
        if (name == "SET_CLOCK_TIME" && need(4)) time = static_cast<double>(a[0] * 3600 + a[1] * 60 + a[2]);
        if (name == "GET_MILLISECONDS_PER_GAME_MINUTE") return static_cast<uint64_t>(pace);
        if (name == "_SET_MILLISECONDS_PER_GAME_MINUTE" && need(1)) pace = static_cast<int>(a[0]);
        if (name == "_RESET_MILLISECONDS_PER_GAME_MINUTE") pace = 2000;
        if (name == "_IS_CLOCK_PAUSED") return stopped;
        if (name == "PAUSE_CLOCK" && need(2)) stopped = a[0] != 0;
        if (name == "GET_IS_LOADING_SCREEN_ACTIVE") return loading;
        if (name == "IS_GAMEPLAY_CAM_RENDERING") return 1;
        return 0;
    }
};
