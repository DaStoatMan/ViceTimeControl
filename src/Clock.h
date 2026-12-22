// The game's clock: how fast it runs, and what time it is. No game or script hook code in here, so that it can be tested.
//
// It works as VicePlayMP's server does (WorldClock.cs and TimeWeather.inl): a speed is the real milliseconds a minute of
// the game takes, the game is told that speed once, and its clock then runs by itself. Nothing is set every frame.
#pragma once
#include <cstdint>
#include <string>

namespace tc {

constexpr int kDaySeconds = 86400;

// The same limits as world.day_minutes in server.cfg: a day of 10 to 100,000 real minutes.
constexpr int msPerMinuteOf(double dayMinutes) { return static_cast<int>(dayMinutes * 60000 / 1440 + 0.5); }
constexpr int kFastestMs = msPerMinuteOf(10), kSlowestMs = msPerMinuteOf(100000);

// What the clock needs from the game.
class Game {
public:
    virtual ~Game() = default;
    virtual int second() = 0;  // of the game's day
    virtual void setSecond(int second) = 0;
    virtual bool paused() = 0;
    virtual void setPaused(bool paused) = 0;
    virtual int msPerMinute() = 0;
    virtual void setMsPerMinute(int ms) = 0;
    virtual void resetMsPerMinute() = 0;  // back to the game's own
    virtual int pcSecond() = 0;           // of the day on the PC's own clock, in its time zone
};

enum class Speed { Game, Custom, Stopped };

// Who the clock belongs to right now.
enum class Owner {
    Us,      // or nobody
    Server,  // a VicePlayMP server sets everyone's time
    Other,   // another mod or a game script keeps changing it back
};

class Clock {
public:
    explicit Clock(Game& game) : game_(game) {}

    // Every frame. IN_PLAY: the player plays (no loading, no black screen). SERVER_MOD: VicePlayMP's client is loaded.
    void tick(uint64_t now, bool inPlay, bool serverMod);
    // Puts back what was changed, for when the plugin goes.
    void release();

    void setSpeed(Speed speed, int ms);
    void jumpTo(int second);  // once the player is in play
    void setKeep(bool keep) { keep_ = keep; }
    void setMatchPc(bool match);  // the PC's time, at its speed, instead of the speed and time set here

    Speed speed() const { return speed_; }
    int customMs() const { return customMs_; }
    bool keep() const { return keep_; }
    bool matchPc() const { return match_; }
    Owner owner() const { return owner_; }
    int second() const { return second_; }        // the clock as last read
    int msPerMinute() const { return paceNow_; }  // the same
    bool paused() const { return pausedNow_; }
    bool checking() const { return checking_; }  // the owner isn't known yet
    // Finds out now whether somebody else sets the clock (the menu was opened).
    void look(uint64_t now);

private:
    void yield(Owner to, uint64_t now);
    bool probe(uint64_t now);  // true when nobody else sets the clock any more
    void apply(uint64_t now);
    void contested(uint64_t now);
    void watchTime(uint64_t now);
    void followPc(uint64_t now);
    Speed wanted() const { return match_ ? Speed::Custom : speed_; }

    Game& game_;
    Speed speed_ = Speed::Game;
    int customMs_ = 5000;
    bool keep_ = false, match_ = false;
    Owner owner_ = Owner::Us;
    bool serverMod_ = false;

    int second_ = 0, paceNow_ = 0;
    bool pausedNow_ = false;

    int paceSet_ = 0;       // what we set, as the game reads it back; 0: nothing
    int paceAsked_ = 0;     // and what we asked for
    bool pausedByUs_ = false, pausedWhenLost_ = false;

    int contests_ = 0;
    uint64_t contestsFrom_ = 0;

    bool probing_ = false, probingPause_ = false, checking_ = false;
    int probeSet_ = 0, probeWas_ = 0;
    uint64_t probeUntil_ = 0, retryAt_ = 0;

    int jump_ = -1;
    int jumped_ = -1;  // the last jump, watched for a moment
    uint64_t jumpedAt_ = 0;

    int seen_ = -1;  // the clock at the last look, for match_
    uint64_t seenAt_ = 0, matchedAt_ = 0;

    double kept_ = -1;  // where the clock should be, for keep_
    uint64_t keptAt_ = 0;
};

// How far B is ahead of A, the short way round midnight.
int secondsBetween(int a, int b);

std::string clockText(int second);         // 14:05
std::string dayText(int msPerMinute);      // 2 h, 1 h 12 min, 10 min
std::string secondsText(int msPerMinute);  // 5.00
std::string rateText(int msPerMinute);     // 12x real time

}  // namespace tc
