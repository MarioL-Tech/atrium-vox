#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>

// Research fixture only. Scores synthetic PCM, never requests a turn.
// No link to a microphone, capture permissions, speech services or Studio.
namespace vox::probe {
using Block=std::array<int16_t,320>;
using Feature=std::array<int8_t,16>;
constexpr unsigned limit=100;

// 20 ms, 16 kHz. Goertzel coefficients: round(2*cos(2*pi*f/16000)*16384).
// Frequencies (Hz): 250, 350, 450, 550, 650, 800, 950, 1100, 1300, 1550, 1800, 2150, 2550, 3000, 3500, 4100.
inline Feature extract(const Block& pcm) {
    constexpr int coeff[]={32610,32459,32258,32007,31706,31164,30514,29758,28590,26883,24917,21766,17666,12540,6393,-1286};
    Feature out{};
    int sum=0;
    for(unsigned b=0;b<out.size();++b) {
        int32_t a=0,z=0;
        for(int i=0;i<320;++i) {
            // Triangular window, amplitude <= 512. The 250 Hz bin has
            // the largest resonator gain (<11). Use wide intermediates.
            int x=int(pcm[i])*std::min(i,320-i)/10240;
            int32_t next=x+int32_t(int64_t(coeff[b])*a/16384)-z;
            z=a;
            a=next;
        }
        int64_t power=int64_t(a)*a+int64_t(z)*z-int64_t(coeff[b])*a*z/16384;
        int log=0;
        for(;power>1;power/=2) ++log;
        out[b]=int8_t(log);
        sum+=log;
    }
    for(auto& x:out) x=int8_t(x-sum/int(out.size()));
    return out;
}

struct Reference {
    std::array<Feature,limit> frames{};
    unsigned length=0;
};

// Open-start dynamic time warping. One row of costs per reference;
// the live path stores neither PCM nor a history of feature vectors.
struct Matcher {
    static constexpr unsigned inf=1000000000;
    std::array<unsigned,limit+1> cost{};
    Matcher() { reset(); }
    void reset() { cost.fill(inf); cost[0]=0; }
    unsigned score(const Reference& ref,const Feature& x) {
        if(!ref.length || ref.length>limit) return inf;
        unsigned diagonal=0;
        for(unsigned j=1;j<=ref.length;++j) {
            unsigned distance=0;
            for(unsigned k=0;k<x.size();++k)
                distance+=std::abs(int(x[k])-ref.frames[j-1][k]);
            unsigned best=std::min({diagonal,cost[j]+12,cost[j-1]+12});
            diagonal=cost[j];
            cost[j]=best+distance;
        }
        return cost[ref.length]*100/ref.length;
    }
};
}
