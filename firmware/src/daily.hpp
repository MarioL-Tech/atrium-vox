#pragma once
#include <algorithm>
#include <cstdint>
#include <string_view>

namespace vox {
enum class View { Eyes, Digital, Analog, Breathe };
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
