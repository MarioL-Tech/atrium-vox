#include "../firmware/communication/mock.hpp"
#include "../firmware/display/face.hpp"
#include "bus_probe.hpp"
#include <cassert>
#include <cstdio>
#include <chrono>
#include <random>

using namespace vox;

struct Probe : CapturePort {
    bool grant=true,acceptStart=true,acceptFrame=true,acceptEnd=true;
    unsigned starts=0,frames=0,ends=0,aborts=0;
    CaptureBlock received{}; // synthetic data only
    bool allowed() const override { return grant; }
    bool begin() override { ++starts; frames=0; return acceptStart; }
    bool frame(uint32_t n,const CaptureBlock& pcm) override {
        assert(n==frames++);
        received=pcm;
        return acceptFrame;
    }
    bool finish(uint32_t n) override {
        assert(n==frames && frames);
        ++ends;
        return acceptEnd;
    }
    void abort() override { ++aborts; }
};

struct Display {
    Color dot=0,rim=0;
    void span(int x,int y,int n,Color c) {
        if(y==30 && x<=120 && x+n>120) dot=c;
        if(y==2 && x<=120 && x+n>120) rim=c;
    }
};

static void samples(MicSlot slot) {
    Probe port;
    Capture16 mic(port,slot);
    Mock relay;
    Meter sink;
    Vox d(relay,sink,&mic);
    d.link(true);
    d.mute(false);
    d.bedtime();
    d.tick(Companion::fadeMs);
    assert(!d.screenOn());
    d.talk(true);
    auto id=mic.press();
    Stereo16Bus data{};
    assert(id && !mic.ready() && d.state()==State::Listening && d.screenOn());
    assert(!d.micFrame(id,0,data) && !port.starts);
    Display display;
    render(display,d,Companion::fadeMs+10,0);
    assert(display.dot==rose && !mic.ready());
    assert(d.indicator(id,true) && d.indicator(id,true) && port.starts==1);
    assert(mic.ready());
    constexpr uint32_t values[]={0x000000ff,0x00007fff,0x00008000,0x7fffffff,
                                 0x80000000,0xffff80ff,0xffff8100,0x12340000};
    constexpr int expected[]={0,0,1,32767,-32768,-1,0,0x1234};
    for(unsigned i=0;i<data.size();++i) {
        data[i].fill(0x444444ff);
        data[i][unsigned(slot)]=values[i%8];
    }
    assert(d.micFrame(id,0,data));
    assert(!d.micFrame(id,0,data) && port.frames==1);
    for(unsigned i=0;i<data.size();++i) {
        uint16_t x=uint16_t(expected[i%8]);
        assert(port.received[2*i]==(x&255) && port.received[2*i+1]==(x>>8));
    }
    assert(d.micFrame(id,1,data));
    d.talk(false);
    d.talk(false);
    assert(!mic.ready() && !mic.press() && !d.screenOn());
    assert(port.ends==1 && !port.aborts && relay.submissions==1);
    assert(!d.micFrame(id,2,data) && !d.indicator(id,true));
}

static void failure(int mode) {
    Probe port;
    Capture16 mic(port,MicSlot::Left);
    Mock relay;
    Meter sink;
    Vox d(relay,sink,&mic);
    Stereo16Bus data{};
    d.link(true);
    d.talk(true); // muted at boot
    d.mute(false);
    d.talk(true);
    assert(!mic.press());
    d.talk(false);
    port.grant=false;
    d.talk(true);
    port.grant=true;
    assert(!mic.press());
    d.talk(false);
    d.talk(true);
    auto old=mic.press();
    d.talk(false); // release before display wake
    assert(!d.indicator(old,true) && !port.starts && !relay.submissions);
    d.talk(true);
    auto id=mic.press();
    assert(id && id!=old && !d.indicator(old,true));
    if(mode==0) port.acceptStart=false;
    assert(d.indicator(id,true)==(mode!=0));
    if(mode>0) {
        assert(!d.micFrame(old,0,data) && !d.indicator(old,false));
        assert(mic.ready());
        if(mode!=1) assert(d.micFrame(id,0,data));
        switch(mode) {
        case 1: break; // no complete block
        case 2: d.mute(true); d.mute(false); break;
        case 3: d.link(false); d.link(true); break;
        case 4: assert(!d.indicator(id,false)); break;
        case 5: assert(!d.micFrame(id,2,data)); break;
        case 6: port.acceptFrame=false; assert(!d.micFrame(id,1,data)); break;
        case 7: port.acceptEnd=false; break;
        case 8: port.grant=false; d.tick(20); port.grant=true; break;
        case 9: port.grant=false; break; // revoked just before release
        case 10: d.interrupt(); break;
        }
    }
    d.talk(true); // no restart while held
    d.talk(false);
    assert(!relay.submissions && !mic.press() && !mic.ready());
    assert(!d.micFrame(id,1,data) && !d.indicator(id,true));
    assert(port.aborts==unsigned(mode!=0) && port.starts==1);
    assert(port.ends==unsigned(mode==7));
}

static void speakerGuard(bool natural,uint32_t base) {
    Probe port;
    Capture16 mic(port,MicSlot::Left);
    Mock relay;
    BusProbe bus;
    Vox d(relay,bus,&mic);
    d.link(true);
    d.mute(false);
    d.talk(true);
    auto old=mic.press();
    assert(d.indicator(old,true) && d.micFrame(old,0,{}));
    d.talk(false);
    const auto turn=relay.lastTurn;
    Block tone{};
    for(unsigned i=0;i<tone.size();++i) tone[i]=(i/12)%2 ? 8000 : -8000;
    assert(d.frame(turn,0,tone,base));
    if(!natural) assert(d.frame(turn,1,tone,base));
    d.tick(base);
    assert(bus.peak && d.state()==State::Speaking);
    // Synthetic loopback of the speaker slots, not a room measurement.
    Stereo16Bus leak{};
    for(unsigned i=0;i<leak.size();++i) leak[i].fill(uint32_t(bus.samples[i])<<16);
    if(natural) d.finished(turn);
    d.talk(true);
    assert(!bus.peak && !d.pending() && relay.stops==unsigned(!natural));
    assert(d.state()==State::Settling && !mic.press() && !mic.ready());
    Display screen;
    render(screen,d,base,0);
    assert(screen.dot==ink && screen.rim==rgb(255,192,103));
    assert(!d.frame(turn,2,tone,base));
    d.tick(base+10);
    for(unsigned i=0;i<5;++i) {
        d.tick(base+10+i*20);
        assert(!d.indicator(old,true) && !d.indicator(0,true));
        assert(!d.micFrame(old,i,leak) && !d.micFrame(0,i,leak));
    }
    // A busy driver resets the timer even after an apparent drain.
    bus.busy=true;
    d.tick(base+110);
    d.tick(base+400);
    assert(!mic.press() && port.starts==1);
    bus.busy=false;
    d.tick(base+410);
    const uint32_t safe=base+410+Capture16::settleMs;
    d.tick(safe-1);
    assert(d.state()==State::Settling && !mic.press());
    d.tick(safe);
    auto fresh=mic.press();
    assert(fresh && fresh!=old && !mic.ready());
    render(screen,d,safe,0);
    assert(screen.dot==rose && screen.rim==aqua);
    assert(!d.micFrame(fresh,0,leak) && !d.indicator(old,true));
    assert(d.indicator(fresh,true) && d.micFrame(fresh,0,{}));
    assert(port.starts==2 && port.frames==1 && port.received==CaptureBlock{});
    d.talk(false);
    assert(relay.submissions==2);
}

static void cancelGuard(int mode) {
    Probe port;
    Capture16 mic(port,MicSlot::Right);
    Mock relay;
    BusProbe bus;
    Vox d(relay,bus,&mic);
    d.link(true);
    d.mute(false);
    bus.busy=true;
    d.talk(true);
    assert(d.state()==State::Settling);
    bus.busy=false;
    d.tick(100);
    switch(mode) {
    case 0: d.talk(false); break;
    case 1: d.mute(true); d.mute(false); break;
    case 2: d.link(false); d.link(true); break;
    case 3: port.grant=false; d.tick(101); port.grant=true; break;
    }
    d.talk(false);
    d.tick(120);
    assert(!port.starts && !relay.submissions && d.state()==State::Idle);
    d.talk(true);
    assert(d.state()==State::Settling);
    d.tick(100+Capture16::settleMs);
    auto id=mic.press();
    assert(d.indicator(id,true));
    if(mode==3) assert(d.micFrame(id,0,{}));
    bus.busy=true;
    if(mode!=3) assert(!d.micFrame(id,0,{}));
    d.talk(false);
    assert(!mic.ready() && port.aborts==1 && port.frames==unsigned(mode==3) && !relay.submissions);
}

using Path=Dual16::Path;

static int pcm(const CaptureBlock& b,int i) {
    int x=b[2*i]+256*b[2*i+1];
    return x>=32768 ? x-65536 : x;
}

static Stereo16Bus shifted(int lag,int sign=1) {
    std::mt19937 rng(309);
    int noise[336];
    for(auto& x:noise) x=2*(int(rng()%8000)-4000);
    Stereo16Bus bus;
    for(int i=0;i<320;++i)
        bus[i]={uint32_t(noise[i+8])<<16,uint32_t(sign*noise[i+8-lag])<<16};
    return bus;
}

static void dualTiming() {
    for(int skew:{-2,0,2}) for(int delay=-5;delay<=5;++delay) {
        Probe port;
        Dual16 pair({80,skew,8192,true,true});
        Capture16 mic(port,pair);
        Mock relay;
        Meter speaker;
        Vox d(relay,speaker,&mic);
        d.link(true);
        d.mute(false);
        d.talk(true);
        auto id=mic.press();
        int lag=skew+delay;
        auto bus=shifted(lag,-1);
        for(auto& x:bus) x[1]=uint32_t(slot16(x[1])/2)<<16;
        assert(!d.micFrame(id,0,bus) && pair.last().path==Path::Idle);
        assert(d.indicator(id,true));
        // Independent, known perturbations survive at half amplitude.
        bus[80][0]+=400u<<16;
        bus[180+lag][1]-=300u<<16;
        for(int n=0;n<2;++n) {
            assert(d.micFrame(id,n,bus));
            const auto peak=pair.last();
            if(std::abs(delay)>4) {
                assert(peak.path==Path::Outside);
                assert(pcm(port.received,86)==slot16(bus[80][0]));
                continue;
            }
            assert(peak.path==Path::Aligned && peak.delay==delay && peak.score>=990);
            for(int i=0;i<320;++i) {
                int j=i-6,k=j+lag;
                int left=n || j>=0 ? slot16(bus[(j+320)%320][0]) : 0;
                int right=n || k>=0 ? -2*slot16(bus[(k+320)%320][1]) : 0;
                assert(pcm(port.received,i)==(left+right)/2);
            }
        }
        d.talk(false);
        assert(port.ends==1 && pair.last().path==Path::Idle);
    }
}

static void dualSafety() {
    Probe port;
    Mock relay;
    Meter speaker;
    for(auto c:{Dual16::Calibration{}, {80,0,4096,false,false},{81,0,4096,false,true},
                {60,3,4096,false,true},{40,0,8193,false,true}}) {
        Dual16 bad(c);
        Capture16 mic(port,bad);
        Vox d(relay,speaker,&mic);
        d.link(true); d.mute(false); d.talk(true);
        assert(!mic.press() && !port.starts);
    }
    Dual16 pair({60,0,4096,false,true});
    Capture16 mic(port,pair),duplicate(port,pair);
    Vox other(relay,speaker,&duplicate);
    other.link(true); other.mute(false); other.talk(true);
    assert(!duplicate.press());
    Vox d(relay,speaker,&mic);
    d.link(true); d.mute(false); d.talk(true);
    auto id=mic.press();
    assert(d.indicator(id,true));
    auto check=[&](const Stereo16Bus& b,Path expected) {
        auto n=port.frames;
        assert(d.micFrame(id,n,b) && pair.last().path==expected);
        assert(!d.micFrame(id,n,b) && port.frames==n+1);
        if(expected!=Path::Aligned)
            for(int i=6;i<320;++i)
                assert(pcm(port.received,i)==slot16(b[i-6][expected==Path::RightOnly]));
    };
    check({},Path::Quiet);
    check(shifted(2,-1),Path::Inverted);
    auto periodic=shifted(0);
    for(int i=0;i<320;++i) periodic[i].fill(uint32_t(i%4<2 ? 2000 : -2000)<<16);
    check(periodic,Path::Uncertain);
    for(int s=0;s<2;++s) {
        auto bad=shifted(0);
        auto remaining=s ? Path::LeftOnly : Path::RightOnly;
        for(auto& x:bad) x[s]=0;
        check(bad,remaining);
        for(auto& x:bad) x[s]=123u<<16;
        check(bad,remaining);
        bad=shifted(0);
        bad[31][s]=s ? 0x7fffffffu : 0x80000000u;
        check(bad,remaining);
    }
    auto fresh=shifted(0);
    check(fresh,Path::Aligned);
    for(int fault=0;fault<6;++fault) {
        auto old=id;
        switch(fault) {
        case 0: d.mute(true); d.mute(false); break;
        case 1: d.interrupt(); break;
        case 2: assert(!d.indicator(id,false)); break;
        case 3: assert(!d.micFrame(id,port.frames+1,fresh)); break;
        case 4: port.grant=false; d.tick(100); port.grant=true; break;
        case 5: {
            auto bad=fresh;
            bad[0].fill(0x80000000u);
            assert(!d.micFrame(id,port.frames,bad));
        }}
        assert(!mic.press() && pair.last().path==Path::Idle && port.aborts==unsigned(fault+1));
        d.talk(false); d.talk(true);
        id=mic.press();
        assert(id!=old && d.indicator(id,true) && !d.micFrame(old,0,fresh));
        check(fresh,Path::Aligned);
        for(int i=0;i<6;++i) assert(!pcm(port.received,i));
    }
    const auto start=std::chrono::steady_clock::now();
    for(int i=0;i<1000;++i) assert(d.micFrame(id,port.frames,fresh));
    auto elapsed=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start);
    std::printf("PASS: dual aperture, fallback, clipping and retirement; pair %zu B; host %.2f us/block\n",
                sizeof(pair),elapsed.count()/1000);
}

int main() {
    dualTiming();
    dualSafety();
    speakerGuard(false,0);
    speakerGuard(true,UINT32_MAX-470);
    for(int i=0;i<4;++i) cancelGuard(i);
    std::puts("PASS: speaker drain, synthetic loopback guard, WAIT display, wrap and cancel");
    samples(MicSlot::Left);
    samples(MicSlot::Right);
    for(int i=0;i<=10;++i) failure(i);
    std::printf("PASS: synthetic stereo slots, PCM16LE, PTT visibility, stale events, mute and abort; gate %zu B\n",
                sizeof(Capture16));
}
