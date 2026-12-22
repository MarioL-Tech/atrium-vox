#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <espeak-ng/speak_lib.h>
#include <espeak-ng/espeak_ng.h>
#include <samplerate.h>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>
#ifdef NDEBUG
#error "This offline test requires assertions"
#endif


namespace synthetic {
using Clip=std::vector<std::array<int16_t,320>>;
static int rate;

// Fixed text only. Synchronous callback, no sound device or file output.
template<unsigned Hz>
static auto tryGenerate(const char* voice,int speed,const char* text) {
    static_assert(Hz==16000 || Hz==24000);
    constexpr unsigned samples=Hz/50;
    using Blocks=std::vector<std::array<int16_t,samples>>;
    std::vector<float> input;
    if(rate<16000 || espeak_SetVoiceByName(voice)!=EE_OK ||
       espeak_SetParameter(espeakRATE,speed,0)!=EE_OK ||
       espeak_Synth(text,std::strlen(text)+1,0,POS_CHARACTER,0,espeakCHARS_UTF8,
                    nullptr,&input)!=EE_OK || input.empty()) return Blocks{};
    std::vector<float> output(input.size()*2);
    SRC_DATA src{};
    src.data_in=input.data();
    src.data_out=output.data();
    src.input_frames=long(input.size());
    src.output_frames=long(output.size());
    src.src_ratio=double(Hz)/rate;
    if(src_simple(&src,SRC_SINC_FASTEST,1)!=0 || src.input_frames_used!=src.input_frames ||
       src.output_frames_gen<=0 || src.output_frames_gen>long(output.size())) return Blocks{};
    Blocks clip((src.output_frames_gen+samples-1)/samples);
    for(long i=0;i<src.output_frames_gen;++i) {
        if(!std::isfinite(output[i])) return Blocks{};
        clip[i/samples][i%samples]=int16_t(std::clamp(output[i]*32768.f,-32768.f,32767.f));
    }
    return clip;
}

template<unsigned Hz>
static auto generate(const char* voice,int speed,const char* text) {
    auto clip=tryGenerate<Hz>(voice,speed,text);
    assert(!clip.empty());
    return clip;
}

[[maybe_unused]] static Clip synth(const char* voice,int speed,const char* text) {
    return generate<16000>(voice,speed,text);
}

static bool tryInit() {
    rate=espeak_Initialize(AUDIO_OUTPUT_SYNCHRONOUS,20,nullptr,espeakINITIALIZE_DONT_EXIT);
    if(rate<16000) return false;
    espeak_ng_SetRandSeed(123);
    espeak_SetSynthCallback([](short* pcm,int n,espeak_EVENT* events)->int {
        if(pcm && n>0) {
            auto& out=*static_cast<std::vector<float>*>(events->user_data);
            for(int i=0;i<n;++i) out.push_back(pcm[i]/32768.f);
        }
        return 0;
    });
    return true;
}
[[maybe_unused]] static void init() { assert(tryInit()); }
}
