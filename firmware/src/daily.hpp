#pragma once
#include <algorithm>
#include <cstdint>
#include <string_view>

namespace vox {
enum class View { Eyes, Digital, Analog, Breathe, Nightstand, Planetarium, Monitor, Visualizer, Dreams, Art };
inline constexpr std::string_view viewNames[] = {
    "eyes","digital","analog","breathe","nightstand","planetarium","monitor","visualizer","dreams","art"
};
inline constexpr unsigned viewCount=sizeof(viewNames)/sizeof(viewNames[0]);
static_assert(viewCount==unsigned(View::Art)+1);
enum class Festival { None, Snow, Birthday, Fireworks };
enum class Pack { Classic, Quiet, Orbit };
enum class Profile { Playful, Calm, Professional, Mischievous };
enum class IdleMove { Glance, DoubleBlink, Chase, Stretch, Drift };

struct Idle {
    uint32_t age = 0, elapsed = 0, length = 4200, seed = 0x47c34;
    IdleMove move = IdleMove::Glance;
    void reset() {
        age = elapsed = 0;
        move = IdleMove::Glance;
    }
    void advance(uint32_t dt, Profile profile) {
        age += std::min(dt,120000u-age);
        if (dt < length-elapsed) { elapsed += dt; return; }
        elapsed = 0;
        // Local variation, not a source of IDs or secrets.
        seed = seed*1664525u+1013904223u;
        length = 2400 + (seed>>16)%3000;
        move = static_cast<IdleMove>((seed>>12)%5);
        if (profile==Profile::Calm) length += 2800;
        if (profile==Profile::Mischievous && seed%3==0) move = IdleMove::Chase;
        if (profile==Profile::Professional) move = IdleMove::Glance;
    }
};

inline int minuteOfDay(std::string_view text) {
    if (text.size()!=5 || text[2]!=':') return -1;
    for (int i : {0,1,3,4}) if (text[i]<'0' || text[i]>'9') return -1;
    int h = (text[0]-'0')*10+text[1]-'0', m = (text[3]-'0')*10+text[4]-'0';
    return h<24 && m<60 ? h*60+m : -1;
}
struct Schedule {
    int minute = -1, lastDay = -1;
    bool due(int day, int now) {
        if (minute<0 || now!=minute || day<=lastDay) return false;
        lastDay = day;
        return true;
    }
};

struct Daily {
    // Companion is always available. Optional apps are selected locally in Studio.
    unsigned enabled=(1u<<viewCount)-1;
    uint64_t pixelArt=0x00183c7e7e3c1800ULL;
    float lunarCycle=0; // 0=new, 0.5=full
    void moon(int64_t unixSeconds) {
        constexpr int64_t synodic=2551443; // approximate mean lunation
        int64_t delta=unixSeconds-947182440; // 2000-01-06 18:14 UTC
        lunarCycle=float((delta%synodic+synodic)%synodic)/synodic;
    }
    bool select(unsigned n) {
        if (n>=viewCount || !(enabled & (1u<<n))) return false;
        view=static_cast<View>(n);
        return true;
    }
    void nextView() {
        for (unsigned i=1;i<=viewCount;++i)
            if (select((unsigned(view)+i)%viewCount)) return;
    }
    Festival festival = Festival::None;
    Pack pack = Pack::Classic;
    unsigned theme = 0, focusCount = 0;
    bool eco = false, seasonal = true;
    int birthday = 0; // month * 100 + day; no birth year
    void calendar(int month, int day) {
        festival = !seasonal ? Festival::None :
            birthday==month*100+day ? Festival::Birthday :
            month==12 && day>=24 && day<=26 ? Festival::Snow :
            (month==12 && day==31) || (month==1 && day==1) ? Festival::Fireworks :
            Festival::None;
    }
    Profile profile = Profile::Playful;
    View view = View::Eyes;
    Idle idle;
    Schedule alarm, wake, bed;
    unsigned seconds = 0;
    uint32_t ringing = 0, breathing = 0;
    bool online = true; // simulator input, not a network probe
    void advance(uint32_t dt) {
        ringing -= std::min(ringing,dt);
        if (view==View::Breathe) breathing = (breathing+dt%10000)%10000;
        else breathing = 0;
    }
};
}
