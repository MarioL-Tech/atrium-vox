#include "../firmware/esp32c3/main/studio.hpp"
#include <cassert>
#include <cstdio>
#include <string>

int main() {
    using namespace vox::setup;
    Settings profile;
    const std::string body="ssid=Lab+%2B+%26&password=demo%26%2B%3D%25&name=Desk+Vox&brightness=80";
    assert(parse(body,profile));
    assert(View(profile.ssid)=="Lab + &" && View(profile.password)=="demo&+=%");
    assert(View(profile.name)=="Desk Vox" && profile.brightness==80);
    for (auto bad:{"", "ssid=%00", "ssid=", "ssid=%f", "ssid=%gx", "ssid=%0A",
                   "ssid=123456789012345678901234567890123", "password=short",
                   "name=+", "name=%3Cscript%3E", "brightness=19", "brightness=1000",
                   "brightness=101", "brightness=356", "brightness=99&brightness=20"}) {
        std::string changed=body,replacement=bad;
        auto at=changed.find(replacement.substr(0,replacement.find('=')+1));
        changed.replace(at,changed.find('&',at)-at,replacement);
        assert(!parse(changed,profile));
        assert(View(profile.name)=="Desk Vox" && profile.brightness==80);
    }
    assert(!parse(std::string(maxBody+1,'a'),profile));
    assert(parse("ssid="+std::string(32,'x')+"&password="+std::string(63,'x')+
                 "&name="+std::string(24,'A')+"&brightness=100",profile));
    assert(!parse("ssid=a&password="+std::string(64,'x')+"&name=Vox&brightness=99",profile));
    int writes=0;
    auto save=[&](const Settings&){ ++writes; return true; };
    assert(!accept(profile,false,save) && !writes);
    assert(!accept(profile,true,[](const Settings&){ return false; }));
    assert(accept(profile,true,save) && writes==1);
    profile.ssid[32]='z';
    assert(!accept(profile,true,save) && writes==1);
    constexpr auto type="application/x-www-form-urlencoded";
    assert(allowed("192.168.4.1","http://192.168.4.1",type));
    assert(!allowed("192.168.4.1","null",type));
    assert(!allowed("other","http://192.168.4.1",type));
    assert(!allowed("192.168.4.1","http://192.168.4.1","text/plain"));
    Pairing pairing;
    for (char c:std::string("VOX1:1234\nVOX1:")+std::string(33,'a')+"\n") assert(!pairing.feed(c));
    for (char c:std::string("VOX1:")+std::string(32,'f')) assert(!pairing.feed(c));
    assert(pairing.feed('\n') && std::strlen(pairing.key)==32);
    pairing.clear();
    for (char c:pairing.key) assert(!c);
    for (auto prefix:{"VOX2:","VOX?:","VOX+:","VOX-:","VOXP:"}) {
        for (char c:std::string(prefix)+std::string(32,'a')) assert(!pairing.feed(c));
        assert(pairing.feed('\n'));
        assert(pairing.request==(prefix[3]=='P' ? Request::PairBrowser : prefix[3]=='?' ? Request::Status :
            prefix[3]=='+' ? Request::EnableLan : prefix[3]=='-' ? Request::DisableLan : Request::Studio));
        pairing.clear();
    }
    Stored saved{};
    Settings legacy{};
    assert(parse(body,legacy));
    std::memcpy(&saved.network,&legacy,sizeof legacy);
    assert(loaded(saved,124) && !loaded(saved,125));
    char json[256];
    assert(format(preferences(saved),json,sizeof json));
    assert(View(json).find("Desk Vox")!=View::npos && View(json).find("Lab")==View::npos &&
           View(json).find("demo")==View::npos && View(json).find("password")==View::npos);
    assert(!format(preferences(saved),json,8));
    Preferences prefs;
    std::string edit="name=New+Vox&brightness=75&profile=2&theme=1&pack=0&view=5&volume=20&eco=1"
                     "&actuarius=3&inbox=1&planner=2&enabled=1023";
    assert(parsePreferences(edit,prefs));
    assert(!savePreferences(saved,prefs,[](const Stored&){return false;}));
    assert(View(saved.network.name)=="Desk Vox");
    assert(savePreferences(saved,prefs,[](const Stored& value){return loaded(value,sizeof value);}));
    assert(View(saved.network.name)=="New Vox" && saved.network.brightness==75);
    assert(!std::memcmp(saved.network.password,legacy.password,sizeof legacy.password));
    assert(!std::memcmp(saved.network.ssid,legacy.ssid,sizeof legacy.ssid));
    assert(saved.extras.view==5 && saved.extras.planner==2 && saved.extras.enabled()==1023);
    for (auto bad:{"enabled=1","enabled=1022","enabled=1024","view=10","volume=101",
                   "actuarius=4","eco=2","pack=3","brightness=19","name=%22","name=+"}) {
        std::string changed=edit,part=bad;
        auto at=changed.find(part.substr(0,part.find('=')+1));
        changed.replace(at,changed.find('&',at)-at,part);
        assert(!parsePreferences(changed,prefs));
    }
    assert(!parsePreferences(edit+"&password=unwanted",prefs));
    assert(!parsePreferences(body,prefs));
    assert(!parse(edit,legacy));
    std::puts("PASS: legacy profile, Studio validation, credential separation and save failure");
    std::puts("PASS: setup form, validation, USB framing and trial save gate (host)");
}
