// The clock, the menu, the keys and the config, with a game clock and a VicePlayMP of our own.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

#include "Check.h"
#include "Clock.h"
#include "Config.h"
#include "Menu.h"

using namespace tc;

namespace {
constexpr int kGamePace = 2000;
constexpr int kFrame = 16;

struct FakeGame : Game {
    double time = 8 * 3600;
    int pace = kGamePace;
    bool stopped = false;
    int sets = 0, timeSets = 0;
    double pc = 20 * 3600;

    int second() override { return static_cast<int>(time); }
    void setSecond(int s) override { time = s, sets++, timeSets++; }
    bool paused() override { return stopped; }
    void setPaused(bool p) override { stopped = p, sets++; }
    int msPerMinute() override { return pace; }
    void setMsPerMinute(int ms) override { pace = ms, sets++; }
    void resetMsPerMinute() override { pace = kGamePace, sets++; }
    int pcSecond() override { return static_cast<int>(pc); }
    void run(int ms) {
        pc = std::fmod(pc + ms / 1000.0, kDaySeconds);
        if (!stopped) time = std::fmod(time + ms * 60.0 / pace, kDaySeconds);
    }
};

// What VicePlayMP.Host does each frame while connected (syncClock in TimeWeather.inl).
struct FakeServer {
    bool on = false;
    double time = 12 * 3600;
    int pace = 5000;  // 0: stopped
    void run(FakeGame& g, int ms) {
        if (!on) return;
        if (pace > 0) time = std::fmod(time + ms * 60.0 / pace, kDaySeconds);
        if (g.stopped != (pace == 0)) g.stopped = pace == 0;
        if (pace > 0 && g.pace != pace) g.pace = pace;
        const int slack = (std::max)(60, pace > 0 ? 3000 * 60 / pace : 0);
        if (std::abs(secondsBetween(g.second(), static_cast<int>(time))) > slack) g.time = time;
    }
    void leave(FakeGame& g) {
        on = false;
        g.pace = kGamePace;
        g.stopped = false;
    }
};

struct World {
    FakeGame game;
    FakeServer server;
    Clock clock{game};
    uint64_t now = 100000;
    bool inPlay = true, mod = false;
    void run(int ms) {
        for (int t = 0; t < ms; t += kFrame) {
            now += kFrame;
            game.run(kFrame);
            server.run(game, kFrame);
            clock.tick(now, inPlay, mod);
        }
    }
};

bool within(int a, int b, int by) { return std::abs(secondsBetween(a, b)) <= by; }

void speeds() {
    CHECK(msPerMinuteOf(120) == 5000 && msPerMinuteOf(1440) == 60000 && kFastestMs == 417);  // as WorldClock.PaceOf
    World w;
    w.run(1000);
    CHECK(w.game.sets == 0);  // the game's own speed: nothing is touched
    w.clock.setSpeed(Speed::Custom, 5000);
    w.run(1000);
    CHECK(w.game.pace == 5000);
    const int sets = w.game.sets, from = w.game.second();
    w.run(60000);
    CHECK(w.game.sets == sets);  // set once, then the game's clock runs by itself
    CHECK(within(w.game.second(), from + 12 * 60, 2));  // a minute is 12 game minutes at 5 s
    w.clock.setSpeed(Speed::Stopped, 0);
    w.run(100);
    CHECK(w.game.stopped);
    const int at = w.game.second();
    w.run(5000);
    CHECK(w.game.second() == at);
    w.clock.jumpTo(3 * 3600);
    w.run(100);
    CHECK(w.game.second() == 3 * 3600 && w.game.stopped);
    w.clock.setSpeed(Speed::Game, 0);
    w.run(100);
    CHECK(!w.game.stopped && w.game.pace == kGamePace);
    w.clock.setSpeed(Speed::Custom, 1);
    CHECK(w.clock.customMs() == kFastestMs);
    w.clock.setSpeed(Speed::Custom, 2000000000);
    CHECK(w.clock.customMs() == kSlowestMs);
    w.run(100);
    w.clock.release();
    CHECK(w.game.pace == kGamePace);
}

void times() {
    World w;
    w.clock.jumpTo(23 * 3600 + 59 * 60);
    w.inPlay = false;
    w.run(500);
    CHECK(w.game.timeSets == 0);  // waits for the end of a loading screen
    w.inPlay = true;
    w.run(100);
    CHECK(w.game.timeSets == 1 && within(w.game.second(), 23 * 3600 + 59 * 60, 5));
    w.run(5000);  // past midnight
    CHECK(w.game.timeSets == 1 && w.clock.owner() == Owner::Us && w.game.second() < 3600);

    // Keeping the time: a jump by the game is undone, once play goes on; its own slow running isn't.
    w.clock.setKeep(true);
    w.run(1000);
    const int before = w.game.second();
    w.inPlay = false;
    w.game.time = 9 * 3600;
    w.run(2000);
    CHECK(w.game.timeSets == 1);
    w.inPlay = true;
    w.run(100);
    CHECK(w.game.timeSets == 2 && within(w.game.second(), before, 90));
    w.clock.setKeep(false);
    w.game.time = 9 * 3600;
    w.run(1000);
    CHECK(within(w.game.second(), 9 * 3600, 60));
}

void server() {
    World w;
    w.mod = true;  // loaded, and connected
    w.server.on = true;
    w.run(1000);
    w.clock.setSpeed(Speed::Custom, 5000);  // the very speed the server has
    w.run(1000);
    CHECK(w.clock.owner() == Owner::Server);
    CHECK(w.game.pace == 5000);
    const int sets = w.game.timeSets;
    w.clock.jumpTo(3 * 3600);  // refused
    w.run(20000);
    CHECK(w.game.timeSets == sets && within(w.game.second(), static_cast<int>(w.server.time), 60));
    CHECK(w.game.sets < 20);  // no fight: one try every 5 seconds
    w.server.leave(w.game);
    w.run(7000);
    CHECK(w.clock.owner() == Owner::Us && std::abs(w.game.pace - 5000) <= 1);  // ours again, by itself

    // Connecting again while our speed is on
    w.server.on = true;
    w.run(500);
    CHECK(w.clock.owner() == Owner::Server);
    w.server.pace = 0;  // and the server stops its clock
    w.run(20000);
    CHECK(w.clock.owner() == Owner::Server && w.game.stopped);
    w.server.leave(w.game);
    w.run(7000);
    CHECK(w.clock.owner() == Owner::Us && !w.game.stopped);
}

void serverSeenFromTheMenu() {
    World w;
    w.mod = true;
    w.run(500);
    w.clock.look(w.now);  // not connected
    CHECK(w.clock.checking());
    w.run(1000);
    CHECK(w.clock.owner() == Owner::Us && !w.clock.checking() && w.game.pace == kGamePace);
    w.server.on = true;
    w.run(500);
    w.clock.look(w.now);
    w.run(500);
    CHECK(w.clock.owner() == Owner::Server && !w.clock.checking());

    World j;  // a jump on a server that wasn't noticed yet
    j.mod = j.server.on = true;
    j.run(500);
    j.clock.jumpTo(3 * 3600);
    j.run(2000);
    CHECK(j.clock.owner() == Owner::Server && j.game.timeSets == 1);

    World s;  // stopped by us, then a server comes and goes, and the game is given back our pause
    s.mod = true;
    s.clock.setSpeed(Speed::Stopped, 0);
    s.run(500);
    s.server.on = true;
    s.run(1000);
    CHECK(s.clock.owner() == Owner::Server && !s.game.stopped);
    s.server.leave(s.game);
    s.game.stopped = true;  // VicePlayMP restores what it found
    s.run(12000);
    CHECK(s.clock.owner() == Owner::Us && s.game.stopped);
    s.clock.setSpeed(Speed::Game, 0);
    s.run(100);
    CHECK(!s.game.stopped);
}

void otherMods() {
    World w;
    w.clock.setSpeed(Speed::Custom, 10000);
    w.run(200);
    w.game.pace = kGamePace;  // once, by a mission: set again
    w.run(200);
    CHECK(w.game.pace == 10000 && w.clock.owner() == Owner::Us);
    int sets = 0;
    for (int i = 0; i < 300; i++) {  // every frame, by another mod: given up
        w.game.pace = 3000;
        const int before = w.game.sets;
        w.run(kFrame);
        sets += w.game.sets - before;
    }
    CHECK(w.clock.owner() == Owner::Other && sets < 8);
    w.game.pace = kGamePace;
    w.run(7000);
    CHECK(w.clock.owner() == Owner::Us && w.game.pace == 10000);
}

void matchPc() {
    World w;
    w.clock.setSpeed(Speed::Stopped, 0);
    w.run(100);
    w.clock.setMatchPc(true);
    w.run(100);
    const auto off = [&] { return std::abs(secondsBetween(w.game.second(), w.game.pcSecond())); };
    CHECK(w.game.pace == 60000 && !w.game.stopped && off() <= 1);
    const int sets = w.game.sets;
    w.run(600000);
    CHECK(w.game.sets == sets && off() <= 1);  // runs by itself
    w.clock.jumpTo(3 * 3600);  // not meanwhile
    w.run(2000);
    CHECK(off() <= 1);
    w.now += 3600000;  // the game was paused for an hour, and nothing of it ran: not somebody else's doing
    w.game.pc += 3600;
    w.mod = true;
    w.run(2000);
    CHECK(off() <= 1 && w.clock.owner() == Owner::Us);
    w.mod = false;
    w.game.pc = 86395;  // past midnight
    w.run(10000);
    CHECK(off() <= 1 && w.game.second() < 60);
    w.inPlay = false;  // a bed
    w.game.time = 9 * 3600;
    w.run(2000);
    w.inPlay = true;
    w.run(1500);
    CHECK(off() <= 1 && w.clock.owner() == Owner::Us);
    for (int i = 0; i < 400; i++) {  // a mission that holds the clock: given up
        w.game.time = 9 * 3600;
        w.run(kFrame);
    }
    CHECK(w.clock.owner() == Owner::Other || w.game.timeSets < 12);
    w.run(8000);
    CHECK(off() <= 1 && w.clock.owner() == Owner::Us);
    w.clock.setMatchPc(false);
    w.run(100);
    CHECK(w.game.stopped && off() <= 2);  // the speed from before, the time from here

    World s;  // on a server that itself runs in real time
    s.mod = s.server.on = true;
    s.server.pace = 60000;
    s.clock.setMatchPc(true);
    s.run(20000);
    CHECK(s.clock.owner() == Owner::Server && within(s.game.second(), static_cast<int>(s.server.time), 60) && s.game.sets < 20);
    s.server.leave(s.game);
    s.run(8000);
    CHECK(s.clock.owner() == Owner::Us && within(s.game.second(), s.game.pcSecond(), 1));
}

void texts() {
    CHECK_EQ(clockText(5 * 3600 + 7 * 60 + 59), "05:07");
    CHECK_EQ(dayText(5000), "2 h");
    CHECK_EQ(dayText(417), "10 min");
    CHECK_EQ(dayText(3000), "1 h 12 min");
    CHECK_EQ(secondsText(5000), "5.00");
    CHECK_EQ(rateText(5000), "12x real time");
    CHECK_EQ(rateText(60000), "1.0x real time");
}

void keys() {
    CHECK_EQ(keyName(0x7A), "F11");
    CHECK(keyFromName("f11") == 0x7A && keyFromName("pageup") == VK_PRIOR && keyFromName("PgUp") == VK_PRIOR && keyFromName("pgdn") == VK_NEXT && keyFromName("0x92") == 0x92 && keyFromName("nokey") == 0);
    for (int vk = 1; vk < 255; vk++) CHECK(keyFromName(keyName(vk)) == vk);
    Keys k;
    const std::vector<int> repeating{VK_LEFT};
    const auto count = [&](uint64_t now, bool front = true) { return k.take(now, front, repeating).size(); };
    k.report(VK_F11, true);
    k.report(VK_F11, true);  // Windows' repeat
    CHECK(count(1000) == 1 && count(5000) == 0);
    k.report(VK_F11, false);
    k.report(VK_LEFT, true);
    CHECK(count(6000) == 1 && count(6300) == 0 && count(6400) == 1 && count(6450) == 0 && count(6480) == 1);
    CHECK(count(7000, false) == 0 && count(8000) == 0);  // another window came in front
    CHECK(!k.anyDown(repeating));
}

std::string file(const std::wstring& path) {
    std::ifstream f(path);
    std::stringstream s;
    s << f.rdbuf();
    return s.str();
}

void config() {
    wchar_t temp[MAX_PATH];
    GetTempPathW(MAX_PATH, temp);
    const std::wstring path = std::wstring(temp) + L"TimeControlTest" + std::to_wstring(GetCurrentProcessId()) + L".ini";
    DeleteFileW(path.c_str());
    std::string problems;
    Config c = loadConfig(path, problems);
    CHECK(problems.empty() && c.menuKey == VK_PRIOR && c.speed == Speed::Game && c.customMs == 5000);
    CHECK(saveConfig(path, c));
    std::ifstream shipped(DEFAULT_INI);
    std::stringstream s;
    s << shipped.rdbuf();
    CHECK_EQ(file(path), s.str());  // made anew, it is the file that ships

    c.menuKey = VK_F7;
    c.speed = Speed::Custom;
    c.customMs = 2550;
    c.keepTime = c.matchPc = true;
    CHECK(saveConfig(path, c));
    CHECK(file(path).find("; Opens and closes the menu.") != std::string::npos);  // comments stay
    const Config d = loadConfig(path, problems);
    CHECK(problems.empty() && d.menuKey == VK_F7 && d.speed == Speed::Custom && d.customMs == 2550 && d.keepTime && d.matchPc);
    c.customMs = kFastestMs;
    saveConfig(path, c);
    CHECK(loadConfig(path, problems).customMs == kFastestMs && problems.empty());
    c.customMs = kSlowestMs;
    saveConfig(path, c);
    CHECK(loadConfig(path, problems).customMs == kSlowestMs && problems.empty());

    std::ofstream(path) << "[keys]\nmenu = Enter ; mine\nup = Nothing\nleft = A ; comment\n[clock]\nspeed = fast\nseconds_per_minute = 0.1\n";
    const Config e = loadConfig(path, problems);
    CHECK(e.menuKey == VK_PRIOR && e.up == VK_UP && e.left == 'A' && e.speed == Speed::Game && e.customMs == 5000);
    CHECK_EQ(problems, "up can't be 'Nothing'; menu can't be 'Enter'; seconds_per_minute can't be '0.1'; speed can't be 'fast'");
    DeleteFileW(path.c_str());
}

std::string shown(const Menu& m) {
    std::string s;
    for (const Item& i : m.draw())
        if (!i.text.empty()) s += i.text + "|";
    return s;
}
bool shows(const Menu& m, const std::string& what) { return shown(m).find("|" + what + "|") != std::string::npos; }

void menu() {
    World w;
    Config c;
    Menu m(w.clock, c);
    const auto press = [&](int vk, int times = 1) {
        bool changed = false;
        for (int i = 0; i < times; i++) changed |= m.press({vk, 0});
        w.run(kFrame);
        return changed;
    };
    CHECK(m.draw().empty());
    w.run(100);
    m.show(w.now);
    CHECK(shows(m, "08:00") && shows(m, "<  Game's own  >"));
    CHECK(press(VK_RIGHT, 5));  // to the 2 hour day
    CHECK(shows(m, "<  2 hour day (VicePlayMP's)  >") && shows(m, "A day takes 2 h") && shows(m, "12x real time"));
    CHECK(c.speed == Speed::Custom && c.customMs == 5000 && w.game.pace == 5000);
    press(VK_DOWN);
    press(VK_RIGHT);
    CHECK(c.customMs == 5100 && shows(m, "<  5.10  >"));
    press(VK_LEFT, 2);
    CHECK(c.customMs == 4900);
    press(VK_UP);
    CHECK(shows(m, "<  1 h 58 min day  >"));
    press(VK_LEFT);
    CHECK(c.customMs == msPerMinuteOf(48));

    // The time: pick it, then set it
    press(VK_DOWN, 2);
    CHECK(!press(VK_RIGHT, 5));
    press(VK_DOWN);
    press(VK_NUMPAD4);
    CHECK(shows(m, "13:59") && w.game.timeSets == 0);
    press(VK_RETURN);
    CHECK(w.game.timeSets == 1 && w.game.second() / 60 == 13 * 60 + 59);
    press(VK_DOWN, 2);
    press(VK_RIGHT, 2);
    press(VK_RETURN);
    CHECK(within(w.game.second(), 12 * 3600, 5));
    press(VK_DOWN);
    CHECK(press(VK_RETURN) && c.keepTime && shows(m, "<  On  >"));

    // The PC's clock: the rows for the time are locked until it is off
    press(VK_DOWN);
    CHECK(press(VK_RIGHT) && c.matchPc && shows(m, "<  On  >") && shows(m, "20:00") && shows(m, "Real time"));
    press(VK_UP);
    CHECK(!press(VK_RETURN) && c.keepTime && shows(m, "Turn off Match my PC's clock to change this."));
    press(VK_DOWN);
    CHECK(press(VK_RETURN) && !c.matchPc && shows(m, "<  Off  >") && w.game.pace == msPerMinuteOf(48));

    // Another key: not one of the menu's own, and Escape keeps the old one
    press(VK_DOWN);
    press(VK_RETURN);
    CHECK(m.choosingKey() && shows(m, "Press a key"));
    CHECK(!press(VK_RETURN) && m.choosingKey() && shows(m, "Enter is used inside the menu. Press another."));
    CHECK(!press(VK_ESCAPE) && !m.choosingKey() && c.menuKey == VK_PRIOR);
    press(VK_RETURN);
    CHECK(press('K') && !m.choosingKey() && c.menuKey == 'K' && shows(m, "K"));
    press(VK_DOWN);
    CHECK(shows(m, "How fast the clock runs."));  // round to the top
    press(VK_BACK);
    CHECK(!m.open() && m.draw().empty());

    // A server has the clock: everything but the key is locked
    World s;
    s.mod = s.server.on = true;
    s.run(100);
    Menu n(s.clock, c);
    n.show(s.now);
    s.run(1000);
    CHECK(shows(n, "The server sets the time while you are connected."));
    CHECK(!n.press({VK_RIGHT, 0}) && s.clock.speed() == Speed::Game);
}
}  // namespace

int main() {
    speeds();
    times();
    server();
    serverSeenFromTheMenu();
    otherMods();
    matchPc();
    texts();
    keys();
    config();
    menu();
    return finish("core");
}
