#pragma once
#include "../firmware/audio/playback16.hpp"
#include <cassert>

struct BusProbe final : vox::Playback16 {
    std::array<int,320> samples{};
    unsigned blocks=0,tails=0;
    int peak=0,tailPeak=0;
    bool busy=false;
    bool drained() const override { return !busy; }
    void writeBus(const vox::Stereo16Bus& block,unsigned frames) override {
        assert(frames==320 || frames==42);
        const bool tail=frames==42;
        if(tail) ++tails;
        else ++blocks;
        int level=0;
        for(unsigned i=0;i<frames;++i) {
            assert(block[i][0]==block[i][1] && !(block[i][0]&0xffffu));
            int raw=int(block[i][0]>>16);
            samples[i]=raw>=32768 ? raw-65536 : raw;
            level=std::max(level,samples[i]<0 ? -samples[i] : samples[i]);
        }
        if(tail) tailPeak=level;
        peak=tail ? 0 : level;
    }
    void flushBus() override {
        peak=0;
        samples.fill(0);
    }
};
