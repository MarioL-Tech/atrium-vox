#pragma once
#include <cstdint>
#include <cstring>
#include <string_view>

namespace vox::setup {
using View = std::string_view;
constexpr size_t maxBody=480;
inline constexpr char setupSsid[]="Atrium-Vox-Setup";

inline void wipe(void* data,size_t n) {
    auto p=static_cast<volatile uint8_t*>(data);
    while (n--) *p++=0;
}

struct Settings {
    uint8_t version=1;
    char ssid[33]{}, password[64]{}, name[25]{};
    uint8_t brightness=100;
};
static_assert(sizeof(Settings)==124);

inline int hex(char c) {
    if (c>='0' && c<='9') return c-'0';
    if (c>='A' && c<='F') return c-'A'+10;
    if (c>='a' && c<='f') return c-'a'+10;
    return -1;
}

inline bool validName(const char (&name)[25]) {
    if (name[24]) return false;
    bool named=false;
    for (auto p=name; *p; ++p) {
        char c=*p;
        if (c==' ') continue;
        if (!(c>='A' && c<='Z') && !(c>='a' && c<='z') &&
            !(c>='0' && c<='9') && c!='-' && c!='_') return false;
        named=true;
    }
    return named;
}

inline bool valid(const Settings& s) {
    if (s.version!=1 || s.brightness<20 || s.brightness>100 ||
        !s.ssid[0] || s.ssid[32] || !validName(s.name) || s.password[63]) return false;
    for (auto p=s.ssid; *p; ++p)
        if (uint8_t(*p)<32 || *p==127) return false;
    if (std::strlen(s.password)<8) return false;
    for (auto p=s.password; *p; ++p)
        if (uint8_t(*p)<32 || uint8_t(*p)>126) return false;
    return true;
}

// Only the fixed-order, URL-encoded fields emitted by the local form.
template<size_t N>
bool decode(View value,char (&out)[N]) {
    size_t i=0;
    while (!value.empty()) {
        char c=value.front();
        value.remove_prefix(1);
        if (c=='+') c=' ';
        else if (c=='%') {
            if (value.size()<2 || hex(value[0])<0 || hex(value[1])<0) return false;
            c=char(hex(value[0])*16+hex(value[1]));
            value.remove_prefix(2);
        }
        if (!c || i>=N-1) return false;
        out[i++]=c;
    }
    out[i]=0;
    return true;
}

inline bool parse(View body,Settings& out) {
    if (body.empty() || body.size()>maxBody) return false;
    Settings s{};
    auto field=[&](View prefix,auto& dest) {
        if (body.substr(0,prefix.size())!=prefix) return false;
        body.remove_prefix(prefix.size());
        auto end=body.find('&');
        if (end==View::npos || !decode(body.substr(0,end),dest)) return false;
        body.remove_prefix(end+1);
        return true;
    };
    bool ok=field("ssid=",s.ssid) && field("password=",s.password) &&
            field("name=",s.name) && body.substr(0,11)=="brightness=";
    if (ok) {
        body.remove_prefix(11);
        unsigned level=0;
        ok=body.size()==2 || body.size()==3;
        for (char c:body) {
            if (!ok || c<'0' || c>'9') { ok=false; break; }
            level=level*10+c-'0';
        }
        ok=ok && level<=100;
        s.brightness=uint8_t(level);
    }
    ok=ok && valid(s);
    if (ok) out=s;
    wipe(&s,sizeof s);
    return ok;
}

// Fixed-size local USB frames. Status has its own nonce, never an AP key.
enum class Request { Setup, Studio, Status, EnableLan, DisableLan, PairBrowser };
struct Pairing {
    char key[33]{};
    unsigned used=0;
    Request request=Request::Setup;
    void clear() { wipe(key,sizeof key); used=0; }
    bool feed(char c) {
        constexpr View prefix="VOX";
        if (used<prefix.size()) {
            if (c==prefix[used]) ++used;
            else clear();
        } else if (used==3 && (c=='1' || c=='2' || c=='?' || c=='+' || c=='-' || c=='P')) {
            request=c=='1' ? Request::Setup : c=='2' ? Request::Studio :
                    c=='P' ? Request::PairBrowser :
                    c=='+' ? Request::EnableLan : c=='-' ? Request::DisableLan : Request::Status;
            ++used;
        } else if (used==4 && c==':') ++used;
        else if (used<37 && used>=5 && hex(c)>=0) key[used++-5]=c;
        else if (used==37 && c=='\n') return true;
        else clear();
        return false;
    }
};

inline bool allowed(View host,View origin,View type) {
    return host=="192.168.4.1" && origin=="http://192.168.4.1" &&
           type=="application/x-www-form-urlencoded";
}

// Persist exactly once after a successful trial, never on a failed join.
template<class Save>
bool accept(const Settings& s,bool joined,Save save) {
    return joined && valid(s) && save(s);
}
}
