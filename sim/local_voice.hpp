#pragma once
#include "../firmware/audio/activity16.hpp"
#include "../tests/synthetic_speech.hpp"
#include "../tests/whisper_cpu.hpp"
#include "relay_turn.hpp"
#include "talk_clock.hpp"
#include <future>

namespace vox::talk {
using namespace std::chrono_literals;
using Speech=std::vector<Block>;
using Json=sim::RelayTurn::Json;

// No files, wire format or historical audio. The gate is armed only by a
// presented listening state. It cannot grant microphone access by itself.
class Endpoint final : public CapturePort {
    bool armed=false;
    uint32_t seq=0;
    Activity16 activity{*this};
    std::vector<float> pcm;
    bool allowed() const override { return armed; }
    bool begin() override { return armed && pcm.empty(); }
    bool frame(uint32_t n,const CaptureBlock& b) override {
        if(!armed || n>=1000 || n*320!=pcm.size()) return false;
        for(size_t i=0;i<b.size();i+=2)
            pcm.push_back(int16_t(b[i]+256u*b[i+1])/32768.f);
        return true;
    }
    bool finish(uint32_t n) override { return armed && n && n*320==pcm.size(); }
    void abort() override { pcm.clear(); }
public:
    void reset() {
        armed=false;
        activity.abort();
        std::vector<float>().swap(pcm);
        seq=0;
    }
    bool arm() {
        reset();
        armed=true;
        return activity.begin();
    }
    enum Result { More, Ready, Reject };
    Result push(const CaptureBlock& b) {
        if(!armed || !activity.frame(seq++,b)) { reset(); return Reject; }
        if(!activity.sending() || activity.quietBlocks()<40) return More;
        if(!activity.finish(seq)) { reset(); return Reject; }
        armed=false;
        return Ready;
    }
    std::vector<float> take() { return std::exchange(pcm,{}); }
};

inline bool plain(const std::string& value,size_t limit) {
    return !value.empty() && value.size()<=limit &&
        std::none_of(value.begin(),value.end(),[](unsigned char c){ return c<32 || c==127; });
}

// One worker at a time. Stop invalidates its result even when a native
// speech engine takes longer to return than the UI cancellation.
class VoiceWork {
protected:
    std::atomic<bool> cancelled{false};
    std::atomic<Time> authorizedUntil{Time::max()};
    bool permitted() const {
        return !cancelled.load() && Clock::now()<authorizedUntil.load();
    }
    Time decodeDeadline() const {
        const auto start=Clock::now();
        return start==Time::max() || !permitted() ? Time{} : start+12s;
    }
    struct DecodeBudget {
        const VoiceWork& owner;
        Time deadline;
        bool expired() const { return !owner.permitted() || Clock::now()>=deadline; }
        static bool abort(void* data) { return static_cast<DecodeBudget*>(data)->expired(); }
    };
    std::future<std::string> decoding;
    std::future<Speech> speaking;
public:
    void present(Time until) { authorizedUntil=until; }
    void cancel() { cancelled=true; }
    // Never consume a late result. Poll after Stop, join on teardown.
    bool discard(bool wait) {
        if(!wait && ((decoding.valid() && decoding.wait_for(0s)!=std::future_status::ready) ||
                     (speaking.valid() && speaking.wait_for(0s)!=std::future_status::ready)))
            return false;
        if(decoding.valid()) decoding.wait();
        if(speaking.valid()) speaking.wait();
        decoding={};
        speaking={};
        return true;
    }
};

class LocalVoice : public VoiceWork {
    synthetic::Recognizer model;
public:
    explicit LocalVoice(const char* path):model(path) {
        if(!synthetic::tryInit() || espeak_SetVoiceByName("de")!=EE_OK ||
           espeak_SetVoiceByName("en")!=EE_OK) throw std::runtime_error("local voices");
    }
    ~LocalVoice() {
        cancel();
        discard(true);
        espeak_Terminate();
    }
    Clock::time_point decode(std::vector<float> audio,bool de) {
        const auto deadline=decodeDeadline();
        if(deadline==Time{}) return deadline;
        decoding=std::async(std::launch::async,[this,a=std::move(audio),de,deadline] {
            DecodeBudget budget{*this,deadline};
            auto text=model.decode(a,de ? "de" : "en",true,&budget);
            if(budget.expired()) throw std::runtime_error("decode expired");
            auto start=text.find_first_not_of(" \t\r\n");
            if(start==text.npos) return std::string{};
            return text.substr(start,text.find_last_not_of(" \t\r\n")-start+1);
        });
        return deadline; // The session and pipe must not start a new budget.
    }
    bool decoded(std::string& text) {
        if(cancelled || !decoding.valid() || decoding.wait_for(0s)!=std::future_status::ready) return false;
        text=decoding.get();
        return true;
    }
    void say(std::string text,bool de) {
        if(!permitted()) return;
        speaking=std::async(std::launch::async,[this,text=std::move(text),de] {
            // eSpeak plain text only. No inline controls, phoneme
            // escapes, SSML, files or command-line arguments.
            if(!plain(text,1200) || !permitted()) return Speech{};
            auto result=synthetic::tryGenerate<24000>(de ? "de" : "en",165,text.c_str(),35);
            return permitted() ? std::move(result) : Speech{};
        });
    }
    bool spoken(Speech& blocks) {
        if(cancelled || !speaking.valid() || speaking.wait_for(0s)!=std::future_status::ready) return false;
        blocks=speaking.get();
        return true;
    }
};
}
