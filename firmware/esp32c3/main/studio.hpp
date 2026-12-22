#pragma once
#include "setup.hpp"
#include "../../src/controls.hpp"
#include <cstdio>

namespace vox::setup {
// Extend the original NVS record in a single write. Never serialize this
// record to the browser: only the following public Preferences may go out.
struct Extras {
    uint8_t version=1, profile=0, theme=0, pack=0, view=0, volume=100, eco=0;
    uint8_t actuarius=3, inbox=1, planner=1;
    uint8_t enabledLo=255, enabledHi=3;
    unsigned enabled() const { return enabledLo+256u*enabledHi; }
};
struct Stored { Settings network; Extras extras; };
static_assert(sizeof(Stored)==136 && viewCount==10);

inline bool valid(const Extras& e) {
    return e.version==1 && e.profile<=unsigned(Profile::Mischievous) &&
        e.theme<=2 && e.pack<=unsigned(Pack::Orbit) && e.view<viewCount &&
        e.volume<=100 && e.eco<=1 && e.actuarius<=unsigned(Access::Full) &&
        e.inbox<=unsigned(Access::Full) && e.planner<=unsigned(Access::Full) &&
        e.enabled()<(1u<<viewCount) && (e.enabled()&1) && (e.enabled()&(1u<<e.view));
}
inline bool loaded(const Stored& s,size_t bytes) {
    return (bytes==sizeof(Settings) || bytes==sizeof(Stored)) &&
           valid(s.network) && valid(s.extras);
}
struct Preferences {
    char name[25]{};
    uint8_t brightness=0;
    Extras extras;
};
inline Preferences preferences(const Stored& stored) {
    Preferences p;
    std::memcpy(p.name,stored.network.name,sizeof p.name);
    p.brightness=stored.network.brightness;
    p.extras=stored.extras;
    return p;
}
inline bool valid(const Preferences& p) {
    return validName(p.name) && p.brightness>=20 && p.brightness<=100 && valid(p.extras);
}
inline bool format(const Preferences& p,char* out,size_t size) {
    if (!valid(p)) return false;
    const auto& e=p.extras;
    // validName excludes JSON punctuation and control characters.
    int n=std::snprintf(out,size,
        "{\"name\":\"%s\",\"brightness\":%u,\"profile\":%u,\"theme\":%u,\"pack\":%u,"
        "\"view\":%u,\"volume\":%u,\"eco\":%u,\"actuarius\":%u,\"inbox\":%u,"
        "\"planner\":%u,\"enabled\":%u}",p.name,unsigned(p.brightness),unsigned(e.profile),
        unsigned(e.theme),unsigned(e.pack),unsigned(e.view),unsigned(e.volume),unsigned(e.eco),
        unsigned(e.actuarius),unsigned(e.inbox),unsigned(e.planner),e.enabled());
    return n>0 && size_t(n)<size;
}

inline bool parsePreferences(View body,Preferences& out) {
    Preferences p;
    auto& e=p.extras;
    if (body.size()>maxBody || body.substr(0,5)!="name=") return false;
    body.remove_prefix(5);
    auto end=body.find('&');
    if (end==View::npos || !decode(body.substr(0,end),p.name)) return false;
    body.remove_prefix(end+1);
    auto number=[&](View prefix,uint8_t& dest) {
        if (body.substr(0,prefix.size())!=prefix) return false;
        body.remove_prefix(prefix.size());
        auto sep=body.find('&');
        if (sep==View::npos) return false;
        int n=Action{"",body.substr(0,sep)}.number(255);
        if (n<0) return false;
        dest=uint8_t(n);
        body.remove_prefix(sep+1);
        return true;
    };
    if (!number("brightness=",p.brightness) || !number("profile=",e.profile) ||
        !number("theme=",e.theme) || !number("pack=",e.pack) ||
        !number("view=",e.view) || !number("volume=",e.volume) || !number("eco=",e.eco) ||
        !number("actuarius=",e.actuarius) || !number("inbox=",e.inbox) ||
        !number("planner=",e.planner) || body.substr(0,8)!="enabled=") return false;
    int mask=Action{"",body.substr(8)}.number(1023);
    if (mask<0) return false;
    e.enabledLo=uint8_t(mask);
    e.enabledHi=uint8_t(mask>>8);
    if (!valid(p)) return false;
    out=p;
    return true;
}

template<class Save>
bool savePreferences(Stored& stored,const Preferences& p,Save save) {
    if (!valid(p) || !valid(stored.network)) return false;
    Stored candidate=stored;
    std::memcpy(candidate.network.name,p.name,sizeof p.name);
    candidate.network.brightness=p.brightness;
    candidate.extras=p.extras;
    bool ok=save(candidate);
    if (ok) stored=candidate;
    wipe(&candidate,sizeof candidate);
    return ok;
}
}
