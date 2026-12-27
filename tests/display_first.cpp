#include "../firmware/esp32c3/main/gc9a01.hpp"
#include <cassert>
#include <cstdio>
#include <vector>

namespace {
struct Reference {
    vox::Color pixels[240][240]{};
    void span(int x,int y,int n,vox::Color c) {
        assert(x>=0 && x+n<=240 && y>=0 && y<240);
        std::fill_n(&pixels[y][x],n,c);
    }
} reference;

struct Bus {
    int fail=0, calls=0, closed=0, resets=0;
    bool selected=false, payload=false, failed=false, on=false;
    std::vector<unsigned> delays;
    std::vector<size_t> waitAfter;
    std::vector<std::vector<uint8_t>> commands;
    bool step() {
        assert(!failed);
        failed=++calls==fail;
        return !failed;
    }
    bool open() { return step(); }
    void delayMs(unsigned ms) {
        assert(!selected && !failed);
        delays.push_back(ms);
        waitAfter.push_back(commands.size());
    }
    bool reset(bool active) {
        assert(active==(resets==0));
        ++resets;
        return step();
    }
    bool select(bool active) {
        if (failed) {
            assert(!active);
            selected=false;
            return true;
        }
        assert(active!=selected);
        selected=active;
        return step();
    }
    bool data(bool active) {
        assert(selected);
        payload=active;
        return step();
    }
    bool write(const uint8_t* bytes,size_t size) {
        assert(selected && size && size<=64);
        if (!step()) return false;
        if (!payload) {
            assert(size==1);
            commands.emplace_back();
            if (bytes[0]==0x29) on=true;
            if (bytes[0]==0x28) on=false;
        }
        auto& next=commands.back();
        next.insert(next.end(),bytes,bytes+size);
        return true;
    }
    bool close() {
        assert(!selected && !closed);
        ++closed;
        return failed || step();
    }
};

template<class Controller>
void injectFailures(int calls) {
    for (int fault=1;fault<=calls;++fault) {
        Bus broken;
        broken.fail=fault;
        Controller test(broken);
        assert(!test.showOnce() && !test.showOnce());
        assert(broken.failed && broken.calls==fault && broken.closed==(fault==1 ? 0 : 1));
    }
}

void checkBus() {
    Bus bus;
    vox::GC9A01<Bus> panel(bus);
    assert(panel.showOnce() && bus.on && bus.closed==1 && bus.resets==2);
    assert(!panel.showOnce());
    assert((bus.delays==std::vector<unsigned>{20,20,150,150}));
    using Bytes=std::vector<uint8_t>;
    const std::vector<Bytes> init={{0x11},{0x28},{0x3a,5},{0x36,8},{0x21},{0x13}};
    assert(bus.commands.size()==97 && bus.commands.back()==Bytes{0x29});
    assert(std::equal(init.begin(),init.end(),bus.commands.begin()));
    for (int row=0;row<240;row+=8) {
        auto i=init.size()+3*(row/8);
        assert((bus.commands[i]==Bytes{0x2a,0,0,0,239}));
        assert((bus.commands[i+1]==Bytes{0x2b,0,uint8_t(row),0,uint8_t(row+7)}));
        Bytes expected{0x2c};
        for (int y=row;y<row+8;++y)
            for (auto color:reference.pixels[y]) {
                expected.push_back(uint8_t(color>>8));
                expected.push_back(uint8_t(color));
            }
        assert(bus.commands[i+2]==expected);
    }
    Bus pattern;
    vox::GC9A01<Bus,true> diagnostic(pattern);
    assert(diagnostic.showOnce() && !diagnostic.showOnce());
    assert(!pattern.on && pattern.closed==1 && pattern.resets==2);
    assert((pattern.delays==std::vector<unsigned>{20,20,150,150,150,2000,150}));
    assert((pattern.waitAfter==std::vector<size_t>{0,0,0,48,49,139,141}));
    assert(pattern.commands.size()==141 && pattern.commands[139]==Bytes{0x28} &&
           pattern.commands[140]==Bytes{0x10});
    // Independent fingerprint from the pinned Adafruit table, excluding
    // comments, with each record encoded as command, count, data, delay ms.
    uint32_t hash=2166136261u;
    auto mix=[&](uint8_t v){hash=(hash^v)*16777619u;};
    for (size_t i=0;i<49;++i) {
        const auto& cmd=pattern.commands[i];
        assert(!cmd.empty() && cmd.size()<=13);
        mix(cmd.front());
        mix(uint8_t(cmd.size()-1));
        for (size_t j=1;j<cmd.size();++j) mix(cmd[j]);
        mix(i>=47 ? 150 : 0);
    }
    assert(hash==0xce30a340u);
    for (int i=0;i<90;++i) {
        const auto& cmd=pattern.commands[49+i];
        if (i%3!=2) {
            assert(cmd==bus.commands[init.size()+i]);
            continue;
        }
        assert(cmd.size()==3841 && cmd[0]==0x2c);
        for (int p=0;p<1920;++p) {
            const int x=p%240,y=8*(i/3)+p/240;
            const int color=(x/8==11 || y/8==13) ? 0xffff :
                y<108 ? (x<92 ? 0xf800 : 0x07e0) : (x<92 ? 0x001f : 0);
            assert(cmd[1+2*p]*256+cmd[2+2*p]==color);
        }
    }
    // Same reset, pinned reference bytes, waits and off/sleep tail as the
    // pattern. The entire window stream must match the renderer checked above.
    Bus eyes;
    vox::GC9A01<Bus,true,vox::ReferenceFrame::IdleFace> face(eyes);
    assert(face.showOnce() && !face.showOnce());
    assert(!eyes.on && eyes.closed==1 && eyes.resets==2 && eyes.calls==pattern.calls);
    assert(eyes.delays==pattern.delays && eyes.waitAfter==pattern.waitAfter);
    assert(eyes.commands.size()==pattern.commands.size());
    assert(std::equal(pattern.commands.begin(),pattern.commands.begin()+49,eyes.commands.begin()));
    assert(std::equal(bus.commands.begin()+init.size(),bus.commands.end()-1,eyes.commands.begin()+49));
    assert(std::equal(pattern.commands.begin()+139,pattern.commands.end(),eyes.commands.begin()+139));
    injectFailures<decltype(panel)>(bus.calls);
    injectFailures<decltype(diagnostic)>(pattern.calls);
    injectFailures<decltype(face)>(eyes.calls);
    std::printf("PASS: GC9A01 R6/pattern/reference eyes: 97/141/141 commands, %d/%d/%d fault positions\n",
                bus.calls,pattern.calls,eyes.calls);
}

struct Panel {
    bool enabled=false;
    int fail=0, calls=0;
    bool ready() const { return enabled; }
    bool send(uint8_t command,const void* data,size_t size) {
        int row=calls/3*8;
        assert(row<240);
        auto p=static_cast<const uint8_t*>(data);
        switch (calls%3) {
        case 0:
            assert(command==0x2a && size==4 && !p[0] && !p[1] && !p[2] && p[3]==239);
            break;
        case 1:
            assert(command==0x2b && size==4 && !p[0] && p[1]==row && !p[2] && p[3]==row+7);
            break;
        default:
            assert(command==0x2c && size==3840);
            for (int y=row;y<row+8;++y)
                for (auto color:reference.pixels[y]) {
                    assert((p[0]*256+p[1])==color);
                    p+=2;
                }
        }
        return ++calls!=fail;
    }
};
}

int main() {
    vox::face(reference,vox::State::Idle,0);
    assert(reference.pixels[120][81]==vox::aqua && reference.pixels[120][159]==vox::aqua);
    assert(reference.pixels[30][120]!=vox::rose);
    checkBus();
    for (int fault=0;fault<=90;++fault) {
        vox::DisplayFirst display;
        Panel panel{false,fault};
        assert(!display.show(panel) && !panel.calls);
        panel.enabled=true;
        assert(display.show(panel)==(fault==0));
        assert(!display.show(panel) && panel.calls==(fault ? fault : 90));
    }
    std::puts("PASS: idle face, 57600 RGB565 pixels, not-ready and 90 transfer failures");
}
