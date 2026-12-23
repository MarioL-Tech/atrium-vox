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
    std::vector<std::vector<uint8_t>> commands;
    bool step() {
        assert(!failed);
        failed=++calls==fail;
        return !failed;
    }
    bool open() { return step(); }
    void delayMs(unsigned ms) { delays.push_back(ms); }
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
        assert(selected && size && size<=64 && !on);
        if (!step()) return false;
        if (!payload) {
            assert(size==1);
            commands.emplace_back();
            on=bytes[0]==0x29;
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
    for (int fault=1;fault<=bus.calls;++fault) {
        Bus broken;
        broken.fail=fault;
        vox::GC9A01<Bus> test(broken);
        assert(!test.showOnce() && !test.showOnce());
        assert(broken.failed && broken.calls==fault && broken.closed==(fault==1 ? 0 : 1));
    }
    std::printf("PASS: synthetic GC9A01 bus, 97 commands, %d fault positions\n",bus.calls);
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
