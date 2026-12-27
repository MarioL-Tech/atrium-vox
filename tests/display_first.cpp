#include "../firmware/esp32c3/main/gc9a01.hpp"
#include "../firmware/esp32c3/main/idle_painter.hpp"
#include <cassert>
#include <cstdio>
#include <type_traits>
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

// An exclusive, fictional awake sink. No production bus supplies this token.
struct IdleBus : Bus {
    uint32_t epoch=1;
    int retireAfter=0,writes=0,bytes=0;
    uint32_t idleEpoch() const { return retireAfter && calls>=retireAfter ? 0 : epoch; }
    bool select(bool active) {
        assert(!active || idleEpoch());
        return Bus::select(active);
    }
    bool data(bool active) {
        assert(idleEpoch());
        return Bus::data(active);
    }
    bool write(const uint8_t* p,size_t n) {
        assert(idleEpoch());
        if (payload && commands.back()[0]==0x2c)
            assert(n%4==0 && reinterpret_cast<uintptr_t>(p)%4==0);
        ++writes;
        bytes+=int(n);
        return Bus::write(p,n);
    }
    void clearTrace() {
        assert(!failed && !selected && !closed && !resets && delays.empty());
        writes=bytes=calls=0;
        commands.clear();
    }
};
using Painter=vox::IdlePainter<IdleBus>;
static_assert(sizeof(Painter)<=3900 && !std::is_copy_constructible_v<Painter>);

// Host-only panel memory. Decode inclusive DCS addresses independently of
// the painter and compare the entire retained panel, not just written bytes.
struct Memory : Reference {
    int replay(const IdleBus& bus,bool full) {
        assert(!bus.failed && !bus.selected && bus.commands.size()%3==0);
        bool seen[240][240]{};
        int bytes=0,writes=0,erased=0;
        for (size_t j=0;j<bus.commands.size();j+=3) {
            const auto &x=bus.commands[j], &y=bus.commands[j+1], &z=bus.commands[j+2];
            assert(x.size()==5 && x[0]==0x2a && y.size()==5 && y[0]==0x2b);
            assert(!x[1] && !x[3] && !y[1] && !y[3]);
            int l=x[2],r=x[4],top=y[2],bottom=y[4];
            assert(l<=r && r<240 && top<=bottom && bottom<240);
            if (full) assert(l==0 && r==239 && top==8*int(j/3) && bottom==top+7);
            else assert(((l>=57 && r<=106) || (l>=135 && r<=184)) && top>=75 && bottom<=145);
            int size=2*(r-l+1)*(bottom-top+1);
            assert(size<=3840 && int(z.size())==1+size && z[0]==0x2c);
            bytes+=11+size;
            writes+=5+(size+63)/64;
            size_t k=1;
            for (int v=top;v<=bottom;++v) for (int u=l;u<=r;++u) {
                assert(!seen[v][u]);
                seen[v][u]=true;
                auto& old=pixels[v][u];
                auto color=vox::Color(z[k]*256+z[k+1]);
                k+=2;
                if (old==vox::aqua && color!=vox::aqua) ++erased;
                old=color;
            }
        }
        assert(bytes==bus.bytes && writes==bus.writes);
        assert(full ? bus.commands.size()==90 && bytes==115530 && writes==1950 :
                      bus.commands.size()<=12 && bytes<=14244);
        return erased;
    }
    int difference(uint32_t ms) const {
        Reference expected{};
        vox::face(expected,vox::State::Idle,ms);
        int count=0;
        for (int y=0;y<240;++y) for (int x=0;x<240;++x)
            count+=pixels[y][x]!=expected.pixels[y][x];
        return count;
    }
};

void motion() {
    IdleBus bus;
    Painter painter(bus);
    Memory panel{};
    int bytes=0,writes=0,unchanged=0,erased=0;
    for (uint32_t t=0;t<=4000;t+=50) {
        bus.clearTrace();
        assert(painter.draw(t));
        erased+=panel.replay(bus,t==0);
        assert(!panel.difference(t));
        if (t==0) {
            Bus stock;
            vox::GC9A01<Bus> once(stock);
            assert(once.showOnce());
            assert(std::equal(bus.commands.begin(),bus.commands.end(),stock.commands.begin()+6));
        } else {
            bytes+=bus.bytes;
            writes+=bus.writes;
            if (!bus.bytes) ++unchanged;
        }
    }
    assert(bytes==319312 && writes==5654 && unchanged==47 && erased==7300);
    // Drop intermediate poses (including an entire blink), cross both clocks,
    // repeat a pose, and wrap the input counter. Never commit skipped samples.
    for (uint32_t t:std::vector<uint32_t>{0,1000,3550,63550,3550,3670,4600,7550,8200,8200,
                                         3350,3750,3899,3900,59999,60000,UINT32_MAX,0}) {
        bus.clearTrace();
        assert(painter.draw(t));
        panel.replay(bus,false);
        assert(!panel.difference(t));
        if (t==63550) assert(bus.bytes==9692);
    }
    std::printf("PASS: idle seed + 80 samples: %d bytes, %d writes, %d unchanged, %d erased; skips and wrap\n",
                bytes,writes,unchanged,erased);
}

void continuity() {
    IdleBus bus;
    bus.epoch=0;
    Painter unknown(bus);
    bus.epoch=1;
    assert(!unknown.draw(0) && !bus.calls);
    Painter owner(bus);
    assert(owner.draw(0));
    bus.clearTrace();
    ++bus.epoch; // retire before an external scene write
    Memory listening{};
    vox::face(listening,vox::State::Listening,50);
    assert(!owner.draw(0) && !owner.draw(50) && !bus.calls);

    // Counterfactual: force the same valid idle patch onto a Listening base.
    IdleBus other;
    Painter uninterrupted(other);
    assert(uninterrupted.draw(0));
    other.clearTrace();
    assert(uninterrupted.draw(50));
    listening.replay(other,false);
    assert(listening.difference(50)==4773 && listening.pixels[30][120]==vox::rose &&
           listening.pixels[2][120]==vox::aqua);
    Painter fresh(bus);
    assert(fresh.draw(50));
    listening.replay(bus,true);
    assert(!listening.difference(50));
    bus.clearTrace();
    fresh.invalidate(); // e.g. sleep, reset, mapping change or uncertain cleanup
    assert(!fresh.draw(50) && !fresh.draw(1000) && !bus.calls);
    Painter lost(bus);
    assert(lost.draw(0));
    bus.clearTrace();
    bus.epoch=0;
    assert(!lost.draw(1000));
    bus.epoch=2; // even a faulty owner restoring the old token cannot revive it
    assert(!lost.draw(1000) && !bus.calls);
    std::puts("PASS: stale Listening, fresh seed and terminal invalidation");
}

// An adversarial sink calls back while the painter samples continuity.
void interrupt() {
    struct Interrupt : IdleBus {
        vox::IdlePainter<Interrupt>* target=nullptr;
        int at=0;
        uint32_t idleEpoch() {
            if (target && calls==at) {
                auto p=target;
                target=nullptr;
                if (!at) assert(!p->draw(50));
                else p->invalidate();
            }
            return epoch;
        }
    };
    for (int at:{0,2}) { // first observation; after CS and D/C, before opcode
        Interrupt bus;
        vox::IdlePainter<Interrupt> painter(bus);
        bus.at=at;
        bus.target=&painter;
        assert(!painter.draw(0) && !painter.draw(50));
        assert(!bus.target && !bus.selected && !bus.writes);
        assert(bus.calls==(at ? 3 : 0)); // at most release CS
    }
}

void idleFaults(bool seed,uint32_t from,uint32_t to,int expected) {
    for (int fault=0;fault<=expected;++fault) {
        for (bool retire:{false,true}) {
            IdleBus bus;
            Painter painter(bus);
            if (!seed) {
                assert(painter.draw(from));
                bus.clearTrace();
            }
            if (retire) bus.retireAfter=fault;
            else bus.fail=fault;
            assert(painter.draw(to)==!fault && !bus.selected);
            if (!fault) {
                assert(bus.calls==expected);
                continue;
            }
            assert(bus.failed!=retire);
            assert(bus.calls==fault || (retire && bus.calls==fault+1)); // CS release only
            int calls=bus.calls;
            bus.retireAfter=0;
            assert(!painter.draw(to) && !painter.draw(from) && !painter.draw(to+50));
            assert(bus.calls==calls);
        }
    }
    std::printf("PASS: %d idle %s bus faults and %d continuity losses\n",
                expected,seed ? "seed" : "update",expected);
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
    motion();
    continuity();
    interrupt();
    idleFaults(true,0,0,2310);
    idleFaults(false,3670,4600,274);
    idleFaults(false,3430,3550,220);
}
