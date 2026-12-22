#pragma once
#include "output.hpp"
#include "bus16.hpp"
#include <algorithm>

namespace vox {
// 24 kHz mono to 16 kHz, preserving time across 20 ms blocks. No hardware
// access. The caller must copy the slots before returning from writeBus.
class Playback16 : public Sink {
    // Two fractional-delay low-pass filters. For i=0..63, x=i-center,
    // center=31.5 or 31, use sin(7*pi*x/12)/(pi*x) (limit 7/12 at 0)
    // times .42+.5*cos(t)+.08*cos(2*t), t=pi*x/31.5, zero outside
    // |x|<=31.5. Normalize each phase to Q14 unity, round and correct
    // the center tap(s) for exact DC gain. Delay: 31.5/24000 seconds.
    inline static constexpr int16_t taps[2][64]={
        {
            0,0,0,1,0,-5,3,9,-12,-8,28,-5,-44,37,47,-89,
            -15,144,-68,-171,206,120,-374,59,509,-410,-510,985,185,-2016,1318,8268,
            8268,1318,-2016,185,985,-510,-410,509,59,-374,120,206,-171,-68,144,-15,
            -89,47,37,-44,-5,28,-8,-12,9,3,-5,0,1,0,0,0
        },
        {
            0,0,0,2,-3,-3,9,0,-17,12,23,-36,-14,69,-22,-92,
            93,80,-189,0,275,-172,-293,433,158,-750,244,1058,-1185,-1283,5017,9556,
            5017,-1283,-1185,1058,244,-750,158,433,-293,-172,275,0,-189,80,93,-92,
            -22,69,-14,-36,23,12,-17,0,9,-3,-3,2,0,0,0,0
        }
    };
    std::array<int16_t,64> history{};
    unsigned head=0;
    Stereo16Bus slots{};

    void reset() {
        history.fill(0);
        head=0;
        slots={};
    }

    void push(int16_t sample) {
        head=(head+63)&63;
        history[head]=sample;
    }
    uint32_t slot(unsigned phase) const {
        // Largest sum of absolute coefficients is 32620: full-scale
        // samples and signed rounding fit a 32-bit accumulator.
        int32_t sum=0;
        for(unsigned i=0;i<64;++i)
            sum+=int32_t(history[(head+i)&63])*taps[phase][i];
        auto rounded=(sum+(sum<0 ? -8192 : 8192))/16384;
        return uint32_t(std::clamp<int32_t>(rounded,-32768,32767))<<16;
    }
protected:
    // The final span is shorter. Only the valid prefix may be copied.
    virtual void writeBus(const Stereo16Bus& block,unsigned frames)=0;
    virtual void flushBus()=0;
public:
    void play(const Block& block) final {
        static_assert(std::tuple_size<Block>::value*2==std::tuple_size<Stereo16Bus>::value*3);
        for(unsigned i=0,j=0;i<block.size();i+=3) {
            for(unsigned phase=0;phase<2;++phase) {
                push(block[i+phase]);
                slots[j++].fill(slot(phase));
            }
            push(block[i+2]);
        }
        writeBus(slots,slots.size());
    }
    void finish() final {
        // Feed 63 zeros to drain the 64-tap FIR. Do not append a full
        // silent block or let one utterance bleed into the next.
        for(unsigned j=0;j<42;++j) {
            push(0);
            slots[j].fill(slot(j&1));
            if(j&1) push(0);
        }
        writeBus(slots,42);
        reset();
    }
    void silence() final {
        flushBus();
        reset();
    }
};
}
