// Independent synthetic profile check. No real calibration, file inputs,
// playback or production switch. The oracle knows the injected geometry.
#include "../firmware/audio/dual16.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <random>

using namespace vox;
using Profile=Dual16::Calibration;

namespace {
enum class Fault { None, Copy, Swap, Drift, Fractional, Inversion, Gain,
                   Echo, Rail, Missing, Unrelated };

// Three broadside trials interleaved with opposite endfire observations.
// Keep injection independent of the profile being evaluated: synthetic
// 60 mm aperture, measured integer lags -3/0/+3, right sensitivity 2/3,
// inverted, one extra sample of right path delay.
constexpr int arrivals[]={0,-3,3,0,3,-3,0};
Stereo16Bus generate(int trial,Fault fault) {
    std::mt19937 rng(831+trial);
    int wave[340];
    for(auto& x:wave) x=3*(int(rng()%4001)-2000);
    int delay=arrivals[trial]+1;
    Stereo16Bus data;
    for(int i=0;i<320;++i) {
        int j=i+10-delay;
        int left=wave[i+10],right=-2*wave[j]/3;
        switch(fault) {
        case Fault::None: break;
        case Fault::Copy: right=-2*wave[i+9]/3; break;
        case Fault::Swap: std::swap(left,right); break;
        case Fault::Drift: if(trial>=5) right=-2*wave[j-1]/3; break;
        case Fault::Fractional: right=(3*right-2*wave[j-1]/3)/4; break;
        case Fault::Inversion: right=-right; break;
        case Fault::Gain: right=right*3/4; break;
        case Fault::Echo: right+=wave[j-6]/3; break;
        case Fault::Rail: if(trial==2 && !i) right=32767; break;
        case Fault::Missing: if(trial==4) left=0; break;
        case Fault::Unrelated: right=wave[i]; break;
        }
        left+=int(rng()%31)-15;
        if(right!=32767) right+=int(rng()%31)-15;
        data[i]={uint32_t(left)<<16,uint32_t(right)<<16};
    }
    return data;
}

// Direct residual, no peak search or adaptive fit on the validation data.
// Test the declared correction rather than estimating from a single source.
bool matches(Profile p,Fault fault,bool broadsideOnly=false) {
    if(p.verified || p.spacingMm<1 || p.spacingMm>80 ||
       p.rightSkew < -2 || p.rightSkew>2 ||
       p.rightGainQ12<2048 || p.rightGainQ12>8192) return false;
    int maxLag=int(std::lround(16000.*p.spacingMm/343000.));
    if(maxLag<1) return false; // no independent directional check
    for(int t=0;t<7;++t) {
        if(broadsideOnly && arrivals[t]) continue;
        auto bus=generate(t,fault);
        for(auto& frame:bus) for(auto word:frame)
            if(std::abs(slot16(word))>=32767) return false;
        int offset=p.rightSkew+(arrivals[t]<0 ? -maxLag : arrivals[t] ? maxLag : 0);
        double energy=0,residual=0;
        for(int i=6;i<314;++i) {
            double left=slot16(bus[i][0]);
            double right=slot16(bus[i+offset][1])*(p.invertRight ? -1. : 1.)*p.rightGainQ12/4096;
            energy+=left*left;
            residual+=(left-right)*(left-right);
        }
        if(energy<308*500*500 || residual>energy*0.01) return false;
    }
    return true;
}
}

int main() {
    Profile proposed{60,1,6144,true,false};
    assert(matches(proposed,Fault::None));
    assert(!Dual16(proposed).valid()); // the test cannot authorize mixing
    assert(matches(proposed,Fault::Copy,true)); // broadside alone is insufficient
    for(auto fault:{Fault::Copy,Fault::Swap,Fault::Drift,Fault::Fractional,
                    Fault::Inversion,Fault::Gain,Fault::Echo,Fault::Rail,
                    Fault::Missing,Fault::Unrelated})
        assert(!matches(proposed,fault));
    for(auto bad:{Profile{30,1,6144,true,false},{60,0,6144,true,false},
                  {60,1,4096,true,false},{60,1,6144,false,false}})
        assert(!matches(bad,Fault::None));
    proposed.spacingMm=65;
    assert(matches(proposed,Fault::None)); // cannot establish exact spacing
    std::puts("PASS: synthetic aperture residual, ten faults and four wrong profiles; no verification granted");
}
