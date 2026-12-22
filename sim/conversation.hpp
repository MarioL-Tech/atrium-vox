#pragma once
#include "../firmware/audio/activity16.hpp"
#include "../firmware/src/vox.hpp"
#include "audio_routes.hpp"

namespace vox::sim {
class ConversationPlayback;

// Trusted host fixture only, not a wire timestamp. Existing HF1 absolute
// expiry values use origin zero. A bounded local window may cross one
// uint32_t wrap; the caller must separately detect unbounded stalls.
class GrantWindow {
    uint32_t start,length;
public:
    GrantWindow(uint32_t until):start(0),length(until) {}
    GrantWindow(uint32_t opened,uint32_t duration):start(opened),length(duration) {}
    uint32_t remaining(uint32_t now) const {
        uint32_t elapsed=now-start;
        return elapsed<length ? length-elapsed : 0;
    }
};
}

namespace vox::demo {
// Synthetic Relay decisions, not a local keyword or intent classifier.
enum class Context { Uncertain, OtherConversation, NoAnswerNeeded, TextOnly, SpokenAnswer, Invalid };
enum class Timing { Prototype, HF1 };
// Offline owner-enabled session. Synthetic audio only. The session, not
// a keyword, authorizes local monitoring; activity never arms this object.
// One serialized event loop; deliver privacy changes before audio events.
class Conversation {
    Activity16 activity;
    Capture16 mic;
    Vox device;
    AudioRoutes* routes=nullptr;
    void routeChanged() {
        // Route controls can interrupt the device synchronously. Retire
        // its session before a callback can use the old reply or grant.
        if(enabled && device.state()==State::Idle) stop();
    }
    const Timing timing;
    const uint32_t displayBudget;
    uint32_t lastScanout=0;
    bool enabled=false,speak=false,granted=false,single=false;
    Ticket pending=0,reply=0;
    uint32_t waitingSince=0;
    void discard() {
        pending=0;
        device.interrupt();
        listen();
    }
    uint32_t opened=0,utterance=0,idleSince=0,playStart=0,playBudget=0;
    bool check(uint32_t now) {
        if(!enabled) return false;
        if(!activity.allowed() || (displayBudget && mic.ready() && now-lastScanout>=displayBudget) ||
           now-opened>=(timing==Timing::HF1 ? 300000u : sessionMs) ||
           (timing==Timing::HF1 && now-idleSince>=30000) ||
           (granted && now-playStart>=playBudget) ||
           (activity.sending() && now-utterance>=utteranceMs)) {
            stop();
            return false;
        }
        if(pending && now-waitingSince>=decisionMs) {
            stop();
            return false;
        }
        return true;
    }
    bool listen() {
        device.talk(true);
        if(device.state()==State::Listening || device.state()==State::Settling) return true;
        stop();
        return false;
    }
public:
    // Fixture limits only, not saved settings or a Relay lease.
    static constexpr uint32_t sessionMs=15*60*1000,utteranceMs=30000,decisionMs=5000;
    static constexpr unsigned endBlocks=40; // 800 ms after last activity
    // Nonzero only in tests which model repeated physical scanout confirmations.
    Conversation(Adapter& adapter,Sink& speaker,CapturePort& target,Timing profile=Timing::Prototype,
                 uint32_t scanoutBudgetMs=0)
        :activity(target),mic(activity,MicSlot::Left),device(adapter,speaker,&mic),timing(profile),
         displayBudget(scanoutBudgetMs) {}
    Conversation(AudioRoutes& output,Sink& speaker,CapturePort& target,Timing profile=Timing::Prototype,
                 uint32_t scanoutBudgetMs=0)
        :Conversation(static_cast<Adapter&>(output),speaker,target,profile,scanoutBudgetMs) {
        routes=&output;
    }
    // Simulator owner controls only. Never expose the mutable capture device.
    bool selectOutput(std::string_view phrase,bool once=false) {
        if(!routes || !routes->select(device,phrase,once)) return false;
        routeChanged();
        return true;
    }
    void toggleAvailability() {
        if(routes) routes->toggleAvailability(device);
        routeChanged();
    }
    void setPrivate(bool active) {
        if(routes) routes->setPrivate(device,active);
        routeChanged();
    }
    Conversation(const Conversation&)=delete;
    ~Conversation() { stop(); }
    const Vox& view() const { return device; }
    bool on() const { return enabled; }
    bool sending() const { return activity.sending(); }
    uint64_t epoch() const { return mic.press(); }
    Ticket candidate() const { return pending; }
    void stop() {
        if(!enabled) return;
        enabled=speak=granted=false;
        if(routes) routes->handsFree=false;
        pending=reply=0;
        device.interrupt(); // abort, never finalize a partial utterance
        device.talk(false);
    }
    void link(bool up) { if(!up) stop(); device.link(up); }
    void mute(bool muted) { if(muted) stop(); device.mute(muted); }
    bool ownerEnable(uint32_t now,bool oneTurn=false) {
        if(enabled || device.state()!=State::Idle || !activity.allowed()) return false;
        single=oneTurn;
        opened=idleSince=now;
        enabled=true;
        if(routes) routes->handsFree=true;
        return listen();
    }
    void tick(uint32_t now) {
        if(!check(now)) return;
        device.tick(now);
        // Losing the mic gate or playback unexpectedly cannot rearm.
        if(device.state()==State::Idle) stop();
    }
    // Discard stale callbacks before interpreting their timestamps. Only
    // local ticks and current events may advance the session's deadlines.
    bool visible(uint64_t id,bool shown,uint32_t now) {
        if(!id || id!=epoch() || !check(now)) return false;
        if(device.indicator(id,shown)) {
            lastScanout=now;
            return true;
        }
        stop();
        return false;
    }
    bool frame(uint64_t id,uint32_t n,const Stereo16Bus& block,uint32_t now) {
        if(!id || id!=epoch() || !check(now) || !mic.ready()) return false;
        bool started=sending();
        if(!device.micFrame(id,n,block)) { stop(); return false; }
        if(!started && sending()) utterance=now;
        if(sending() && activity.quietBlocks()>=endBlocks) {
            pending=device.endCandidate();
            waitingSince=now;
            if(!pending) { stop(); return false; }
        }
        return true;
    }
    // Called only by the synthetic trusted host, never by speech itself.
    bool decide(Ticket id,Context context,uint32_t now) {
        if(!pending || id!=pending || !check(now)) return false;
        if(context==Context::NoAnswerNeeded || context==Context::Uncertain ||
           context==Context::OtherConversation) {
            if(single) stop();
            else discard();
            return true;
        }
        if(context!=Context::SpokenAnswer && context!=Context::TextOnly) {
            stop();
            return false;
        }
        pending=0;
        speak=context==Context::SpokenAnswer;
        // The core vetoes local PCM; also suppress the mock remote choice.
        if(routes && !speak) routes->reactOnly=true;
        if(!device.dispatch(id,speak)) { stop(); return false; }
        reply=id;
        idleSince=now;
        granted=false;
        return true;
    }
    // Separate trusted playback.start callback, never a text/context event.
    // The local speaker is public, even if a different device has headphones.
    bool startLocal(Ticket id,bool privateReply,uint32_t now,uint32_t validFor=0) {
        if(!id || reply!=id || !check(now) || !speak || granted ||
           device.silentReaction() || device.route()!=Destination::Here) return false;
        if(privateReply || (!validFor && timing==Timing::HF1)) {
            stop(); // denial is not a transition to a completed text-only turn
            return false;
        }
        playStart=now;
        playBudget=validFor ? validFor : sessionMs;
        granted=true;
        return true;
    }
    void revokeLocal(Ticket id) {
        if(id && id==reply) stop();
    }
    bool playback(Ticket id,uint32_t seq,const Block& block,uint32_t now) {
        if(!id || reply!=id || !check(now) || !granted) return false;
        bool ok=device.frame(id,seq,block,now);
        if(device.state()==State::Idle) stop();
        return ok;
    }
    bool completed(Ticket id,uint32_t now) {
        return complete(id,now,false);
    }
private:
    friend class vox::sim::ConversationPlayback;
    // HF1 spoken turns can only complete through the stream that saw
    // playback.end. A text snapshot is insufficient even after start.
    bool complete(Ticket id,uint32_t now,bool streamEnded) {
        if(!id || reply!=id || !check(now) || device.pending()) return false;
        // Audio can be routed away even when the chat stays Here. Retire
        // the local view without sending a stop to another speaker.
        bool here=device.route()==Destination::Here && !(speak && device.silentReaction());
        if(here && speak && (!granted || (timing==Timing::HF1 && !streamEnded))) return false;
        if(here && granted && !device.drain(id)) return false;
        device.finished(id);
        // Mock::step normally releases this binding, but the hands-free
        // fixture drives completion itself. This is not a remote Stop.
        if(routes && routes->producing==id) routes->producing=0;
        if(device.state()!=State::Idle) return false;
        reply=0;
        speak=granted=false;
        if(!here) { stop(); return false; }
        if(single) { stop(); return true; }
        return listen();
    }
};
}
