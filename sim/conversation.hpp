#pragma once
#include "../firmware/audio/activity16.hpp"
#include "../firmware/src/vox.hpp"

namespace vox::sim { class ConversationPlayback; }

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
    const Timing timing;
    const uint32_t displayBudget;
    uint32_t lastScanout=0;
    bool enabled=false,speak=false,granted=false;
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
        pending=reply=0;
        device.interrupt(); // abort, never finalize a partial utterance
        device.talk(false);
    }
    void link(bool up) { if(!up) stop(); device.link(up); }
    void mute(bool muted) { if(muted) stop(); device.mute(muted); }
    bool ownerEnable(uint32_t now) {
        if(enabled || device.state()!=State::Idle || !activity.allowed()) return false;
        opened=idleSince=now;
        enabled=true;
        return listen();
    }
    void tick(uint32_t now) {
        if(!check(now)) return;
        device.tick(now);
        // Losing the mic gate or playback unexpectedly cannot rearm.
        if(device.state()==State::Idle) stop();
    }
    bool visible(uint64_t id,bool shown,uint32_t now) {
        if(!check(now) || !id || id!=epoch()) return false;
        if(device.indicator(id,shown)) {
            lastScanout=now;
            return true;
        }
        stop();
        return false;
    }
    bool frame(uint64_t id,uint32_t n,const Stereo16Bus& block,uint32_t now) {
        if(!check(now) || !id || id!=epoch() || !mic.ready()) return false;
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
        if(!check(now) || !pending || id!=pending) return false;
        if(context==Context::NoAnswerNeeded || context==Context::Uncertain ||
           context==Context::OtherConversation) {
            discard();
            return true;
        }
        if(context!=Context::SpokenAnswer && context!=Context::TextOnly) {
            stop();
            return false;
        }
        pending=0;
        speak=context==Context::SpokenAnswer;
        if(!device.dispatch(id,speak)) { stop(); return false; }
        reply=id;
        idleSince=now;
        granted=false;
        return true;
    }
    // Separate trusted playback.start callback, never a text/context event.
    // The local speaker is public, even if a different device has headphones.
    bool startLocal(Ticket id,bool privateReply,uint32_t now,uint32_t validFor=0) {
        if(!check(now) || !id || reply!=id || !speak || granted ||
           device.silentReaction() || device.route()!=Destination::Here) return false;
        if(privateReply || (!validFor && timing==Timing::HF1)) {
            if(timing==Timing::HF1) stop();
            else speak=false;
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
        if(!check(now) || !granted || reply!=id) return false;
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
        if(!check(now) || !id || reply!=id || device.pending()) return false;
        if(timing==Timing::HF1 && speak && (!granted || !streamEnded)) return false;
        bool here=device.route()==Destination::Here;
        if(here && granted && !device.drain(id)) return false;
        device.finished(id);
        if(device.state()!=State::Idle) return false;
        reply=0;
        speak=granted=false;
        if(!here) { stop(); return false; }
        return listen();
    }
};
}
