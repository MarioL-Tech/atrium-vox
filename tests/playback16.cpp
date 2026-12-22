#include "bus_probe.hpp"
#include "../firmware/communication/mock.hpp"
#include <cmath>
#include <cstdio>

using namespace vox;

// Compare a continuous sine across block boundaries, not just RMS level:
// dropping samples or resetting the filter each block must also fail.
static double error(int hz,bool pass) {
    constexpr double tau=6.283185307179586;
    BusProbe bus;
    Block input{};
    double sum=0;
    for(int b=0;b<5;++b) {
        for(int i=0;i<480;++i)
            input[i]=int16_t(std::lround(16000*std::sin(tau*hz*(b*480+i)/24000)));
        bus.play(input);
        if(!b) continue; // omit initial filter settling
        for(int i=0;i<320;++i) {
            double expected=pass ? std::sin(tau*hz*(b*320+i-21)/16000) : 0;
            double diff=bus.samples[i]/16000.0-expected;
            sum+=diff*diff;
        }
    }
    assert(bus.blocks==5);
    return std::sqrt(2*sum/(4*320));
}

int main() {
    static_assert(sizeof(Stereo16Bus)==2560);
    double pass=0,stop=0;
    for(int hz=100;hz<=6000;hz+=100) pass=std::max(pass,error(hz,true));
    pass=std::max(pass,error(937,true));
    for(int hz=8000;hz<12000;hz+=100) stop=std::max(stop,error(hz,false));
    assert(pass<0.003 && stop<0.003);

    BusProbe bus;
    Block block{};
    for(int level:{32767,-32768}) {
        bus.silence();
        block.fill(int16_t(level));
        bus.play(block);
        for(unsigned i=43;i<bus.samples.size();++i) assert(bus.samples[i]==level);
        // Initial step overshoot must saturate, never wrap polarity.
        for(unsigned i=21;i<43;++i) assert(bus.samples[i]*level>0);
    }
    bus.silence();
    block.fill(0);
    block.back()=30000;
    bus.play(block);
    bus.play(Block{});
    assert(bus.peak>10000); // the last sample contributes in the next block
    const auto reference=bus.samples;

    Mock adapter;
    Vox d(adapter,bus);
    d.link(true);
    d.mute(false);
    d.talk(true);
    d.talk(false);
    assert(d.frame(adapter.lastTurn,0,block,0));
    d.tick(0);
    d.finished(adapter.lastTurn);
    assert(bus.tails==1 && bus.tailPeak>10000);
    for(unsigned i=0;i<42;++i) assert(bus.samples[i]==reference[i]);
    d.finished(adapter.lastTurn);
    assert(bus.tails==1);
    for(int action=0;action<4;++action) {
        d.talk(true);
        d.talk(false);
        auto id=adapter.lastTurn;
        uint32_t now=action*100;
        block[0]=30000;
        assert(d.frame(id,0,block,now) && d.frame(id,1,block,now));
        d.tick(now+20);
        assert(bus.peak && d.pending()==1);
        switch(action) {
        case 0: d.interrupt(); break;
        case 1: d.link(false); d.link(true); break;
        case 2: d.mute(true); d.mute(false); break;
        case 3: d.tick(now+60); break; // expired block
        }
        assert(!d.pending() && !bus.peak && !d.frame(id,2,block,now+61));
        assert(bus.tails==unsigned(action+1)); // no drain on interruption
        d.talk(true);
        d.talk(false);
        assert(d.frame(adapter.lastTurn,0,Block{},now+62));
        d.tick(now+82);
        assert(!bus.peak); // no FIR history from the retired turn
        d.finished(adapter.lastTurn);
        assert(!bus.tailPeak && bus.tails==unsigned(action+2));
    }
    std::printf("PASS: synthetic 24→16 kHz, max relative pass error %.5f, stop residual %.5f, sink %zu B\n",
                pass,stop,sizeof(Playback16));
}
