// The menu: its rows, what the keys do in it, and how it looks.
#pragma once
#include <string>
#include <vector>

#include "Clock.h"
#include "Config.h"
#include "Draw.h"
#include "Keys.h"

namespace tc {

class Menu {
public:
    Menu(Clock& clock, Config& config) : clock_(clock), config_(config) {}

    bool open() const { return open_; }
    bool choosingKey() const { return choosing_; }
    void show(uint64_t now);
    void hide();
    // A press while the menu is open. True when the config changed and is to be saved.
    bool press(const Press& p);
    Drawing draw() const;

    // The keys the menu uses while it is open, number pad included.
    std::vector<int> keys() const;
    std::vector<int> repeating() const;

    // A line about the menu key, such as who else uses it.
    void setKeyNote(const std::string& note) { keyNote_ = note; }

private:
    enum Row { kSpeed, kSeconds, kHour, kMinute, kSet, kJump, kKeep, kMatch, kKey, kRows };
    bool locked(int row) const;  // by the server, or by the PC's clock
    int shownSecond() const;  // the time in the hour and minute rows
    bool change(int direction, int repeat);
    bool select();
    std::string value(int row) const;
    std::string help() const;

    Clock& clock_;
    Config& config_;
    bool open_ = false, choosing_ = false;
    int row_ = 0, jump_ = 0;
    int edited_ = -1;  // the time being set, -1: the clock's own
    std::string keyNote_, keyError_;
};

}  // namespace tc
