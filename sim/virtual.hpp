#pragma once
#include "candidate.hpp"
#include "conversation_playback.hpp"
#include "relay_turn.hpp"
#include "../tests/bus_probe.hpp"
#include "../tests/holdout.hpp"
#include "../tests/synthetic_speech.hpp"
#include "../tests/voice_fixture.hpp"

namespace vox::sim {
// Trusted, fixed scenarios. The synthetic peer supplies the transcript and
// answer; the desktop is not a recognizer or a second admission policy.
using Json=VoiceDraft::Json;
// Check both built-in languages before a first turn or a language change.
// The generator still selects the exact voice again for each fixed clip.
inline bool prepareVoices() {
    if(synthetic::tryInit() && espeak_SetVoiceByName("de")==EE_OK &&
       espeak_SetVoiceByName("en")==EE_OK) return true;
    std::fputs("Virtual Vox: check eSpeak NG runtime data and both German and English voices.\n",stderr);
    return false;
}
struct SampleFailure {
    static int report() {
        std::fputs("Virtual Vox: could not generate a prepared sample. Check eSpeak NG and libsamplerate.\n",stderr);
        return 1;
    }
};
template<unsigned Hz>
auto sample(const char* voice,const char* text) {
    auto clip=synthetic::tryGenerate<Hz>(voice,165,text);
    if(clip.empty()) throw SampleFailure{};
    return clip;
}
struct Script {
    const char *language,*question,*preview,*answer;
};
inline constexpr Script german{"de","Was ist der nächste Schritt?","Teste ","Teste die Fernbedienung."};
inline constexpr Script english{"en","What should I check first?","Check ","Check the display first."};
inline constexpr Script kiteDE[]={
    {"de","Wo ist der blaue Drachen?","Er liegt ","Er liegt am See."},
    {"de","Wer hat ihn dort gelassen?","Ein Fuchs ","Ein Fuchs brachte ihn zum See."}
};
inline constexpr Script kiteEN[]={
    {"en","Where is the blue kite?","It is ","It is by the lake."},
    {"en","Who left it there?","A fox ","A fox left it by the lake."}
};

struct FixturePeer {
    Script script=german;
    synthetic::Clip question;
    std::vector<Block> answer;
    static synthetic::Clip questionFor(Script line) {
        espeak_ng_SetRandSeed(123);
        return sample<16000>(line.language,line.question);
    }
    void prepare(Script line) {
        question=questionFor(line);
        script=line;
        answer.clear();
    }
    virtual ~FixturePeer()=default;
    virtual Json text(const std::string& id,bool final) const {
        Json e={{"v","atrium.draft1"},{"request_id",id}};
        if(final) e.update({{"type","turn.snapshot"},{"state","succeeded"},{"reply",script.answer}});
        else e.update({{"type","turn.delta"},{"sequence",1},{"text",script.preview}});
        return e;
    }
};

// One dispatch binds the text reader and the simulator's output choice.
struct DesktopRoutes final : AudioRoutes {
    std::optional<RelayTurn> text;
    Binding submitSynthetic(Ticket id) override {
        text->submitSynthetic(id);
        return AudioRoutes::submitSynthetic(id);
    }
    void stopOutput(Ticket id) override {
        if(text) text->stopOutput(id);
        AudioRoutes::stopOutput(id);
    }
    void disconnected() override {
        if(text) text->disconnected();
        AudioRoutes::disconnected();
    }
};

class VirtualVox {
public:
    enum class Quiet { Off, Unrelated, Thanks, Ambiguous };
    enum class Halt { None, Stop, Focus, Display, Geometry, Queue, Expired, Route, Reconnect, Mute, Synthesis };
    static constexpr uint32_t presentationMs=120;
private:
    using Result=VoiceDraft::Result;
    using Phase=RelayTurn::Phase;
    FixturePeer& peer;
    struct FollowUp {
        Script line;
        synthetic::Clip question;
    };
    std::optional<FollowUp> next;
    std::string previous;
    Quiet quiet=Quiet::Off;
    bool ignored=false;
    bool weather=false;
    unsigned priorSubmits=0,priorLocal=0,priorPhones=0;
    synthetic::Input input;
    DesktopRoutes routes;
    BusProbe local,phones;
    Output headphoneQueue{phones};
    demo::Conversation mode{routes,local,input,demo::Timing::HF1,presentationMs};
    std::optional<ConversationPlayback> speaker;
    std::optional<VoiceDraft> headphones;
    VoiceGrant grant;
    Ticket ticket=0;
    uint32_t endpoint=0,sequence=0,position=0;
    GrantWindow playbackWindow{0};
    unsigned serial=0;
    bool muted=false,previewed=false,synthesized=false;
    bool sampleFailed=false;
    bool external=false,failed=false;
    synthetic::Clip prepareQuestion(Script line) {
        try { return FixturePeer::questionFor(line); }
        catch(const SampleFailure&) {
            sampleFailed=true;
            throw;
        }
    }
    Halt interruption=Halt::None;
    void observe(const Json& e) { if(input.observe) input.observe(e); }
    void flush() {
        speaker.reset();
        headphones.reset();
        headphoneQueue.stop();
        input.clear();
        // The generated reply belongs only to this playback grant.
        // Keep the prepared question, not a reusable reply clip.
        std::vector<Block>().swap(peer.answer);
    }
    bool open(uint32_t now) {
        grant=input.grant;
        grant.capture=false;
        grant.playback=true;
        ++grant.stream;
        playbackWindow={now,10000};
        if(routes.current==Out::Headphones) {
            grant.device="headphones-01";
            grant.session="session-02";
            grant.privateSink=true;
            headphones.emplace(grant,VoiceDraft::Direction::Playback,routes.privacy);
        } else if(routes.current==Out::Vox && !routes.privacy) {
            speaker.emplace(mode,ticket,input.grant,grant,false,playbackWindow);
        } else return false;
        auto start=synthetic::event(grant,"playback.start");
        start["format"]="pcm_s16le_24000_mono";
        if(receive(start,now)!=Result::Start) return false;
        // Generate only the prepared synthetic line, never a recovered or
        // text-only answer. No reply synthesis before a playback grant.
        peer.answer=sample<24000>(peer.script.language,peer.script.answer);
        synthesized=true;
        return true;
    }
    void play(uint32_t now) {
        if(!playbackWindow.remaining(now)) { stop(Halt::Expired); return; }
        if(position<peer.answer.size()) {
            auto frame=synthetic::playbackFrame(grant,position,peer.answer[position]);
            if(receive(frame,now)!=Result::Frame ||
               (headphones && !headphoneQueue.play(now,false,100))) { stop(); return; }
            ++position;
            return;
        }
        auto end=synthetic::event(grant,"playback.end");
        end["frame_count"]=position;
        if(receive(end,now)!=Result::End) { stop(); return; }
        if(headphones) {
            headphoneQueue.stop(true);
            mode.completed(ticket,now); // remote sink never rearms Vox
        } else if(!speaker->finish(now)) { stop(); return; }
        flush();
    }
public:
    using Out=AudioRoutes::Output;
    explicit VirtualVox(FixturePeer& p,void (*trace)(const Json&)=nullptr):peer(p) {
        input.observe=trace;
        mode.link(true);
        mode.mute(false);
    }
    bool startTrial() {
        if(serial || external || !select(Out::Text)) return false;
        external=true;
        return true;
    }
    bool trial() const { return external; }
    bool used() const { return serial!=0; }
    bool trialFailed() const { return failed; }
    void failTrial() {
        if(!external) return;
        stop();
        routes.text.reset();
        failed=true;
    }
    const Vox& view() const { return mode.view(); }
    const DesktopRoutes& audio() const { return routes; }
    const BusProbe& sink(bool remote=false) const { return remote ? phones : local; }
    bool synthesizedReply() const { return synthesized; }
    bool needsSample() const { return sampleFailed || peer.question.empty(); }
    // Per-view bus writes, not synthesis, queued frames or audible output.
    unsigned replyBlocks(bool remote=false) const {
        return text() ? sink(remote).blocks-(remote ? priorPhones : priorLocal) : 0;
    }
    const RelayTurn* text() const { return routes.text ? &*routes.text : nullptr; }
    bool waiting() const { return text() && text()->state()!=Phase::Complete; }
    bool active() const { return mode.on(); }
    Halt halt() const { return interruption; }
    bool stopped() const { return halt()!=Halt::None; }
    bool remotePlaying() const { return bool(headphones); }
    unsigned buffered() const { return view().pending()+headphoneQueue.pending(); }
    bool guided() const { return next || !previous.empty(); }
    bool weatherGuide() const { return weather; }
    bool canCompare() const {
        return quiet==Quiet::Ambiguous && stayedSilent() && !muted && !stopped();
    }
    bool compareWeather() {
        if(!canCompare()) return false;
        // Keep only the prepared synthetic source, never captured blocks
        // or a reply stream. Each turn still needs a fresh grant and ID.
        auto question=peer.script;
        bool de=std::string_view(question.language)=="de";
        const Script today=de ? Script{"de","Wie wird das Wetter heute?","Heute ","Heute sind es zwölf Grad."} :
                                Script{"en","What is the weather today?","Today ","Today is sunny."};
        auto prepared=prepareQuestion(today);
        auto clip=std::move(peer.question);
        install(today,std::move(prepared));
        question.preview=de ? "Morgen " : "Tomorrow ";
        question.answer=de ? "Morgen werden es acht Grad." : "Tomorrow will be cloudy.";
        next.emplace(FollowUp{question,std::move(clip)});
        weather=true;
        return true;
    }
    Quiet silenceCase() const { return quiet; }
    bool stayedSilent() const {
        return ignored && !text() && !active() && !buffered() && !synthesized && peer.answer.empty() &&
               routes.submissions==priorSubmits && local.blocks==priorLocal && phones.blocks==priorPhones;
    }
    bool silence(Quiet which,bool de) {
        const char* category=which==Quiet::Unrelated ? "other-topic" :
                             which==Quiet::Thanks ? "closing" :
                             which==Quiet::Ambiguous ? "no-topic" : nullptr;
        if(!category) return false;
        for(const auto& sample:synthetic::h1) {
            if(sample.expected!=synthetic::Intent::Ignore || std::string_view(sample.category)!=category) continue;
            if(!choose({de ? "de" : "en",de ? sample.de : sample.en,"",""})) return false;
            quiet=which;
            return true;
        }
        return false;
    }
    const std::string& priorAnswer() const { return previous; }
    bool followReady() const {
        return next && !active() && !waiting() && text() && text()->reply()==peer.script.answer;
    }
    std::string_view nextQuestion() const { return followReady() ? next->line.question : ""; }
    bool finishedGuide() const { return guided() && text() && !waiting() && !active() && !followReady(); }
    bool canClear() const { return !active() && !waiting() && (text() || !previous.empty()); }
    // Drop the settled desktop view only. No chat cancellation, connection
    // change, output selection, request counter reset or new listening epoch.
    bool clearView() {
        if(!canClear()) return false;
        bool de=std::string_view(peer.script.language)=="de";
        if(weather) return silence(Quiet::Ambiguous,de);
        if(!previous.empty()) return scenario(true,de);
        routes.text.reset();
        peer.answer.clear();
        synthesized=false;
        interruption=Halt::None;
        return true;
    }
    bool scenario(bool guide,bool de) {
        if(active() || waiting()) return false;
        const auto* pair=de ? kiteDE : kiteEN;
        if(!guide) return choose(de ? german : english);
        // Prepare both before replacing the current view.
        auto first=prepareQuestion(pair[0]);
        auto second=prepareQuestion(pair[1]);
        install(pair[0],std::move(first));
        next.emplace(FollowUp{pair[1],std::move(second)});
        return true;
    }
    bool choose(Script line) {
        if(active() || waiting()) return false;
        install(line,prepareQuestion(line));
        return true;
    }
private:
    void install(Script line,synthetic::Clip clip) {
        sampleFailed=false;
        previous.clear();
        next.reset();
        quiet=Quiet::Off;
        weather=false;
        ignored=false;
        synthesized=false;
        routes.text.reset();
        interruption=Halt::None;
        peer.script=line;
        peer.question=std::move(clip);
        peer.answer.clear();
    }
public:
    bool begin(uint32_t now) {
        if(external && (used() || failed || routes.resolve()!=Out::Text)) return false;
        if(active() || waiting() || muted || finishedGuide() || needsSample()) return false;
        bool follow=followReady();
        if(!mode.ownerEnable(now,true)) return false;
        if(follow) {
            previous=text()->reply();
            peer.script=next->line;
            peer.question=std::move(next->question);
            next.reset();
        }
        routes.text.reset();
        ++serial;
        priorSubmits=routes.submissions;
        priorLocal=local.blocks;
        priorPhones=phones.blocks;
        ignored=false;
        auto id=std::string("example-")+(serial<10 ? "0" : "")+std::to_string(serial);
        input.grant={"fixture","vox-01","session-01",id,1,serial,true,false,false};
        sequence=position=0;
        ticket=0;
        previewed=synthesized=false;
        interruption=Halt::None;
        return true;
    }
    // Call only AFTER presenting the listening indicator for this epoch.
    uint64_t epoch() const { return mode.epoch(); }
    bool visible(uint64_t id,uint32_t now) {
        bool was=active();
        bool ok=mode.visible(id,true,now);
        if(was && !active()) stop(Halt::Display);
        return ok;
    }
    bool select(Out out,bool once=false) {
        if(out!=Out::Vox && out!=Out::Headphones && out!=Out::Text) return false;
        if(active()) stop(Halt::Route);
        return mode.selectOutput(routes.phrases[unsigned(out)],once);
    }
    bool canUndoOnce() const {
        return !active() && !waiting() && !routes.producing && routes.temporary;
    }
    bool undoOnce() {
        if(!canUndoOnce()) return false;
        // Do not reselect the persistent route: that could lift its hold.
        routes.temporary=false;
        return true;
    }
    void privacy() {
        if(active()) stop(Halt::Route);
        mode.setPrivate(!routes.privacy);
    }
    void availability() {
        bool was=active();
        mode.toggleAvailability();
        if(was && !active()) stop(Halt::Route);
    }
    void stop(Halt reason=Halt::Stop) {
        mode.stop();
        flush();
        interruption=reason;
    }
    void mute() {
        if(!muted) stop(Halt::Mute);
        muted=!muted;
        mode.mute(muted);
    }
    void reconnect() {
        stop(Halt::Reconnect);
        mode.link(false);
        mode.link(true);
        if(routes.text) routes.text->requestSnapshot();
    }
    bool receiveText(const Json& e) {
        if(!routes.text) return false;
        if(!routes.text->receive(e)) {
            // A gap or aggregate overflow detaches the reader. Retire
            // audio immediately and issue one read for this detachment;
            // late deltas in Waiting must not schedule another request.
            if(routes.text->state()==Phase::NeedSnapshot) {
                stop();
                routes.text->requestSnapshot();
            }
            return false;
        }
        if(routes.text->state()==Phase::Complete && routes.text->reply().empty()) stop();
        return true;
    }
    Result receive(const Json& e,uint32_t now) {
        if(!active() || (!speaker && !headphones)) return Result::Ignore;
        // A callback can run before the next simulated driver tick.
        // Reject old bindings before considering their callback clock
        // or recording earlier PCM in the current turn's fixture trace.
        if(speaker && !speaker->matches(e)) return Result::Ignore;
        if(headphones) {
            if(!headphones->matches(e)) return Result::Ignore;
            if(!playbackWindow.remaining(now)) { stop(Halt::Expired); return Result::Ignore; }
        }
        observe(e);
        auto result=speaker ? speaker->receive(e,now) :
            headphones->receivePlayback(e,[&](uint32_t n,const Block& b) {
            return headphoneQueue.push(n,b,now);
        });
        // The local bridge may have retired its grant during receive().
        // Release that bridge too, so it cannot block a later opt-in.
        if(!active() || result==Result::Fault || result==Result::Stop)
            stop(!playbackWindow.remaining(now) ? Halt::Expired : Halt::Stop);
        return result;
    }
    // Single serialized 20 ms host step. Never catch up by replaying input.
    void tick(uint32_t now) {
        if(!external && waiting() && now-endpoint>=1400) {
            if(!receiveText(peer.text(input.grant.request,true))) { stop(); return; }
        }
        if(!active()) return;
        auto prior=mode.epoch();
        bool queued=speaker && view().pending();
        mode.tick(now);
        if(!active()) {
            // Report the stage that retired this turn. Queue age itself
            // remains enforced by Output, not a second desktop timer.
            stop((speaker || headphones) && !playbackWindow.remaining(now) ? Halt::Expired :
                 queued ? Halt::Queue : Halt::Stop);
            return;
        }
        if(mode.epoch()) {
            if(!prior) return; // a new epoch still needs a presented frame
            Stereo16Bus data{};
            if(sequence<peer.question.size()) {
                auto& samples=peer.question[sequence];
                for(size_t i=0;i<samples.size();++i) data[i][0]=uint32_t(samples[i])<<16;
            }
            if(sequence>peer.question.size()+100 ||
               !mode.frame(mode.epoch(),sequence++,data,now)) { stop(); return; }
            if(mode.candidate()) {
                endpoint=now;
                ticket=mode.candidate();
            }
            return;
        }
        if(!ticket) return; // quiet guard after previous output
        auto elapsed=now-endpoint;
        if(!text() && elapsed>=400) {
            if(!input.ended || input.pcm.empty()) { stop(); return; }
            input.clear();
            Candidate admission(mode,input.grant,GrantWindow{endpoint,5000});
            if(quiet!=Quiet::Off) {
                // The selected fixture supplies the decision, not a local
                // classifier. Never construct a text turn for these cases.
                auto decision=quiet==Quiet::Unrelated ? demo::Context::OtherConversation :
                              quiet==Quiet::Thanks ? demo::Context::NoAnswerNeeded :
                              demo::Context::Uncertain;
                ignored=admission.resolve(ticket,input.grant,decision,now);
                if(!ignored) stop();
                return;
            }
            routes.text.emplace(input.grant.request,peer.script.question);
            if(!admission.resolve(ticket,input.grant,demo::Context::SpokenAnswer,now)) {
                routes.text.reset();
                stop();
                return;
            }
        }
        if(!text()) return;
        if(!external && !previewed && elapsed>=800 && waiting()) {
            previewed=receiveText(peer.text(input.grant.request,false));
            if(!previewed) { stop(); return; }
        }
        if(waiting()) return;
        if(text()->reply().empty() || !text()->playbackTicket()) { stop(); return; }
        if(external || routes.current==Out::Text) {
            mode.completed(ticket,now);
            return;
        }
        // Only the prepared synthetic line has matching generated audio.
        if(text()->reply()!=peer.script.answer) { stop(); return; }
        if(!speaker && !headphones) {
            // Synthesis is synchronous. Keep the grant anchored here, but
            // let the next checked host step deliver the first new frame.
            try {
                if(!open(now)) stop();
            } catch(const SampleFailure&) {
                stop(Halt::Synthesis);
                throw;
            }
            return;
        }
        play(now);
    }
};
}
