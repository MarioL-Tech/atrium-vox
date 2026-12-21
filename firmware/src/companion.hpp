#pragma once
#include <algorithm>
#include <cstdint>
#include "daily.hpp"
#include <array>

namespace vox {
enum class Mood { Neutral, Curious, Joyful, Caring, Excited, Confused, Laughing, Sleepy,
                  SideEye, Hearts, Dizzy, Shy, Thinking };
enum class Ring { Teal, Violet, Gold, Blue };
enum class Effect { Still, Breathe, Ripple };
struct Animation {
    Mood mood = Mood::Neutral;
    Ring ring = Ring::Teal;
    Effect effect = Effect::Still;
    unsigned intensity = 100;
    uint32_t remaining = 0;
};

enum class Sky { ClearScreen, Sun, Cloud, Rain };
enum class Phase { None, Timer, Focus, Break };
struct Countdown {
    Phase phase = Phase::None;
    uint32_t remaining = 0, total = 0;
    void start(Phase p, uint32_t duration) {
        phase = p;
        remaining = total = duration;
    }
    void timer(unsigned seconds) {
        if (seconds && seconds < 6000) start(Phase::Timer, seconds*1000);
    }
    void focus() { start(Phase::Focus,25*60000); }
    // A single work/break pair. A delayed tick cannot extend either phase.
    bool advance(uint32_t dt) {
        if (!remaining) return false;
        if (dt < remaining) {
            remaining -= dt;
            return false;
        }
        dt -= remaining;
        if (phase == Phase::Focus && dt < 5*60000) {
            start(Phase::Break,5*60000);
            remaining -= dt;
        } else *this = {};
        return true;
    }
};

// All time values are monotonic milliseconds. No service or background mic.
struct Companion {
    static constexpr uint32_t fadeMs = 2600;
    Countdown clock;
    std::array<Countdown,3> extra{};
    Daily daily;
    uint32_t startup = 0;
    bool busy = false;
    unsigned volume = 100;
    bool waveform = false;
    unsigned selected = 0;
    Countdown& timerAt(unsigned i) { return i==0 ? clock : extra.at(i-1); }
    const Countdown& current() const { return selected==0 ? clock : extra.at(selected-1); }
    bool addTimer(unsigned seconds, bool focus=false) {
        if (!focus && (!seconds || seconds>=6000)) return false;
        for (unsigned i=0;i<=extra.size();++i) {
            auto& slot = timerAt(i);
            if (slot.remaining) continue;
            if (focus) slot.focus(); else slot.timer(seconds);
            selected = i;
            return true;
        }
        return false;
    }
    void nextTimer() {
        for (unsigned i=1;i<=extra.size()+1;++i) {
            unsigned n = (selected+i)%(extra.size()+1);
            if (timerAt(n).remaining) { selected = n; return; }
        }
        selected = 0;
    }
    void clearTimer() { timerAt(selected) = {}; reminder = 0; nextTimer(); }
    Sky sky = Sky::ClearScreen;
    bool dnd = false, whisper = false, night = false, briefing = false;
    bool showBriefing = false;
    unsigned brightness = 100;
    uint32_t notice = 0, reminder = 0, morning = 0, beat = 0;

    void light(unsigned lux) {
        brightness = std::clamp(20u + std::min(lux,400u)/5,20u,100u);
    }
    void notify() { if (!dnd) notice = 8000; }
    void quiet(bool enabled) {
        dnd = enabled;
        if (enabled) notice = 0;
    }
    void pulse() { beat = 320; }
    void advance(uint32_t dt) {
        for (auto p : {&notice,&reminder,&morning,&beat})
            *p -= std::min(*p,dt);
        daily.advance(dt);
        startup -= std::min(dt,startup);
        for (unsigned i=0;i<=extra.size();++i) {
            auto& slot = timerAt(i);
            const bool focus = slot.phase==Phase::Focus;
            if (slot.advance(dt)) {
                reminder = 5000;
                if (focus && daily.focusCount<9999) ++daily.focusCount;
            }
        }
        if (!current().remaining) nextTimer();
    }
};
}
