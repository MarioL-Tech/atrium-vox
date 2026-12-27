#include "../firmware/esp32c3/main/gc9a01.hpp"
#include "../firmware/esp32c3/main/idle_painter.hpp"
#include "../firmware/esp32c3/main/display_window.hpp"
#include <cassert>
#include <cstdio>
#include <future>
#include <thread>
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

void pacing(const Bus&);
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
    pacing(pattern);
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

struct Timer {
    static constexpr int64_t start=2450000, end=start+2000000;
    int64_t us=start,quantum=1000;
    int64_t nowUs() const { return us; }
    int64_t tickUs() const { return quantum; }
};

struct TimedBus : IdleBus {
    Timer timer;
    std::vector<int64_t> wake;
    std::vector<int> writeEnds,byteEnds;
    int pixels=0,opens=0;
    int phase=0,seedLag=0,firstWake=0;
    enum Fault { None, ClockLost, Backward, ShortReset, EarlyLoss, Expire,
                 NoRoom, Retire, Interrupt, LateWake, Tail, Close,
                 OffLate, SleepEdge, SleepFits, ShortInit, ShortSleep, WakeLoss } fault=None;
    std::promise<void>* atClose=nullptr;
    std::future<void>* resume=nullptr;

    uint32_t exclusiveEpoch() const { return epoch; }
    bool open() { ++opens;return Bus::open(); }
    void delayMs(unsigned ms) {
        Bus::delayMs(ms);
        const auto q=timer.quantum;
        if (q==1000) timer.us+=1000*ms; // original exact-delay control
        else {
            // C3 delayMs: floor to ticks, then add one to the current tick.
            timer.us=(timer.us/q+ms*1000/q+1)*q;
        }
        if (delays.size()==1 && fault==ShortReset) --timer.us;
        if (delays.size()==4 && fault==ShortInit) --timer.us;
        if (fault==ShortSleep && !commands.empty() && commands.back()[0]==0x10) --timer.us;
        if (delays.size()==4 && fault==EarlyLoss) ++epoch;
        if (delays.size()==6 && fault==WakeLoss) ++epoch;
        if (delays.size()==6 && firstWake) timer.us=Timer::start+phase+firstWake;
        if (delays.size()==6 && fault==LateWake) timer.us=Timer::end;
        wake.push_back(timer.us);
        writeEnds.push_back(writes);
        byteEnds.push_back(bytes);
    }
    bool data(bool active) {
        bool ok=IdleBus::data(active);
        if (fault==NoRoom && active && commands.back()[0]==0x2c)
            timer.us=Timer::end-200000-128;
        if (!active && !commands.empty() && commands.back()[0]==0x28) {
            if (fault==SleepEdge) timer.us=Timer::end-150002;
            if (fault==SleepFits) timer.us=Timer::end-150003;
        }
        return ok;
    }
    bool write(const uint8_t* p,size_t n) {
        assert(timer.us>=Timer::start+phase && timer.us+2*int64_t(n)<Timer::end+phase);
        const bool pixel=payload && commands.back()[0]==0x2c;
        if (pixel) {
            assert(timer.us+2*int64_t(n)<Timer::end+phase-200000);
            ++pixels;
            if (pixels==1802 && fault==Interrupt) fail=calls+1;
        }
        if (!payload && *p==0x28 && fault==Tail) fail=calls+1;
        if (!IdleBus::write(p,n)) return false;
        timer.us+=2*int64_t(n);
        if (!payload && *p==0x28 && fault==OffLate) timer.us=Timer::end-150000;
        if (pixel && pixels==1) {
            timer.us+=seedLag;
            if (fault==ClockLost) timer.us=-1;
            if (fault==Backward) timer.us=Timer::start;
            if (fault==Expire) timer.us=Timer::end;
            if (fault==Retire) ++epoch;
        }
        return true;
    }
    bool close() {
        if (atClose) {
            atClose->set_value();
            resume->wait();
        }
        return Bus::close() && fault!=Close;
    }
};
using Window=vox::DisplayWindow<TimedBus,Timer>;
static_assert(sizeof(Window)<4096);

void series(const Bus& pattern,int tick,int phase=0,int seedLag=0,int firstWake=0){
    TimedBus b;
    b.phase=phase;
    b.seedLag=seedLag;
    b.firstWake=firstWake;
    b.timer.quantum=tick;
    const auto start=b.timer.us=Timer::start+phase;
    Window owner(b,b.timer);
    assert(!b.calls && !b.opens);
    assert(owner.display(1,start));
    assert(!owner.display(1,b.timer.us) && b.opens==1 && b.closed==1 && !b.selected && !b.on);
    assert(b.resets==2 && b.timer.us<Timer::end+phase);
    assert(std::equal(pattern.commands.begin(),pattern.commands.begin()+49,b.commands.begin()));
    assert(std::equal(pattern.delays.begin(),pattern.delays.begin()+5,b.delays.begin()));
    assert(std::equal(pattern.waitAfter.begin(),pattern.waitAfter.begin()+5,b.waitAfter.begin()));
    assert(b.byteEnds[4]==174 && b.delays.back()==150 && b.waitAfter.back()==b.commands.size());
    assert(std::equal(pattern.commands.end()-2,pattern.commands.end(),b.commands.end()-2));
    assert(b.wake.back()-b.wake[b.wake.size()-2]>=
           150000+2*(b.byteEnds.back()-b.byteEnds[b.byteEnds.size()-2]));
    if (tick==10000 && !firstWake && seedLag<10000) {
        const auto done=b.wake[4]-start+231060+seedLag;
        assert(done==(phase ? 771000 : 771060));
        assert(b.delays[5]==30 && b.wake[5]-start==(phase ? 802000 : 810000));
        assert(b.wake[5]-start-done==(phase ? 31000 : 38940));
    }

    Memory panel{};
    int frames=0,changed=0;
    bool blink=false,left=false,right=false;
    // Each gap ends one sample, even when two poses have identical pixels.
    for (size_t i=4;i+1<b.wake.size();++i) {
        const bool final=i+2==b.wake.size();
        IdleBus trace;
        trace.commands.assign(b.commands.begin()+b.waitAfter[i],
                              b.commands.begin()+b.waitAfter[i+1]-(final ? 2 : 0));
        trace.bytes=b.byteEnds[i+1]-b.byteEnds[i]-(final ? 2 : 0);
        trace.writes=b.writeEnds[i+1]-b.writeEnds[i]-(final ? 2 : 0);
        panel.replay(trace,frames==0);
        assert(!panel.difference(uint32_t(b.wake[i]/1000)));
        if (frames && trace.bytes) ++changed;
        if (frames) {
            // Every wake must skip all slots crossed during the previous write.
            const int64_t elapsed=b.wake[i-1]-start;
            int64_t done=elapsed+2*(b.byteEnds[i]-b.byteEnds[i-1]);
            if (frames==1) done+=seedLag;
            const auto target=(done/50000+1)*50000;
            assert(b.delays[i]*1000==((target-done+tick-1)/tick)*tick);
            const auto actual=b.wake[i]-start;
            assert(actual>=target);
            if (frames==1 && firstWake) assert(actual==firstWake);
            else assert(actual<target+50000);
        }
        int lo=240,hi=0,top=240,bottom=0;
        for (int y=0;y<240;++y) for (int x=0;x<120;++x) if (panel.pixels[y][x]==vox::aqua) {
            lo=std::min(lo,x);hi=std::max(hi,x);
            top=std::min(top,y);bottom=std::max(bottom,y);
        }
        left|=lo+hi<=152;
        right|=lo+hi>=168 && bottom-top==66;
        blink|=bottom-top==8;
        ++frames;
    }
    assert(left && right && blink && changed>0);
    if (tick==10000) {
        assert(frames==(seedLag==160000 ? 18 : firstWake==920000 ? 19 : 21));
        assert(changed==(phase ? 15 : 16));
    }
    std::printf("PASS: tick/phase/lag/wake %d/%d/%d/%d us: %d poses, %d changed, %d bytes, %lld us modeled\n",
                tick,phase,seedLag,firstWake,frames,changed,b.bytes,static_cast<long long>(b.timer.us-start));
}

void pacing(const Bus& pattern){
    series(pattern,1000);
    series(pattern,1000,0,160000);
    series(pattern,10000);
    series(pattern,10000,8000,7940);
    series(pattern,2000);
    series(pattern,5000);
    series(pattern,10000,0,160000);
    series(pattern,10000,0,0,800000); // exactly due, less than the rounded delay
    series(pattern,10000,0,0,920000); // two missed slots, no catch-up
}

void tickCutoffs(){
    for (int tick:{-1000,0,500,1500,3000,4000,20000,1000000000}) {
        TimedBus b;
        b.timer.quantum=tick;
        Window owner(b,b.timer);
        assert(!owner.display(1,Timer::start));
        b.timer.quantum=10000;
        assert(!owner.display(1,Timer::start) && !b.opens && !b.calls && b.delays.empty());
        assert(!owner.upload([]{assert(false);}));
    }
    // The slot is due at +800 ms. An early wake must not retry or issue
    // a patch or tail. A valid but very late wake may only retire cleanly.
    for (int wake:{792000,799999,810000,1771512,1800000}) {
        TimedBus b;
        b.timer.quantum=10000;
        b.firstWake=wake;
        if (wake==810000) b.fault=TimedBus::WakeLoss;
        Window owner(b,b.timer);
        const bool clean=wake==1771512; // motion minus the patch floor
        assert(owner.display(1,Timer::start)==clean);
        assert(b.closed==1 && !b.selected && b.pixels==1800 && b.on!=clean);
        assert(b.delays[5]==30 && b.wake[5]==Timer::start+wake);
        assert(b.delays.size()==(clean ? 7u : 6u) && b.writes==2041+2*clean);
        if (clean) assert(b.commands.back()[0]==0x10 && b.delays.back()==150);
        else assert(!owner.upload([]{assert(false);}));
    }
    std::puts("PASS: invalid tick, early and revoked wakes, late retirement and hard motion limit");
}

void cutoffs(){
    tickCutoffs();
    for (auto handoff:std::vector<std::pair<uint32_t,int64_t>>{
            {0,0},{2,0},{1,1},{1,-50000},{1,-2000000},{1,-Timer::start-1}}) {
        TimedBus b;
        Window owner(b,b.timer);
        assert(!owner.display(handoff.first,Timer::start+handoff.second));
        assert(!owner.display(1,Timer::start));
        assert(!b.opens && !b.calls && b.delays.empty());
    }
    for (auto fault:{TimedBus::ClockLost,TimedBus::Backward,TimedBus::ShortReset,
                     TimedBus::ShortInit,TimedBus::ShortSleep,
                     TimedBus::EarlyLoss,TimedBus::Expire,TimedBus::NoRoom,TimedBus::Retire,
                     TimedBus::Interrupt,TimedBus::LateWake,TimedBus::Tail,TimedBus::Close}) {
        TimedBus b;
        b.fault=fault;
        Window owner(b,b.timer);
        assert(!owner.display(1,Timer::start));
        assert(b.opens==1 && b.closed==1 && !b.selected);
        if (fault==TimedBus::ShortReset) assert(!b.resets && !b.writes);
        else if (fault==TimedBus::EarlyLoss || fault==TimedBus::ShortInit)
            assert(b.commands.size()==48 && !b.on);
        else if (fault==TimedBus::ShortSleep) assert(!b.on && b.commands.back()[0]==0x10);
        else if (fault==TimedBus::NoRoom) assert(!b.pixels && b.on);
        else if (fault==TimedBus::Interrupt) assert(b.pixels==1802 && b.failed && b.on);
        else if (fault==TimedBus::LateWake) assert(b.pixels==1800 && b.on);
        else if (fault==TimedBus::Tail) assert(b.on && b.failed);
        else if (fault==TimedBus::Close) assert(!b.on);
        else assert(b.pixels==1 && b.on);
        int calls=b.calls;
        b.timer.us=Timer::start;
        assert(!owner.display(b.epoch,Timer::start) && calls==b.calls);
        assert(!owner.upload([]{assert(false);}));
    }
    std::puts("PASS: stale handoffs, failed clock, epoch loss, FIFO limits, interrupted patch and cleanup");
}

void lateTail(){
    for (auto fault:{TimedBus::OffLate,TimedBus::SleepEdge,TimedBus::SleepFits}){
        TimedBus b;
        b.fault=fault;
        Window owner(b,b.timer);
        bool fits=fault==TimedBus::SleepFits;
        assert(owner.display(1,Timer::start)==fits);
        assert(!b.on && b.closed==1 && !b.selected);
        assert(b.commands.back()[0]==(fits ? 0x10 : 0x28));
        if (fits) assert(b.delays.back()==150 && b.timer.us==Timer::end-1);
        assert(!owner.display(1,b.timer.us));
    }
    std::puts("PASS: delayed off, sleep issue at the exact reserve and one microsecond earlier");
}

void contention(){
    for (bool uploadFirst:{false,true}){
        TimedBus b;
        Window owner(b,b.timer);
        std::promise<void> entered,release;
        auto wait=release.get_future();
        int selections=0,contenders=0;
        bool staged=false;
        if (!uploadFirst) {
            b.atClose=&entered;
            b.resume=&wait;
        }
        std::thread first([&]{
            if (uploadFirst) assert(owner.upload([&]{
                ++selections;
                entered.set_value(); // selection succeeded; reply held
                wait.wait();
                staged=true; // assume a lost reply; no transport or receipt test
            }));
            else assert(owner.display(1,Timer::start));
        });
        entered.get_future().wait();
        auto contender=[&]{++contenders;};
        assert(!staged && selections==int(uploadFirst));
        assert(!owner.upload(contender) && !owner.display(1,Timer::start));
        release.set_value();
        first.join();
        assert(!owner.display(1,Timer::start));
        assert(staged==uploadFirst && selections==int(uploadFirst));
        assert(b.opens==int(!uploadFirst) && !contenders);
        assert(owner.upload(contender)==!uploadFirst);
        assert(!owner.upload(contender) && contenders==int(!uploadFirst));
    }
    std::printf("PASS: exclusion through cleanup and held selection, zero contenders (%zu-byte host runner)\n",
                sizeof(Window));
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
    cutoffs();
    lateTail();
    contention();
}
