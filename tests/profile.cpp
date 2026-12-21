#include "../sim/profile.hpp"
#include <cassert>
#include <sstream>

int main() {
    vox::Preset out;
    std::ifstream file("build/studio.txt");
    std::string source((std::istreambuf_iterator<char>(file)),{});
    std::istringstream input(source);
    assert(vox::readPreset(input,out));
    const auto& d=out.options.daily;
    assert(d.profile==vox::Profile::Calm && d.theme==2 && d.pack==vox::Pack::Orbit);
    assert(d.view==vox::View::Nightstand && d.eco && d.birthday==229 && d.wake.minute==390);
    assert(out.permissions.actuarius==vox::Access::Full && out.permissions.planner==vox::Access::Apps);
    assert(d.pixelArt==0x80183c7e7e3c1800ULL && out.options.volume==35);
    auto legacy=source.substr(0,source.find("actuarius="));
    legacy[4]='1';
    std::istringstream v1(legacy);
    assert(vox::readPreset(v1,out) && out.permissions.planner==vox::Access::Expressions);
    for (auto line : {"name=../x","room=","view=10","profile=8","pack=-1","theme=99",
                      "enabled=1","enabled=1022","planner=4","volume=101","pixels=Z0183c7e7e3c1800",
                      "birthday=230","birthday=1301","wake=25:30","brightness=0","eco=2"}) {
        std::string changed=source, bad=line;
        auto at=changed.find(bad.substr(0,bad.find('=')+1));
        changed.replace(at,changed.find('\n',at)-at,bad);
        std::istringstream invalid(changed);
        assert(!vox::readPreset(invalid,out));
    }
    for (auto text : {source+"profile=1\n",source.substr(0,20),source+std::string(200,'x')}) {
        std::istringstream invalid(text);
        assert(!vox::readPreset(invalid,out));
    }
    std::puts("PASS: browser export to desktop and malformed profile rejection");
}
