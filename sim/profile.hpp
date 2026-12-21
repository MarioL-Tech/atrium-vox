#pragma once
#include "../firmware/src/controls.hpp"
#include <charconv>
#include <fstream>
#include <string>
#include <type_traits>

namespace vox {
// Desktop-only preset. Fixed order, no paths, URLs, credentials or control commands.
struct Preset {
    std::string name = "Vox", room = "Studio";
    Companion options;
    Permissions permissions;
};

inline bool readPreset(std::istream& stream, Preset& result) {
    Preset p;
    auto& c = p.options;
    auto& d = c.daily;
    char line[80];
    auto field = [&](std::string_view key, std::string_view& out) {
        if (!stream.getline(line,sizeof line)) return false;
        std::string_view s(line);
        if (s.size()+1!=size_t(stream.gcount()) || s.substr(0,key.size())!=key) return false;
        out = s.substr(key.size());
        return true;
    };
    auto label = [&](std::string_view key, std::string& value) {
        std::string_view v;
        if (!field(key,v) || v.empty() || v.size()>24 ||
            v.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 -_")
                !=std::string_view::npos || v.find_first_not_of(' ')==std::string_view::npos) return false;
        value = v;
        return true;
    };
    auto number = [&](std::string_view key, unsigned limit, auto& value) {
        std::string_view v;
        if (!field(key,v) || v.empty() || v.size()>4) return false;
        unsigned n=0;
        for (char ch : v) {
            if (ch<'0'||ch>'9') return false;
            n=n*10+ch-'0';
        }
        if (n>limit) return false;
        value = static_cast<std::decay_t<decltype(value)>>(n);
        return true;
    };
    auto time = [&](std::string_view key, Schedule& item) {
        std::string_view v;
        if (!field(key,v)) return false;
        item.minute = minuteOfDay(v);
        return v.empty() || item.minute>=0;
    };
    std::string_view version;
    if (!field("vox=",version) || (version!="1" && version!="2")) return false;
    const bool extended = version=="2";
    if (!label("name=",p.name) ||
        !label("room=",p.room) || !number("profile=",3,d.profile) || !number("theme=",2,d.theme) ||
        !number("pack=",2,d.pack) || !number("view=",extended ? viewCount-1 : 4,d.view) ||
        !number("brightness=",100,c.brightness) || c.brightness<20 ||
        !number("eco=",1,d.eco) || !number("quiet=",1,c.whisper) ||
        !number("briefing=",1,c.briefing) || !number("seasonal=",1,d.seasonal) ||
        !number("birthday=",1231,d.birthday) || !time("wake=",d.wake) ||
        !time("bed=",d.bed) || !time("alarm=",d.alarm)) return false;
    if (extended) {
        std::string_view art;
        if (!number("actuarius=",3,p.permissions.actuarius) ||
            !number("inbox=",3,p.permissions.inbox) || !number("planner=",3,p.permissions.planner) ||
            !number("volume=",100,c.volume) || !number("enabled=",(1u<<viewCount)-1,d.enabled) ||
            !(d.enabled & 1) || !d.select(unsigned(d.view)) ||
            !field("pixels=",art) || art.size()!=16) return false;
        auto end=art.data()+art.size();
        auto parsed=std::from_chars(art.data(),end,d.pixelArt,16);
        if (parsed.ec!=std::errc{} || parsed.ptr!=end) return false;
    }
    if (stream.peek()!=EOF) return false;
    constexpr int days[] = {0,31,29,31,30,31,30,31,31,30,31,30,31};
    if (d.birthday && (d.birthday%100==0 || d.birthday%100>days[d.birthday/100])) return false;
    result = p;
    return true;
}
}
