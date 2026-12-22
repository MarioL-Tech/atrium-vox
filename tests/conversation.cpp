#include "../sim/conversation.hpp"
#include "../sim/audio_routes.hpp"
#include "../firmware/communication/mock.hpp"
#include "../firmware/display/face.hpp"
#include <cassert>
#include <cstdio>
#ifdef VOX_SYNTHETIC_SPEECH
#include "synthetic_speech.hpp"
#endif

using namespace vox;
using demo::Conversation;
using demo::Context;

struct Counter final : CapturePort {
    bool grant=true,accept=true;
    unsigned starts=0,frames=0,ends=0,aborts=0;
    bool allowed() const override { return grant; }
    bool begin() override { ++starts; frames=0; return true; }
    bool frame(uint32_t n,const CaptureBlock&) override { assert(n==frames++); return true; }
    bool finish(uint32_t count) override { assert(count==frames); ++ends; return accept; }
    void abort() override { ++aborts; }
};

struct Display {
    Color dot=0;
    void span(int x,int y,int n,Color c) {
        if(y==30 && x<=120 && x+n>120) dot=c;
    }
};

struct Trial {
    Counter port;
    Mock relay;
    Meter speaker;
    Conversation mode;
    uint32_t now=0,n=0;
    Stereo16Bus sound{};
    explicit Trial(uint32_t scanoutBudget=0)
        :mode(relay,speaker,port,demo::Timing::Prototype,scanoutBudget) {
        for(unsigned i=0;i<sound.size();++i)
            sound[i][0]=(i/20)%2 ? 0x10000000 : 0xf0000000;
        assert(!mode.ownerEnable(now));
        mode.link(true);
        assert(!mode.ownerEnable(now));
        mode.mute(false);
        assert(!mode.frame(0,0,sound,now) && !mode.on());
    }
    void scanout() {
        Display screen;
        render(screen,mode.view(),now,0);
        assert(screen.dot==rose && mode.epoch());
        n=0;
        assert(!mode.frame(mode.epoch(),n,sound,now));
        assert(mode.visible(mode.epoch(),true,now));
    }
    void start() {
        assert(mode.ownerEnable(now));
        assert(!mode.ownerEnable(now));
        scanout();
    }
    void feed(unsigned count,bool voice) {
        for(unsigned i=0;i<count;++i) {
            now+=20;
            mode.tick(now);
            assert(mode.frame(mode.epoch(),n++,voice ? sound : Stereo16Bus{},now));
        }
    }
    void decision(Context context) {
        auto id=mode.candidate();
        assert(id && !mode.playback(id,0,{},now));
        assert(!mode.decide(id+1,Context::SpokenAnswer,now));
        assert(mode.decide(id,context,now));
        assert(!mode.decide(id,Context::SpokenAnswer,now));
    }
};

#ifdef VOX_SYNTHETIC_SPEECH
static void phrase(Trial& t,const char* voice,const char* text) {
    auto before=t.relay.submissions;
    for(auto& pcm:synthetic::synth(voice,165,text)) {
        for(unsigned i=0;i<pcm.size();++i) t.sound[i][0]=uint32_t(pcm[i])<<16;
        t.feed(1,true);
    }
    for(unsigned i=0;i<=Conversation::endBlocks && t.mode.epoch();++i) t.feed(1,false);
    assert(t.relay.submissions==before);
    t.decision(Context::TextOnly); // input-only exercise; no speaker grant
    assert(t.port.ends==before+1 && t.relay.submissions==before+1);
    assert(t.relay.source==Presence::Actuarius && !t.mode.epoch());
}

static void speech() {
    synthetic::init();
    for(bool german:{true,false}) {
        Trial t;
        t.start();
        const char* voice=german ? "de" : "en";
        phrase(t,voice,german ? "Wie wird das Wetter heute?" : "What is the weather today?");
        assert(t.mode.completed(t.relay.producing,t.now));
        t.scanout();
        phrase(t,voice,german ? "Und morgen?" : "And tomorrow?");
        assert(t.relay.submissions==2);
    }
    espeak_Terminate();
    std::puts("PASS: synthetic DE/EN questions and follow-ups, no name, button or wake phrase (no STT)");
}
#endif

static void stalledDisplay() {
    // No failure callback: a renderer freezes with the last frame still lit.
    for(unsigned path=0;path<3;++path) {
        Trial t(100);
        t.now=UINT32_MAX-50;
        t.start();
        auto id=t.mode.epoch();
        t.feed(4,true);
        assert(t.mode.visible(id,true,t.now));
        t.feed(4,true);
        assert(t.port.starts==1 && t.mode.sending());
        assert(!t.mode.visible(id+1,true,t.now+19));
        t.now+=20;
        if(path==0) t.mode.tick(t.now);
        if(path==1) assert(!t.mode.frame(id,t.n,t.sound,t.now));
        if(path==2) assert(!t.mode.visible(id,true,t.now));
        assert(!t.mode.on() && !t.mode.epoch() && t.port.aborts==1);
        assert(!t.port.ends && !t.relay.submissions && !t.mode.visible(id,true,t.now));
        t.start();
        assert(t.mode.epoch()!=id && !t.mode.visible(id,true,t.now));
        for(unsigned n=0;n<11;++n) {
            t.feed(4,n==0);
            if(n!=10) assert(t.mode.visible(t.mode.epoch(),true,t.now));
        }
        assert(t.port.ends==1 && t.port.starts==2 && t.port.aborts==1);
        t.decision(Context::OtherConversation);
        assert(!t.relay.submissions && !t.mode.frame(t.mode.epoch(),0,t.sound,t.now));
    }
    std::puts("PASS: stalled display abort, stale scanout denial and explicit recovery");
}

// A callback retained by an old broker may still carry its original
// timestamp. It must not be used as the new session's clock.
static void delayedCallbacks() {
    for(unsigned path=0;path<6;++path) {
        Trial t;
        t.start();
        auto oldEpoch=t.mode.epoch();
        t.feed(4,true);
        t.feed(Conversation::endBlocks,false);
        auto old=t.mode.candidate();
        auto stamp=t.now;
        t.decision(Context::SpokenAnswer);
        assert(t.mode.startLocal(old,false,t.now));
        assert(t.mode.playback(old,0,{},t.now));
        t.mode.mute(true);
        assert(!t.mode.on() && !t.mode.view().pending() && t.relay.stops==1);
        t.mode.mute(false);
        t.now+=4000;
        t.start();
        auto fresh=t.mode.epoch();
        assert(fresh!=oldEpoch);
        t.feed(4,true);
        switch(path) {
        case 0: assert(!t.mode.visible(oldEpoch,false,stamp)); break;
        case 1: assert(!t.mode.frame(oldEpoch,0,t.sound,stamp)); break;
        case 2: assert(!t.mode.decide(old,Context::SpokenAnswer,stamp)); break;
        case 3: assert(!t.mode.startLocal(old,false,stamp)); break;
        case 4: assert(!t.mode.playback(old,1,{},stamp)); break;
        case 5: assert(!t.mode.completed(old,stamp)); break;
        }
        t.mode.revokeLocal(old);
        assert(t.mode.on() && t.mode.epoch()==fresh && t.mode.sending());
        assert(!t.speaker.blocks && !t.port.aborts && t.relay.submissions==1);
        t.feed(Conversation::endBlocks,false);
        t.decision(Context::TextOnly);
        assert(t.relay.submissions==2 && t.relay.producing!=old);
    }
    std::puts("PASS: delayed callbacks cannot close or feed a new recording epoch");
}

// The conversation stays Here even when only the audio was routed away.
// A matching text completion cannot vouch for a remote sink's drain.
static void silentRoutes() {
    using Out=AudioRoutes::Output;
    for(auto timing:{demo::Timing::Prototype,demo::Timing::HF1}) {
        for(auto target:{Out::Headphones,Out::Laptop,Out::TV,Out::Text}) {
            Meter speaker;
            AudioRoutes routes(&speaker);
            Counter port;
            Conversation mode(routes,speaker,port,timing);
            mode.link(true);
            mode.mute(false);
            assert(mode.selectOutput(routes.phrases[unsigned(target)]));
            mode.setPrivate(target==Out::Headphones);
            assert(mode.ownerEnable(0));
            auto epoch=mode.epoch();
            assert(mode.visible(epoch,true,0));
            Stereo16Bus data{};
            for(unsigned i=0;i<data.size();++i)
                data[i][0]=(i/20)%2 ? 0x10000000 : 0xf0000000;
            for(unsigned i=0;i<50;++i)
                assert(mode.frame(epoch,i,i<10 ? data : Stereo16Bus{},20*(i+1)));
            auto ticket=mode.candidate();
            assert(ticket && mode.decide(ticket,Context::SpokenAnswer,1200));
            assert(mode.view().route()==Destination::Here && mode.view().silentReaction());
            assert(routes.current==target && routes.submissions==1);
            assert(!mode.startLocal(ticket,false,1210,3000));
            assert(!mode.completed(ticket,1220));
            assert(!mode.on() && !mode.epoch() && !speaker.blocks && !routes.stops);
            assert(!routes.producing && !routes.mayGreet(speaker));
            assert(!mode.playback(ticket,0,{},1230));
            assert(mode.ownerEnable(1300) && mode.epoch()!=epoch);
            assert(!mode.completed(ticket,1350) && !mode.frame(mode.epoch(),0,data,1350));
        }
    }
    std::puts("PASS: audio-only routing cannot implicitly rearm the local microphone");
}

static void routeChanges() {
    using Out=AudioRoutes::Output;
    for(auto timing:{demo::Timing::Prototype,demo::Timing::HF1})
    for(auto remote:{Out::Headphones,Out::Laptop,Out::TV}) {
        Meter speaker;
        AudioRoutes routes(&speaker);
        Counter port;
        Conversation mode(routes,speaker,port,timing);
        mode.link(true);
        mode.mute(false);
        uint32_t now=0;
        Ticket old=0;
        Stereo16Bus data{};
        for(unsigned i=0;i<data.size();++i)
            data[i][0]=(i/20)%2 ? 0x10000000 : 0xf0000000;
        auto select=[&](Out out,bool once=false) {
            assert(mode.selectOutput(routes.phrases[unsigned(out)],once));
        };
        auto admit=[&](Out expected,Context context=Context::SpokenAnswer) {
            assert(mode.ownerEnable(now));
            auto epoch=mode.epoch();
            assert(epoch && !mode.completed(old,0) && mode.epoch()==epoch);
            assert(!mode.frame(epoch,0,data,now) && mode.visible(epoch,true,now));
            for(unsigned n=0;n<50;++n) {
                now+=20;
                assert(mode.frame(epoch,n,n<10 ? data : Stereo16Bus{},now));
            }
            auto id=mode.candidate();
            assert(id && mode.decide(id,context,now) && routes.current==expected);
            assert(!mode.completed(old,0) && mode.on() && !mode.epoch());
            assert(!mode.playback(id,0,{},now));
            return old=id;
        };
        auto closed=[&] {
            assert(!mode.startLocal(old,false,now,3000));
            assert(!mode.completed(old,now) && !mode.playback(old,0,{},now));
            assert(!mode.on() && !mode.epoch() && !routes.producing);
            assert(!speaker.blocks && !mode.view().pending() && !routes.mayGreet(speaker));
        };
        select(remote);
        admit(remote);
        mode.toggleAvailability();
        mode.toggleAvailability();
        // No intervening tick: a retired reply must not acquire a grant.
        closed();
        assert(routes.stops==1 && routes.needsSelection());
        admit(Out::Text);
        closed();
        select(remote,true);
        admit(remote);
        closed();
        assert(routes.needsSelection() && routes.stops==1);
        select(Out::Vox,true);
        auto id=admit(Out::Vox);
        assert(!routes.mayGreet(speaker));
        assert(mode.startLocal(id,false,now,3000));
        assert(mode.playback(id,0,{},now) && mode.view().pending()==1);
        mode.setPrivate(true);
        closed();
        mode.setPrivate(false);
        assert(routes.stops==2 && routes.needsSelection());
        admit(Out::Text);
        closed();
        select(remote);
        mode.toggleAvailability();
        admit(Out::Text);
        mode.toggleAvailability();
        closed();
        select(remote);
        admit(Out::Text,Context::TextOnly);
        select(Out::Vox); // interrupts, so even text completion cannot rearm
        assert(!mode.completed(old,now) && !mode.epoch() && !mode.on());
        assert(routes.mayGreet(speaker));
        admit(Out::Text,Context::TextOnly);
        assert(mode.completed(old,now) && mode.epoch() && !routes.mayGreet(speaker));
        mode.stop();
        assert(routes.mayGreet(speaker) && !speaker.blocks);
    }
    std::puts("PASS: HF1 and prototype route loss, reconnect, scoped playback and stale completion");
}

int main() {
    routeChanges();
    silentRoutes();
    delayedCallbacks();
    stalledDisplay();
#ifdef VOX_SYNTHETIC_SPEECH
    speech();
#endif
    Trial quiet;
    quiet.start();
    for(auto decision:{Context::OtherConversation,Context::NoAnswerNeeded,Context::Uncertain}) {
        quiet.feed(12,true);
        quiet.feed(Conversation::endBlocks,false);
        quiet.decision(decision);
        assert(quiet.mode.on() && !quiet.speaker.blocks && !quiet.relay.submissions && !quiet.relay.stops);
        quiet.scanout();
    }
    quiet.feed(12,true);
    quiet.feed(Conversation::endBlocks,false);
    auto expired=quiet.mode.candidate();
    quiet.now+=Conversation::decisionMs;
    assert(!quiet.mode.decide(expired,Context::SpokenAnswer,quiet.now));
    assert(!quiet.relay.submissions && !quiet.mode.candidate() && !quiet.mode.on() && !quiet.mode.epoch());
    quiet.start();
    quiet.feed(12,true);
    quiet.feed(Conversation::endBlocks,false);
    assert(!quiet.mode.decide(expired,Context::SpokenAnswer,quiet.now));
    quiet.decision(Context::TextOnly);
    assert(quiet.mode.view().silentReaction());
    assert(!quiet.mode.startLocal(quiet.relay.producing,false,quiet.now));
    assert(quiet.relay.submissions==1 && !quiet.mode.playback(quiet.relay.producing,0,{},quiet.now));
    assert(quiet.mode.completed(quiet.relay.producing,quiet.now));
    assert(!quiet.speaker.blocks);
    std::puts("PASS: synthetic context decisions, ambiguity and timeout skip chat, text-only blocks audio");
    Trial t;
    t.start();
    auto old=t.mode.epoch();
    t.feed(200,false);
    t.feed(1,true);
    t.feed(10,false);
    assert(!t.port.starts && !t.relay.submissions);
    t.feed(12,true);
    t.feed(24,false); // a pause within the same sentence
    assert(t.mode.sending() && !t.port.ends);
    t.feed(10,true);
    t.feed(Conversation::endBlocks,false);
    assert(!t.mode.sending() && t.port.ends==1 && !t.relay.submissions);
    t.decision(Context::SpokenAnswer);
    assert(t.relay.submissions==1);
    assert(t.relay.source==Presence::Actuarius && !t.mode.epoch());
    auto id=t.relay.producing;
    assert(!t.mode.frame(old,t.n,t.sound,t.now));
    assert(!t.mode.completed(id+1,t.now));
    assert(!t.mode.completed(id,t.now) && !t.mode.epoch()); // no grant yet
    assert(!t.mode.playback(id,0,{},t.now));
    assert(!t.mode.startLocal(id+1,false,t.now));
    assert(t.mode.startLocal(id,false,t.now));
    assert(!t.mode.startLocal(id,false,t.now));
    assert(t.mode.playback(id,0,{},t.now));
    assert(!t.mode.completed(id,t.now));
    t.mode.tick(t.now);
    assert(t.speaker.blocks==1 && t.mode.completed(id,t.now));
    assert(t.mode.view().state()==State::Settling && !t.mode.epoch());
    t.mode.tick(t.now);
    t.mode.tick(t.now+119);
    assert(!t.mode.epoch());
    t.now+=120;
    t.mode.tick(t.now);
    assert(t.mode.epoch()!=old && !t.mode.visible(old,true,t.now));
    t.scanout();
    assert(!t.mode.frame(old,0,t.sound,t.now));
    t.feed(15,true);
    t.feed(Conversation::endBlocks,false);
    assert(!t.mode.playback(id,1,{},t.now));
    t.decision(Context::SpokenAnswer);
    assert(t.relay.submissions==2 && t.port.ends==2 && t.relay.source==Presence::Actuarius);
    t.mode.revokeLocal(id);
    assert(t.mode.on() && !t.mode.startLocal(id,false,t.now));
    assert(!t.mode.playback(t.relay.producing,0,{},t.now));
    assert(!t.mode.startLocal(t.relay.producing,true,t.now));
    assert(!t.mode.on() && !t.mode.epoch());
    assert(!t.mode.startLocal(t.relay.producing,false,t.now));
    assert(!t.mode.completed(id,t.now));
    t.mode.stop();
    assert(!t.mode.on() && t.relay.stops==1);

    for(int failure=0;failure<9;++failure) {
        Trial f;
        f.now=UINT32_MAX-60;
        auto start=f.now;
        f.start();
        f.feed(10,true);
        assert(f.mode.sending());
        switch(failure) {
        case 0: f.mode.mute(true); f.mode.mute(false); break;
        case 1: f.mode.link(false); f.mode.link(true); break;
        case 2: f.mode.stop(); break;
        case 3: f.port.grant=false; f.mode.tick(f.now); f.port.grant=true; break;
        case 4: assert(!f.mode.visible(f.mode.epoch(),false,f.now)); break;
        case 5: f.mode.tick(start+Conversation::sessionMs); break;
        case 6: f.mode.tick(f.now+Conversation::utteranceMs); break;
        case 7: assert(!f.mode.frame(f.mode.epoch(),f.n+1,f.sound,f.now)); break;
        case 8:
            f.port.accept=false;
            f.feed(Conversation::endBlocks-1,false);
            assert(!f.mode.frame(f.mode.epoch(),f.n,{},f.now+20));
            break;
        }
        f.mode.tick(f.now+40);
        assert(!f.mode.on() && !f.mode.epoch() && f.port.aborts==1 && !f.relay.submissions);
    }
    Trial routed;
    routed.start();
    routed.relay.nextRoute=Destination::PC;
    routed.feed(12,true);
    routed.feed(Conversation::endBlocks,false);
    routed.decision(Context::SpokenAnswer);
    assert(!routed.mode.startLocal(routed.relay.producing,false,routed.now));
    assert(!routed.mode.playback(routed.relay.producing,0,{},routed.now));
    assert(!routed.mode.completed(routed.relay.producing,routed.now) && !routed.mode.on());
    std::puts("PASS: synthetic hands-free first and follow-up turns, visible epochs, silence, reply drain, aborts");
}
