#pragma once
#include "bus16.hpp"
#include <algorithm>

namespace vox {
using CaptureBlock = std::array<uint8_t,640>; // 320 mono PCM16LE samples

// Signed 24-bit slot, ignoring the unused low byte. Ties away from zero.
inline int32_t slot16(uint32_t word) {
    const int32_t raw=int32_t(word>>8);
    const int32_t sample=raw>=0x800000 ? raw-0x1000000 : raw;
    return std::min<int32_t>(32767,(sample+(sample<0 ? -128 : 128))/256);
}

// Common clock only. Configuration comes from the local board integration,
// never from a network event. No calibration has been established by default.
class Dual16 {
public:
    struct Calibration {
        unsigned spacingMm=0;
        int rightSkew=0; // measured broadside lag, in whole samples
        unsigned rightGainQ12=0;
        bool invertRight=false;
        bool verified=false;
    };
    enum class Path { Idle, Aligned, LeftOnly, RightOnly, Quiet, Uncertain, Inverted, Outside };
    struct Estimate {
        Path path=Path::Idle;
        int delay=0; // after skew removal; positive = left arrived first
        unsigned score=0; // peak similarity per mille, not probability
    };
    static constexpr int latency=6; // maximum acoustic lag 4 plus slot skew 2
private:
    const Calibration settings;
    bool claimed=false;
    Estimate estimate{};
    int16_t tail[2][2*latency]{};

    int32_t sample(const Stereo16Bus& input,int i,int side) const {
        if(i<0) return tail[side][2*latency+i];
        auto x=slot16(input[i][side]);
        if(!side) return x;
        if(settings.invertRight) x=-x;
        return (x*int32_t(settings.rightGainQ12)+(x<0 ? -2048 : 2048))/4096;
    }
    void clear(int side) {
        volatile int16_t* p=tail[side];
        for(int i=0;i<2*latency;++i) p[i]=0;
    }
    // Compare the same 306 left samples at 15 possible offsets. One extra
    // bin at each end vetoes a peak just outside the supported aperture.
    Estimate locate(const Stereo16Bus& input,int meanL,int meanR) const {
        int peak=0,second=0,lag=0;
        bool inverted=false;
        constexpr int guard=latency+1;
        for(int d=-guard;d<=guard;++d) {
            int64_t cross=0,power=0;
            for(int i=guard;i<320-guard;++i) {
                // Both rails and corrected overflow have already been excluded.
                int l=sample(input,i,0)/16-meanL;
                int r=sample(input,i+d,1)/16-meanR;
                cross+=l*r;
                power+=l*l+r*r;
            }
            int q=power ? int(2000*(cross<0 ? -cross : cross)/power) : 0;
            if(q>peak) {
                second=peak;
                peak=q;
                lag=d;
                inverted=cross<0;
            } else second=std::max(second,q);
        }
        if(peak<550 || peak-second<25) return {Path::Uncertain};
        if(inverted) return {Path::Inverted};
        int delta=lag-settings.rightSkew;
        int bound=int((settings.spacingMm*16+171)/343);
        if(delta < -bound || delta>bound) return {Path::Outside};
        return {Path::Aligned,delta,unsigned(peak)};
    }

    void render(const Stereo16Bus& input,CaptureBlock& out,Estimate selection,int count) const {
        const int offset=settings.rightSkew+selection.delay;
        for(int i=0;i<count;++i) {
            int32_t value=sample(input,i-latency,0);
            if(selection.path==Path::Aligned || selection.path==Path::RightOnly) {
                int32_t right=sample(input,i-latency+offset,1);
                value=selection.path==Path::Aligned ? (value+right)/2 : right;
            }
            out[2*i]=uint8_t(value);
            out[2*i+1]=uint8_t(uint16_t(value)>>8);
        }
    }

    friend class Capture16;
    bool process(const Stereo16Bus& input,CaptureBlock& out) {
        if(!valid()) return false;
        int sums[2]{},low[2]{65536,65536},high[2]{-65536,-65536};
        bool clipped[2]{};
        for(int i=0;i<320;++i) for(int s=0;s<2;++s) {
            int raw=slot16(input[i][s]),v=sample(input,i,s);
            clipped[s]|=raw<=-32768 || raw>=32767 || v<=-32768 || v>=32767;
            sums[s]+=v/16;
            low[s]=std::min(low[s],v);
            high[s]=std::max(high[s],v);
        }
        bool good[2]{};
        for(int s=0;s<2;++s)
            good[s]=!clipped[s] && high[s]!=low[s];
        if(!good[0] && !good[1]) {
            if(low[0] || low[1] || high[0] || high[1]) return false;
            // An admitted zero block is not a stop event. Complete the
            // six delayed samples once using the previous spatial decision.
            // Cancellation instead resets both tails without rendering.
            out.fill(0);
            render(input,out,estimate,latency);
            reset();
            estimate={Path::Quiet};
            return true;
        }
        for(int s=0;s<2;++s) if(!good[s]) clear(s);
        if(!good[0]) estimate={Path::RightOnly};
        else if(!good[1]) estimate={Path::LeftOnly};
        else if(std::min(high[0]-low[0],high[1]-low[1])<256) estimate={Path::Uncertain};
        else estimate=locate(input,sums[0]/320,sums[1]/320);
        // Keep a fixed left timeline even when the peak changes. No
        // lookahead beyond this block, no packet padding or extra end frame.
        render(input,out,estimate,320);
        for(int s=0;s<2;++s) if(good[s])
            for(int i=0;i<2*latency;++i) tail[s][i]=int16_t(sample(input,320-2*latency+i,s));
        return true;
    }
    void reset() { clear(0); clear(1); estimate={}; }
public:
    explicit Dual16(Calibration c):settings(c) {}
    Dual16(const Dual16&)=delete;
    ~Dual16() { reset(); }
    bool valid() const {
        return settings.verified && settings.spacingMm>=1 && settings.spacingMm<=80 &&
               settings.rightSkew>=-2 && settings.rightSkew<=2 &&
               settings.rightGainQ12>=2048 && settings.rightGainQ12<=8192;
    }
    Estimate last() const { return estimate; }
};
}
