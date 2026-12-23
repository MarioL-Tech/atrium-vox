#include "../firmware/esp32c3/main/display_first.hpp"
#include <cassert>
#include <cstdio>

namespace {
struct Reference {
    vox::Color pixels[240][240]{};
    void span(int x,int y,int n,vox::Color c) {
        assert(x>=0 && x+n<=240 && y>=0 && y<240);
        std::fill_n(&pixels[y][x],n,c);
    }
} reference;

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
