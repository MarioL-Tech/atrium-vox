#pragma once
#include "../sim/voice_draft.hpp"
#include "../firmware/audio/capture16.hpp"
#include <cassert>
#include <optional>
#include <vector>

namespace synthetic {
using namespace vox;
using sim::VoiceDraft;
using sim::VoiceGrant;
using Json=VoiceDraft::Json;
using Result=VoiceDraft::Result;

static Json event(const VoiceGrant& grant,const char* type) {
    return {{"v","atrium.voice.draft1"},{"type",type},{"installation_id",grant.installation},
            {"device_id",grant.device},{"session_id",grant.session},{"request_id",grant.request},
            {"pairing_generation",grant.pairing},{"stream_generation",grant.stream}};
}
static std::string encode(const unsigned char* bytes,size_t size) {
    unsigned char encoded[1281];
    size_t n=0;
    assert(mbedtls_base64_encode(encoded,sizeof encoded,&n,bytes,size)==0);
    return {reinterpret_cast<char*>(encoded),n};
}

// Simulated receiver, not ESP memory. Bound each synthetic input to 30 s.
struct Input final : CapturePort {
    VoiceGrant grant;
    void (*observe)(const Json&)=nullptr;
    std::optional<VoiceDraft> stream;
    std::vector<float> pcm;
    bool ended=false;
    void clear() {
        volatile float* p=pcm.data();
        for(size_t i=0;i<pcm.size();++i) p[i]=0;
        pcm.clear();
        ended=false;
    }
    Input() { pcm.reserve(30*16000); }
    ~Input() { clear(); }
    bool allowed() const override { return true; }
    Result read(const Json& e) {
        if(observe) observe(e);
        return stream->receive(e,[&](uint64_t seq,const unsigned char* bytes,size_t len) {
            if(len!=640 || seq>=1500 || seq*320!=pcm.size()) return false;
            for(size_t i=0;i<len;i+=2) {
                int sample=bytes[i]+256*bytes[i+1];
                pcm.push_back((sample>=32768 ? sample-65536 : sample)/32768.f);
            }
            return true;
        });
    }
    bool begin() override {
        clear();
        stream.emplace(grant,VoiceDraft::Direction::Capture);
        auto e=event(grant,"capture.start");
        e["format"]="pcm_s16le_16000_mono";
        return read(e)==Result::Start;
    }
    bool frame(uint32_t seq,const CaptureBlock& b) override {
        auto e=event(grant,"capture.frame");
        e["sequence"]=seq;
        e["audio"]=encode(b.data(),b.size());
        return read(e)==Result::Frame;
    }
    bool finish(uint32_t count) override {
        auto e=event(grant,"capture.end");
        e["frame_count"]=count;
        ended=read(e)==Result::End;
        return ended;
    }
    void abort() override { stream.reset(); clear(); }
};

inline Json playbackFrame(const VoiceGrant& grant,unsigned seq,const Block& b) {
    std::array<unsigned char,960> bytes{};
    for(unsigned i=0;i<b.size();++i) {
        bytes[2*i]=uint8_t(b[i]);
        bytes[2*i+1]=uint8_t(uint16_t(b[i])>>8);
    }
    auto e=event(grant,"playback.frame");
    e["sequence"]=seq;
    e["audio"]=encode(bytes.data(),bytes.size());
    return e;
}
}
