#include "Clock.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace tc {

namespace {
constexpr int kSlackRealMs = 3000;      // as VicePlayMP: the clock may be off by this much real time,
constexpr int kLeastSlack = 60;         // and by this many game seconds
constexpr uint64_t kJumpSettleMs = 200, kJumpWatchMs = 1500;
constexpr uint64_t kProbeMs = 400, kRetryMs = 5000;
constexpr int kContests = 4;            // so many times set back within
constexpr uint64_t kContestMs = 10000;  // this long: it is somebody else's
constexpr int kRealMs = 60000;          // a minute of the game in a real minute
constexpr int kMatchSlack = 3;          // seconds the game may be off the PC's clock
constexpr uint64_t kMatchEveryMs = 1000;

int slackAt(int pace) { return (std::max)(kLeastSlack, pace > 0 ? kSlackRealMs * 60 / pace : 0); }
}  // namespace

int secondsBetween(int a, int b) {
    int d = (b - a) % kDaySeconds;
    if (d > kDaySeconds / 2) d -= kDaySeconds;
    if (d < -kDaySeconds / 2) d += kDaySeconds;
    return d;
}

void Clock::setSpeed(Speed speed, int ms) {
    speed_ = speed;
    if (speed == Speed::Custom) customMs_ = std::clamp(ms, kFastestMs, kSlowestMs);
    contests_ = 0;
}

void Clock::setMatchPc(bool match) {
    match_ = match;
    contests_ = 0;
    jump_ = jumped_ = seen_ = -1;
    matchedAt_ = 0;
    kept_ = -1;
}

void Clock::jumpTo(int second) {
    if (owner_ == Owner::Server || match_) return;
    jump_ = ((second % kDaySeconds) + kDaySeconds) % kDaySeconds;
}

void Clock::look(uint64_t now) {
    if (owner_ == Owner::Us && serverMod_ && paceSet_ == 0 && !pausedByUs_) {
        yield(Owner::Server, now);
        checking_ = true;
    }
    if (owner_ != Owner::Us && !probing_) retryAt_ = now;
}

void Clock::tick(uint64_t now, bool inPlay, bool serverMod) {
    serverMod_ = serverMod;
    second_ = game_.second();
    paceNow_ = game_.msPerMinute();
    pausedNow_ = game_.paused();
    if (!inPlay) {  // loading, or asleep: the game may do as it likes meanwhile
        keptAt_ = now;
        jumped_ = seen_ = -1;
        if (probing_) probeUntil_ = now + kProbeMs;
        return;
    }
    if (owner_ != Owner::Us && !probe(now)) {
        kept_ = -1;
        return;
    }
    apply(now);
    if (owner_ != Owner::Us) return;
    if (match_) followPc(now);
    else watchTime(now);
}

void Clock::yield(Owner to, uint64_t now) {
    owner_ = to;
    pausedWhenLost_ = pausedByUs_;
    paceSet_ = paceAsked_ = 0;
    pausedByUs_ = false;
    probing_ = false;
    retryAt_ = now + kRetryMs;
    jump_ = jumped_ = seen_ = -1;
    matchedAt_ = 0;
    kept_ = -1;
    contests_ = 0;
}

// VicePlayMP doesn't say from outside whether it is connected, but it puts back the speed (or the pause) in the next frame
// while it is. So every few seconds the speed is changed by a thousandth of a second, which nobody can see: if it stays,
// the clock is free again.
bool Clock::probe(uint64_t now) {
    if (!probing_) {
        if (now < retryAt_) return false;
        if (pausedNow_) {
            // Stopped by whoever has it. Only a pause of our own, which VicePlayMP restores on leaving, is lifted to see.
            if (!pausedWhenLost_) {
                checking_ = false;
                retryAt_ = now + kRetryMs;
                return false;
            }
            game_.setPaused(false);
            probingPause_ = true;
        } else {
            probingPause_ = false;
            probeWas_ = paceNow_;
            game_.setMsPerMinute(paceNow_ + 1);
            probeSet_ = game_.msPerMinute();
        }
        probing_ = true;
        probeUntil_ = now + kProbeMs;
        return false;
    }
    if (probingPause_ ? pausedNow_ : paceNow_ != probeSet_) {
        probing_ = checking_ = false;
        retryAt_ = now + kRetryMs;
        return false;
    }
    if (now < probeUntil_) return false;
    probing_ = false;
    if (probingPause_) {  // now the speed
        pausedWhenLost_ = false;
        retryAt_ = 0;
        return false;
    }
    game_.resetMsPerMinute();
    if (wanted() == Speed::Game && game_.msPerMinute() != probeWas_) game_.setMsPerMinute(probeWas_);
    paceNow_ = game_.msPerMinute();
    pausedWhenLost_ = checking_ = false;
    owner_ = Owner::Us;
    return true;
}

void Clock::contested(uint64_t now) {
    if (serverMod_) return yield(Owner::Server, now);
    if (contests_ == 0 || now - contestsFrom_ > kContestMs) contests_ = 0, contestsFrom_ = now;
    if (++contests_ >= kContests) yield(Owner::Other, now);
}

void Clock::apply(uint64_t now) {
    // The clock's pause. One that isn't ours is left alone: a mission may want it.
    if (wanted() == Speed::Stopped) {
        if (!pausedNow_) {
            if (pausedByUs_) {
                contested(now);
                if (owner_ != Owner::Us) return;
            }
            game_.setPaused(true);
            pausedNow_ = game_.paused();
        }
        pausedByUs_ = true;
    } else if (pausedByUs_) {
        game_.setPaused(false);
        pausedByUs_ = pausedNow_ = false;
    }

    if (wanted() != Speed::Custom) {
        if (paceSet_ != 0) {
            game_.resetMsPerMinute();
            paceNow_ = game_.msPerMinute();
            paceSet_ = paceAsked_ = 0;
        }
        return;
    }
    // With VicePlayMP loaded, a thousandth of a second more: then its own speed is told from ours even when they are the same.
    const int ask = (match_ ? kRealMs : customMs_) + (serverMod_ ? 1 : 0);
    if (ask == paceAsked_ && paceNow_ == paceSet_) return;
    if (ask == paceAsked_) {
        contested(now);
        if (owner_ != Owner::Us) return;
    }
    game_.setMsPerMinute(ask);
    paceAsked_ = ask;
    paceSet_ = paceNow_ = game_.msPerMinute();  // the game may keep another number: that is the one to look for
}

// The clock runs at real speed by itself, and is set only when it is off: at first, after a pause of the game, or when the
// PC's clock changes. A clock that was moved, rather than one that fell behind, was moved by somebody.
void Clock::followPc(uint64_t now) {
    const int seen = seen_;
    const uint64_t seenAt = seenAt_;
    seen_ = second_;
    seenAt_ = now;
    if (matchedAt_ != 0 && now - matchedAt_ < kMatchEveryMs) return;
    const int want = game_.pcSecond();
    if (std::abs(secondsBetween(want, second_)) <= kMatchSlack) return;
    if (matchedAt_ != 0 && seen >= 0 && std::abs(secondsBetween(seen, second_)) > kLeastSlack + static_cast<int>((now - seenAt) / 1000)) {
        contested(now);
        if (owner_ != Owner::Us) return;
    }
    game_.setSecond(want);
    second_ = seen_ = want;
    matchedAt_ = now;
}

void Clock::watchTime(uint64_t now) {
    const auto since = [&](uint64_t then) {
        return pausedNow_ || paceNow_ <= 0 ? 0.0 : static_cast<double>(now - then) * 60.0 / paceNow_;
    };
    if (jump_ >= 0) {
        game_.setSecond(jump_);
        second_ = jumped_ = jump_;
        jumpedAt_ = now;
        jump_ = -1;
        kept_ = second_;
        keptAt_ = now;
        return;
    }
    if (jumped_ >= 0) {
        if (now - jumpedAt_ < kJumpSettleMs) return;
        const int want = static_cast<int>(jumped_ + since(jumpedAt_)) % kDaySeconds;
        if (std::abs(secondsBetween(want, second_)) > slackAt(paceNow_)) {
            jumped_ = -1;
            if (serverMod_) return yield(Owner::Server, now);
        } else if (now - jumpedAt_ > kJumpWatchMs) {
            jumped_ = -1;
        }
    }
    if (!keep_) {
        kept_ = -1;
        return;
    }
    // Only a jump is undone. A clock that falls behind little by little (a menu, slow motion) is the game's own business.
    if (kept_ >= 0) {
        const int want = static_cast<int>(std::fmod(kept_ + since(keptAt_), kDaySeconds));
        if (std::abs(secondsBetween(want, second_)) > slackAt(paceNow_)) {
            contested(now);
            if (owner_ != Owner::Us) return;
            game_.setSecond(want);
            second_ = want;
        }
    }
    kept_ = second_;
    keptAt_ = now;
}

void Clock::release() {
    if (owner_ != Owner::Us) return;
    if (paceSet_ != 0) game_.resetMsPerMinute();
    if (pausedByUs_) game_.setPaused(false);
    paceSet_ = paceAsked_ = 0;
    pausedByUs_ = false;
}

std::string clockText(int second) {
    char b[16];
    snprintf(b, sizeof b, "%02d:%02d", second / 3600 % 24, second / 60 % 60);
    return b;
}

std::string dayText(int ms) {
    const long long minutes = (static_cast<long long>(ms) * 1440 + 30000) / 60000;
    char b[48];
    if (minutes < 60) snprintf(b, sizeof b, "%lld min", minutes);
    else if (minutes % 60 == 0) snprintf(b, sizeof b, "%lld h", minutes / 60);
    else snprintf(b, sizeof b, "%lld h %lld min", minutes / 60, minutes % 60);
    return b;
}

std::string secondsText(int ms) {
    char b[24];
    snprintf(b, sizeof b, "%.2f", ms / 1000.0);
    return b;
}

std::string rateText(int ms) {
    const double x = ms > 0 ? 60000.0 / ms : 0;
    char b[40];
    snprintf(b, sizeof b, x >= 10 ? "%.0fx real time" : x >= 0.1 ? "%.1fx real time" : "%.3fx real time", x);
    return b;
}

}  // namespace tc
