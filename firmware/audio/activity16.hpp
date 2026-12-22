#pragma once
#include "capture16.hpp"
#include <algorithm>

namespace vox {
// Optional synthetic front end. Detect sustained band-limited activity,
// not words or speaker identity. Never starts capture on its own.
class Activity16 final : public CapturePort {
    CapturePort& target;
    // One context block and two attack blocks. No audio before PTT.
    std::array<CaptureBlock,3> pending{};
    unsigned first=0,count=0,attack=0,quiet=0;
    uint32_t received=0,sent=0;
    int32_t dc1=0,dc2=0;
    bool armed=false,streaming=false;

    static void wipe(CaptureBlock& b) {
        volatile uint8_t* p=b.data();
        for(unsigned i=0;i<b.size();++i) p[i]=0;
    }
    void reset() {
        for(auto& b:pending) wipe(b);
        first=count=attack=quiet=received=sent=0;
        dc1=dc2=0;
        armed=streaming=false;
    }
    // Subtract two successive 1/32 low-pass estimates (~81 Hz each).
    // Q8 states: full-scale steps and both differences fit in int32_t.
    static int32_t highpass(int32_t sample,int32_t& dc) {
        dc+=(sample-dc)/32;
        return sample-dc;
    }
    bool filter(const CaptureBlock& in,CaptureBlock& out) {
        uint64_t energy=0,difference=0;
        int polarity=0,previous=0;
        unsigned changes=0;
        for(unsigned i=0;i<in.size();i+=2) {
            int32_t raw=in[i]+256*int32_t(in[i+1]);
            if(raw>=32768) raw-=65536;
            if(!received && !i) dc1=raw*256;
            auto sample=highpass(highpass(raw*256,dc1),dc2);
            int32_t x=std::clamp<int32_t>(sample/256,-32768,32767);
            out[i]=uint8_t(x);
            out[i+1]=uint8_t(uint16_t(x)>>8);
            energy+=uint32_t(x*x);
            if(i) {
                uint32_t delta=uint32_t(x<previous ? previous-x : x-previous);
                difference+=delta*delta; // 65535 squared fits unsigned 32 bits
            }
            previous=x;
            // Hysteresis ignores small excursions around zero.
            int sign=x>96 ? 1 : x< -96 ? -1 : 0;
            if(sign) {
                if(polarity && polarity!=sign) ++changes;
                polarity=sign;
            }
        }
        // White hiss has roughly twice as much first-difference energy
        // as signal energy. Require a stronger low-frequency component.
        return energy>=320u*160*160 && changes>=4 && difference<energy;
    }
public:
    explicit Activity16(CapturePort& downstream):target(downstream) {}
    ~Activity16() { reset(); }
    Activity16(const Activity16&)=delete;
    bool allowed() const override { return target.allowed(); }
    bool sending() const { return streaming; }
    unsigned quietBlocks() const { return quiet; }
    bool begin() override {
        abort();
        armed=allowed();
        return armed;
    }
    bool frame(uint32_t seq,const CaptureBlock& pcm) override {
        if(!armed || !allowed() || seq!=received || received==UINT32_MAX) {
            abort();
            return false;
        }
        if(count==pending.size()) {
            first=(first+1)%pending.size();
            --count;
        }
        bool active=filter(pcm,pending[(first+count)%pending.size()]);
        if(streaming) quiet=active ? 0 : quiet+1;
        ++count;
        ++received;
        if(!streaming) {
            attack=active ? attack+1 : 0;
            if(attack<2) return true;
            if(!allowed() || !target.begin()) { abort(); return false; }
            streaming=true;
        }
        // Keep pauses after onset. Release, not silence, ends the turn.
        while(count) {
            if(!allowed() || !target.frame(sent,pending[first])) { abort(); return false; }
            wipe(pending[first]);
            ++sent;
            first=(first+1)%pending.size();
            --count;
        }
        return true;
    }
    bool finish(uint32_t n) override {
        if(!streaming || n!=received || !allowed() || !target.finish(sent)) {
            abort();
            return false;
        }
        reset();
        return true;
    }
    void abort() override {
        bool notify=streaming;
        reset();
        if(notify) target.abort();
    }
};
}
