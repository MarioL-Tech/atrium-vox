#pragma once
#include "companion.hpp"

namespace vox {
// Internal C++ calls only. Not a wire protocol or an authentication mechanism.
enum class Access { Off, Expressions, Apps, Full };
struct Permissions {
    Access actuarius=Access::Full;
    Access inbox=Access::Expressions;
    Access planner=Access::Expressions;
};

struct Action {
    std::string_view key, value;
    int number(int limit) const {
        if (value.empty() || value.size()>4) return -1;
        int n=0;
        for (char c:value) {
            if (c<'0' || c>'9') return -1;
            n=10*n+c-'0';
        }
        return n<=limit ? n : -1;
    }
    bool flag(bool& field) const {
        int n=number(1);
        if (n<0) return false;
        field=n!=0;
        return true;
    }
    template<class T>
    bool set(T& field,int max,int min=0) const {
        int n=number(max);
        if (n<min) return false;
        field=static_cast<T>(n);
        return true;
    }
    bool schedule(Schedule& slot) const {
        int minute=minuteOfDay(value);
        if (minute<0 && value!="off") return false;
        slot.minute=minute;
        return true;
    }

    bool apply(Companion& c, Access access) const {
        if (access<Access::Apps) return false;
        auto& d=c.daily;
        if (key=="app") {
            for (unsigned i=0;i<viewCount;++i)
                if (value==viewNames[i] && d.select(i)) {
                    c.waveform=false;
                    return true;
                }
            return false;
        }
        if (key=="waveform") return flag(c.waveform);
        if (key=="theme") return set(d.theme,2);
        if (key=="motion") return set(d.pack,2);
        if (key=="weather") return set(c.sky,3);
        if (key=="seasonal") return flag(d.seasonal);
        if (access!=Access::Full) return false;
        if (key=="profile") return set(d.profile,3);
        if (key=="brightness") return set(c.brightness,100,20);
        if (key=="volume") return set(c.volume,100);
        if (key=="quiet") return flag(c.whisper);
        if (key=="briefing") return flag(c.briefing);
        if (key=="eco") return flag(d.eco);
        if (key=="busy") return flag(c.busy);
        if (key=="dnd") {
            int n=number(1);
            if (n<0) return false;
            c.quiet(n!=0);
            return true;
        }
        if (key=="notice" && value=="show" && !c.dnd) { c.notify(); return true; }
        if (key=="timer") {
            int n=number(5999);
            return n>0 && c.addTimer(n);
        }
        if (key=="focus" && value=="start") return c.addTimer(0,true);
        if (key=="cancel" || key=="select") {
            int slot=number(4);
            if (slot<1 || !c.timerAt(slot-1).remaining) return false;
            c.selected=slot-1;
            if (key=="cancel") c.clearTimer();
            return true;
        }
        if (key=="alarm" && value=="dismiss") { d.ringing=0; return true; }
        if (key=="alarm") return schedule(d.alarm);
        if (key=="wake") return schedule(d.wake);
        if (key=="bed") return schedule(d.bed);
        return false;
    }
};
}
