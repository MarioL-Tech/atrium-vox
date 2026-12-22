#include "../sim/candidate.hpp"
#include "../sim/conversation_playback.hpp"
#include "../sim/relay_turn.hpp"
#include "../firmware/communication/mock.hpp"
#include <cassert>
#include <cstdio>
#include <fstream>

using namespace vox;
using namespace vox::sim;
using demo::Context;
using Result=VoiceDraft::Result;
using Json=VoiceDraft::Json;

struct Capture final : CapturePort {
    bool valid=true;
    uint32_t next=0,end=0;
    bool allowed() const override { return valid; }
    bool begin() override { next=0; return true; }
    bool frame(uint32_t n,const CaptureBlock&) override { assert(n==next); ++next; return true; }
    bool finish(uint32_t count) override { end=count; return count==next; }
    void abort() override {}
};

struct Driver final : Sink {
    bool busy=false;
    unsigned blocks=0,tails=0,flushes=0;
    void play(const Block&) override { ++blocks; busy=true; }
    void finish() override { ++tails; }
    void silence() override { if(busy) ++flushes; busy=false; }
    bool drained() const override { return !busy; }
};

// Shared simulated times, not a prescription for synchronizing devices.
struct Trace {
    VoiceGrant capture{"fixture","vox-01","session-01","example-01",1,1,true,false,false};
    Capture mic;
    Driver speaker;
    RelayTurn text{capture.request,"Synthetic question"};
    demo::Conversation mode{text,speaker,mic,demo::Timing::HF1};
    Ticket id;
    uint64_t epoch;
    std::optional<Candidate> pending;
    explicit Trace(std::optional<uint32_t> until=300000) {
        mode.link(true);
        mode.mute(false);
        assert(mode.ownerEnable(0));
        epoch=mode.epoch();
        assert(epoch && mode.visible(epoch,true,0));
        Stereo16Bus data{};
        for(unsigned i=0;i<data.size();++i)
            data[i][0]=(i/20)%2 ? 0x10000000 : 0xf0000000;
        for(unsigned n=0;n<50;++n)
            assert(mode.frame(epoch,n,n<10 ? data : Stereo16Bus{},20*(n+1)));
        assert(mic.next==50 && mic.end==50 && !mode.epoch());
        id=mode.candidate();
        assert(id);
        pending.emplace(mode,capture,until);
        mode.tick(1400); // capture.end received, not a new deadline
        mode.tick(1500); // STT starts
    }
    void context() { mode.tick(3000); mode.tick(3100); }
    bool resolve(uint32_t now,Context choice=Context::SpokenAnswer) {
        return pending->resolve(id,capture,choice,now);
    }
    void closed() {
        assert(!mode.on() && !mode.epoch() && !mode.candidate());
        assert(!resolve(6100) && !text.submissions() && !speaker.blocks);
    }
    void admit() {
        context();
        assert(!pending->resolve(id+1,capture,Context::SpokenAnswer,5999));
        assert(resolve(5999) && !resolve(5999) && text.submissions()==1);
    }
};

static void admission() {
    { Trace t; t.admit(); }
    std::puts("HF1 A PASS: 5999 once, duplicate ignored");
    for(unsigned now:{6000,6100,4000}) {
        Trace t(now==4000 ? 4000 : 300000);
        t.context();
        assert(!t.resolve(now));
        t.closed();
    }
    std::puts("HF1 B PASS: 6000, 6100 and earlier grant boundary closed");
    for(unsigned when:{2000,3500}) {
        Trace t;
        if(when==3500) t.context();
        t.mic.valid=false;
        t.mode.tick(when);
        t.mic.valid=true;
        assert(!t.resolve(4000));
        t.closed();
    }
    for(int field=0;field<7;++field) {
        Trace t;
        t.context();
        switch(field) {
        case 0: t.capture.installation="other"; break;
        case 1: t.capture.device="other"; break;
        case 2: ++t.capture.pairing; break;
        case 3: t.capture.session="other"; break;
        case 4: t.capture.request="other"; break;
        case 5: ++t.capture.stream; break;
        case 6: t.capture.capture=false; break;
        }
        assert(!t.resolve(4000));
        t.closed();
    }
    std::puts("HF1 C PASS: revoke at 2000/3500, stale binding or grant closed");
    for(auto decision:{Context::OtherConversation,Context::Uncertain,Context::NoAnswerNeeded}) {
        Trace t;
        t.context();
        assert(t.resolve(4000,decision) && !t.resolve(4000));
        auto fresh=t.mode.epoch();
        assert(fresh && fresh!=t.epoch && !t.mode.frame(fresh,0,{},4000));
        assert(t.mode.visible(fresh,true,4000));
        t.mode.tick(29999);
        assert(t.mode.on());
        t.mode.tick(30000);
        t.closed();
    }
    std::puts("HF1 D PASS: explicit ignore only, fresh indicator, original idle expiry");
    for(int test=0;test<4;++test) {
        Trace t(test==3 ? std::nullopt : std::optional<uint32_t>(300000));
        t.context();
        if(test==0) assert(!t.resolve(4000,Context::Invalid));
        if(test==1) t.mode.tick(6000);
        if(test==2) { t.mode.link(false); t.mode.link(true); }
        if(test==3) assert(!t.resolve(4000));
        t.closed();
    }
    std::puts("HF1 E PASS: invalid, missing, disconnect and unknown deadline closed");
}

// Offline oracle only. Receipt and decision are samples from ONE remote
// monotonic clock. Bounds are trusted synthetic inputs, never wire fields.
// The device still independently vetoes at the actual local decision time.
struct RemoteBudget {
    uint64_t receipt;
    std::optional<uint32_t> ageAtReceiptMax;
    std::optional<uint32_t> elapsedErrorMax;
    bool fresh(uint64_t decision) const {
        constexpr uint64_t limit=demo::Conversation::decisionMs;
        if(!ageAtReceiptMax || !elapsedErrorMax || decision<receipt) return false;
        uint64_t elapsed=decision-receipt;
        return elapsed<limit && elapsed+*ageAtReceiptMax+*elapsedErrorMax<limit;
    }
};

static void independentClocks() {
    // H1 nearest-rank STT p95, plus a 100 ms queue. Remaining time
    // covers ALL subsequent work including context and final admission.
    for(unsigned stt:{2357,2326}) {
        for(uint64_t receipt:{uint64_t(0),UINT64_MAX-5000}) {
            RemoteBudget budget{receipt,400,0};
            const auto contextStart=receipt+100+stt;
            const auto left=5000-400-100-stt;
            assert(budget.fresh(contextStart+left-1));
            assert(!budget.fresh(contextStart+left));
            assert(!budget.fresh(contextStart+left+1));
        }
    }
    constexpr uint64_t origin=9000000000;
    for(auto bound:{RemoteBudget{origin,400,0},RemoteBudget{origin,400,1},
                    RemoteBudget{origin,401,0},RemoteBudget{origin,std::nullopt,0},
                    RemoteBudget{origin,400,std::nullopt},RemoteBudget{origin,UINT32_MAX,UINT32_MAX}}) {
        Trace t;
        t.context();
        bool safe=bound.fresh(origin+4599);
        assert(!bound.fresh(origin-1) && !bound.fresh(UINT64_MAX));
        if(safe) {
            assert(bound.ageAtReceiptMax==400 && bound.elapsedErrorMax==0);
            assert(t.resolve(5999) && !t.resolve(5999) && t.text.submissions()==1);
        } else {
            assert(!t.resolve(5999,Context::Invalid));
            t.closed();
        }
    }
    // Even an optimistic remote estimate cannot override local expiry.
    RemoteBudget optimistic{origin,0,0};
    assert(optimistic.fresh(origin+4600));
    Trace late;
    late.context();
    assert(!late.resolve(6000));
    late.closed();
    std::puts("PASS: synthetic independent clocks, bounded latency, unknown age and local veto");
}

// The synthetic driver may signal completion long after local authority
// disappeared. No callback from that stream can advance a later session.
static void delayedOutput(const Json& start,const Json& frame,const Json& end) {
    enum Loss { Mute, Disconnect, Stop, Expiry, Revoke };
    for(bool driver:{false,true}) for(auto reason:{Mute,Disconnect,Stop,Expiry,Revoke}) {
        Trace t;
        t.admit();
        auto grant=t.capture;
        grant.stream=2;
        grant.capture=false;
        grant.playback=true;
        ConversationPlayback out(t.mode,t.id,t.capture,grant,false,9000);
        assert(out.receive(start,7000)==Result::Start);
        assert(out.receive(frame,7020)==Result::Frame);
        if(driver) {
            t.mode.tick(7020);
            assert(out.receive(end,7040)==Result::End);
            assert(!out.finish(7040) && t.speaker.busy && t.speaker.tails==1);
        }
        uint32_t now=reason==Expiry ? 9000 : 7050;
        switch(reason) {
        case Mute: t.mode.mute(true); t.mode.mute(false); break;
        case Disconnect: t.mode.link(false); t.mode.link(true); break;
        case Stop: t.mode.stop(); break;
        case Expiry: t.mode.tick(now); break;
        case Revoke: out.revoke(); break;
        }
        assert(!t.mode.on() && !t.mode.view().pending() && !t.speaker.busy);
        assert(t.speaker.flushes==unsigned(driver) && t.text.stops()==1);
        if(reason==Disconnect) assert(t.text.requestSnapshot());
        assert(t.text.receive({{"v","atrium.draft1"},{"type","turn.snapshot"},
            {"request_id",t.capture.request},{"state","succeeded"},{"reply","Late text"}}));
        assert(t.mode.ownerEnable(now));
        t.mode.tick(now);
        t.mode.tick(now+120);
        auto epoch=t.mode.epoch();
        assert(epoch && epoch!=t.epoch && t.mode.visible(epoch,true,now+120));
        assert(out.receive(end,now+121)==Result::Ignore);
        assert(!out.finish(now+122));
        out.revoke();
        assert(t.mode.epoch()==epoch && t.mode.frame(epoch,0,{},now+140));
        assert(t.speaker.blocks==unsigned(driver) && t.speaker.tails==unsigned(driver));
        assert(t.text.submissions()==1 && t.text.stops()==1 && t.text.reply()=="Late text");
    }
    std::puts("PASS: delayed playback end/driver completion after local loss and fresh opt-in");
}

static void playback() {
    for(bool privateReply:{false,true}) {
        Trace t;
        t.admit();
        assert(!t.mode.startLocal(t.id,privateReply,7000,privateReply ? 2000 : 0));
        assert(!t.mode.completed(t.id,7100) && !t.mode.on() && !t.mode.epoch());
        assert(t.text.state()==RelayTurn::Phase::Streaming && !t.speaker.blocks);
    }
    // F+: admission at 5999, not the end of playback, anchors idle.
    auto idleBoundary=[](Trace& t) {
        t.mode.tick(35998);
        assert(t.mode.on());
        t.mode.tick(35999);
        assert(!t.mode.on() && !t.mode.epoch() && t.text.submissions()==1);
    };
    {
        Trace t;
        t.admit();
        idleBoundary(t);
        assert(t.text.stops()==1 && t.text.state()==RelayTurn::Phase::Streaming);
        assert(!t.resolve(36000));
    }
    std::ifstream file("tests/voice-draft1.json");
    auto fixture=Json::parse(file);
    auto start=fixture.at(0),stop=fixture.at(1);
    start["stream_generation"]=stop["stream_generation"]=2;
    auto frame=start;
    frame.erase("format");
    auto end=frame;
    frame["type"]="playback.frame";
    frame["sequence"]=0;
    frame["audio"]=std::string(1280,'A');
    end["type"]="playback.end";
    end["frame_count"]=1;
    delayedOutput(start,frame,end);
    enum Case { Clean, NoGrant, Private, Late, StopQueue, StopDriver, ExpireDriver };
    for(auto test:{Clean,NoGrant,Private,Late,StopQueue,StopDriver,ExpireDriver}) {
        Trace t;
        t.admit();
        t.mode.tick(6500);
        assert(t.text.receive({{"v","atrium.draft1"},{"type","turn.snapshot"},
            {"request_id",t.capture.request},{"state","succeeded"},{"reply","Synthetic reply"}}));
        auto grant=t.capture;
        grant.stream=2;
        grant.capture=false;
        grant.playback=test!=NoGrant;
        ConversationPlayback out(t.mode,t.id,t.capture,grant,test==Private,9000);
        // A text snapshot is not trusted proof that the speaker finished.
        assert(!t.mode.completed(t.id,6500) && !t.mode.epoch());
        if(test==NoGrant || test==Private || test==Late) {
            assert(out.receive(start,test==Late ? 9000 : 7000)==Result::Ignore);
            assert(!t.speaker.blocks && !t.mode.epoch() && t.text.state()==RelayTurn::Phase::Complete);
            continue;
        }
        assert(out.receive(start,7000)==Result::Start);
        assert(!t.mode.completed(t.id,7010) && !t.mode.epoch());
        assert(out.receive(frame,7020)==Result::Frame);
        assert(out.receive(end,7040)==Result::End);
        assert(!out.finish(7040) && !t.mode.epoch());
        if(test!=StopQueue) {
            t.mode.tick(7040);
            assert(t.speaker.busy && t.speaker.blocks==1);
            assert(!out.finish(7040) && !out.finish(7050) && t.speaker.tails==1);
            assert(!t.mode.epoch() && !t.speaker.flushes);
        }
        if(test==Clean) {
            t.speaker.busy=false;
            assert(out.finish(7100));
            t.mode.tick(7100);
            t.mode.tick(7219);
            assert(!t.mode.epoch());
            t.mode.tick(7220);
            auto fresh=t.mode.epoch();
            assert(fresh && fresh!=t.epoch && !t.mode.frame(fresh,0,{},7220));
            assert(t.mode.visible(fresh,true,7220) && !t.speaker.flushes);
            assert(out.receive(frame,9100)==Result::Ignore && !out.finish(9100));
            idleBoundary(t);
            assert(t.text.state()==RelayTurn::Phase::Complete && t.text.stops()==0);
            continue;
        } else {
            if(test==ExpireDriver) t.mode.tick(9000);
            else assert(out.receive(stop,7060)==Result::Stop);
            assert(!t.mode.on() && !t.mode.epoch() && !t.mode.view().pending());
            assert(!t.speaker.busy && t.text.stops()==1 && t.text.submissions()==1);
            if(test==StopQueue) assert(!t.speaker.blocks);
            else assert(t.speaker.flushes==1);
        }
        assert(out.receive(frame,9100)==Result::Ignore && !out.finish(9100));
        assert(t.text.state()==RelayTurn::Phase::Complete);
    }
    std::puts("HF1 F PASS: delayed reply, independent expiry, queue + driver drain, stop without chat cancel");
    std::puts("HF1 F+ PASS: idle 35998 on, 35999 off after clean drain and during pending reply");
}

// Regular admissions renew idle but never the absolute HF1 session cap.
static void ceiling() {
    Capture mic;
    Driver speaker;
    Mock chat;
    demo::Conversation mode(chat,speaker,mic,demo::Timing::HF1);
    mode.link(true);
    mode.mute(false);
    assert(mode.ownerEnable(0));
    Stereo16Bus data{};
    for(unsigned i=0;i<data.size();++i)
        data[i][0]=(i/20)%2 ? 0x10000000 : 0xf0000000;
    for(uint32_t begin=0;begin<=288000;begin+=24000) {
        auto epoch=mode.epoch();
        assert(mode.visible(epoch,true,begin));
        for(unsigned n=0;n<50;++n)
            assert(mode.frame(epoch,n,n<10 ? data : Stereo16Bus{},begin+20*(n+1)));
        auto id=mode.candidate();
        assert(mode.decide(id,Context::TextOnly,begin+1000));
        assert(mode.completed(id,begin+1100));
    }
    mode.tick(299999);
    assert(mode.on() && chat.submissions==13);
    mode.tick(300000);
    assert(!mode.on() && !mode.epoch() && !speaker.blocks);
    std::puts("HF1 cap PASS: repeated admissions cannot extend the absolute session deadline");
}

int main() { admission(); playback(); ceiling(); independentClocks(); }
