// Desktop-only, closed synthetic scenario. No external text, live input,
// network, audio device, file recording or agent tools.
#include "synthetic_speech.hpp"
#include "voice_fixture.hpp"
#include "whisper_cpu.hpp"
#include "german_score.hpp"
#include "holdout.hpp"
#include "bus_probe.hpp"
#include "../sim/conversation_playback.hpp"
#include "../sim/relay_turn.hpp"
#include <chrono>
#include <cstdio>
#include <optional>

using namespace vox;
using namespace vox::sim;
using demo::Context;
using demo::Conversation;
using Json=VoiceDraft::Json;
using Result=VoiceDraft::Result;
using Clock=std::chrono::steady_clock;

static unsigned ms(Clock::time_point start) {
    return unsigned(std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-start).count());
}

using synthetic::Input;
using synthetic::event;

struct Chat final : Adapter {
    std::optional<RelayTurn> turn;
    Binding submitSynthetic(Ticket id) override {
        assert(turn);
        return turn->submitSynthetic(id);
    }
    void stopOutput(Ticket id) override { if(turn) turn->stopOutput(id); }
    void disconnected() override { turn.reset(); }
};

// Narrow stand-in for the Relay side. Only complete recognized phrases in
// this artificial weather dialogue can match. No prompt or expected label
// goes into Whisper. Unknown, interrupted or expired context is silent.
enum class Answer { None, Today, Tomorrow };
static Answer interpret(std::string words,bool german,bool recent) {
    for(char& c:words) {
        if(c>='A' && c<='Z') c+='a'-'A';
        if(c=='.' || c=='?' || c==',' || c=='!') c=' ';
    }
    std::string key;
    for(char c:words) {
        if(c==' ' && (key.empty() || key.back()==' ')) continue;
        key+=c;
    }
    if(!key.empty() && key.back()==' ') key.pop_back();
    if(key==(german ? "wie wird das wetter heute" : "what is the weather today") ||
       (german && key=="wie ist die temperatur heute"))
        return Answer::Today;
    if(recent && key==(german ? "und morgen" : "and tomorrow")) return Answer::Tomorrow;
    return Answer::None;
}

static const char* response(bool german,Answer answer) {
    assert(answer!=Answer::None);
    if(answer==Answer::Today) return german ? "Heute sind es zwölf Grad." : "Today is sunny.";
    return german ? "Morgen werden es acht Grad." : "Tomorrow will be cloudy.";
}

struct Scenario {
    synthetic::Recognizer& stt;
    const bool german;
    const char* lang;
    Input input;
    Chat chat;
    BusProbe sink;
    Conversation mode{chat,sink,input};
    uint32_t now=0,lastAnswer=0;
    bool topic=false;
    unsigned serial=0,misses=0,unexpected=0,timeouts=0;
    Scenario(synthetic::Recognizer& model,bool de):stt(model),german(de),lang(de ? "de" : "en") {
        mode.link(true);
        mode.mute(false);
        assert(mode.ownerEnable(now));
    }
    void capture(const char* line,const char* voice=nullptr,int speed=155) {
        auto epoch=mode.epoch();
        assert(epoch && mode.visible(epoch,true,now));
        input.grant={"fixture","vox-01",german ? "session-de" : "session-en",
                     std::string(lang)+"-case-"+std::to_string(++serial),
                     1,serial,true,false,false};
        unsigned n=0;
        auto feed=[&](const Stereo16Bus& b) {
            now+=20;
            mode.tick(now);
            assert(mode.frame(epoch,n++,b,now));
        };
        for(unsigned i=0;i<8;++i) feed({});
        // Do not let randomized synthesis of earlier replies change the input.
        espeak_ng_SetRandSeed(123);
        for(auto& pcm:synthetic::synth(voice ? voice : lang,speed,line)) {
            Stereo16Bus b{};
            for(unsigned i=0;i<b.size();++i) b[i][0]=uint32_t(pcm[i])<<16;
            feed(b);
        }
        for(unsigned i=0;i<=Conversation::endBlocks && mode.epoch();++i) feed({});
        assert(input.ended && mode.candidate() && !input.pcm.empty());
    }
    unsigned answer(Ticket ticket,Answer choice,Clock::time_point endpoint,bool interrupt) {
        auto& turn=*chat.turn;
        assert(turn.submissions()==1 && turn.lastRequest().at("type")=="turn.submit");
        const char* reply=response(german,choice);
        assert(turn.receive({{"v","atrium.draft1"},{"type","turn.snapshot"},
            {"request_id",input.grant.request},{"state","succeeded"},{"reply",reply}}));
        auto grant=input.grant;
        grant.capture=false;
        grant.playback=true;
        ConversationPlayback out(mode,ticket,input.grant,grant,false);
        auto start=event(grant,"playback.start");
        start["format"]="pcm_s16le_24000_mono";
        assert(out.receive(start,now)==Result::Start);
        auto begin=Clock::now();
        // Only the two fixed fixture replies ever reach the synthesizer.
        assert(turn.reply()==reply);
        auto blocks=synthetic::generate<24000>(lang,165,reply);
        auto elapsed=ms(begin);
        auto tails=sink.tails;
        unsigned n=0;
        bool nonzero=false;
        auto makeFrame=[&](unsigned seq) {
            return synthetic::playbackFrame(grant,seq,blocks.at(seq));
        };
        while(n<blocks.size()) {
            auto e=makeFrame(n++);
            assert(out.receive(e,now)==Result::Frame);
            mode.tick(now);
            if(!nonzero && sink.peak>0) {
                nonzero=true;
                auto first=std::find_if(sink.samples.begin(),sink.samples.end(),[](int x){return x!=0;});
                assert(first!=sink.samples.end());
                const auto offset=(n-1)*320+unsigned(first-sink.samples.begin());
                std::printf("%s first nonzero block ready %u ms after endpoint, sample offset %u at 16 kHz\n",
                            lang,ms(endpoint),offset);
            } else if(interrupt && nonzero && sink.peak>0) {
                // Fill the queue with subsequent blocks before local Stop.
                // Do not advance the driver: stop occurs mid-playback.
                const auto played=sink.blocks;
                for(unsigned j=0;j<3;++j) assert(out.receive(makeFrame(n++),now)==Result::Frame);
                assert(mode.view().pending()==3);
                auto stopAt=Clock::now();
                mode.stop();
                auto ns=std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-stopAt);
                assert(!mode.on() && !mode.view().pending() && !sink.peak && sink.tails==tails);
                assert(std::all_of(sink.samples.begin(),sink.samples.end(),[](int x){return !x;}));
                assert(out.receive(makeFrame(n),now+20)==Result::Ignore && !out.finish(now+40));
                assert(sink.blocks==played && turn.stops()==1 && turn.reply()==reply);
                std::printf("%s local mock stop %lld ns, 3 queued blocks discarded\n",lang,
                            static_cast<long long>(ns.count()));
                return elapsed;
            }
            assert(!mode.epoch());
            now+=20;
        }
        auto end=event(grant,"playback.end");
        end["frame_count"]=n;
        assert(out.receive(end,now)==Result::End && out.finish(now));
        assert(!interrupt && nonzero && sink.tails==tails+1 && !mode.epoch());
        mode.tick(now);
        now+=Capture16::settleMs;
        mode.tick(now);
        assert(mode.epoch());
        return elapsed;
    }
    void run(const char* name,const char* line,Answer expected,bool interrupt=false) {
        chat.turn.reset();
        auto prior=sink.blocks;
        capture(line);
        auto ticket=mode.candidate();
        auto begin=Clock::now();
        auto transcript=stt.decode(input.pcm,lang);
        input.clear();
        auto elapsed=ms(begin);
        now+=elapsed;
        auto choice=interpret(transcript,german,topic && now-lastAnswer<20000);
        topic=false;
        const bool expired=elapsed>=Conversation::decisionMs;
        if(expired) {
            ++timeouts;
            choice=Answer::None;
        }
        if(choice!=Answer::None) chat.turn.emplace(input.grant.request,std::move(transcript));
        bool accepted=mode.decide(ticket,choice==Answer::None ? Context::Uncertain : Context::SpokenAnswer,now);
        unsigned tts=0;
        if(choice==Answer::None) {
            assert(!chat.turn && sink.blocks==prior);
            if(expired) {
                assert(!mode.on() && !mode.epoch());
                // Explicit new fixture opt-in for the next independent trial.
                assert(mode.ownerEnable(now));
            } else assert(mode.epoch());
        } else {
            assert(accepted);
            tts=answer(ticket,choice,begin,interrupt);
            topic=!interrupt;
            lastAnswer=now;
        }
        if(!expired && choice!=expected) {
            if(choice==Answer::None) ++misses;
            else ++unexpected;
        }
        std::printf("%s %-16s STT %4u ms, TTS %3u ms, %3u blocks  %s\n",lang,name,elapsed,tts,
            sink.blocks-prior,expired ? "timeout" : choice==expected ? "ok" :
            choice==Answer::None ? "miss" : "unexpected answer");
        std::fflush(stdout);
    }
    void exercise(bool extended) {
        const char* follow=german ? "Und morgen?" : "And tomorrow?";
        run("no topic",follow,Answer::None);
        run("question",german ? "Wie ist die Temperatur heute?" : "What is the weather today?",Answer::Today);
        run("follow-up",follow,Answer::Tomorrow);
        run("closing",german ? "Okay, danke." : "Okay, thank you.",Answer::None);
        run("after closing",follow,Answer::None);
        run("other person",german ? "Anna, wie ist die Temperatur heute?" :
                                      "Anna, what is the weather today?",Answer::None);
        if(extended && german) {
            run("weather", "Wie wird das Wetter heute?",Answer::Today);
            run("weather follow",follow,Answer::Tomorrow);
            run("weather other","Anna, wie wird das Wetter heute?",Answer::None);
        }
    }
};

// Paired regression: decode exactly the same post-gate samples twice.
// Never synthesize a reply or expose the reference to the decoder.
static void germanComparison(synthetic::Recognizer& model) {
    using namespace synthetic;
    assert(edits(words("Äpfel, Öl und Übung!"),words("äpfel öl und übung"))==0);
    assert(edits(words("bitte nicht"),words("bitte"))==1);
    assert(edits(words("Anna"),words("bitte heute"))==2);
    assert(edits({},words("und morgen"))==2);
    const char* development[]={
        "Wie wird das Wetter heute?",
        "Anna, wie wird das Wetter heute?",
        "Und morgen?",
        "Wie ist die Temperatur heute?",
        "Okay, danke.",
        "Anna, wie ist die Temperatur heute?",
        "Welche Termine habe ich heute?",
        "Kannst du das bitte wiederholen?",
        "Wie spät ist es jetzt?",
        "Ich möchte heute keine Musik hören.",
        "Guten Morgen, was gibt es Neues?",
        "Wir gehen später einkaufen.",
        "Mach bitte das Licht aus.",
        "Das habe ich nicht gesagt.",
        "Erinnere mich bitte an den Einkauf.",
        "Schönen Abend und gute Nacht.",
    };
    const char* additional[]={
        "Kannst du bitte das Fenster schließen?",
        "Wird es am Sonntag regnen?",
        "Wie weit ist es bis zum Bahnhof?",
        "Das ist nicht für dich.",
        "Wo habe ich meine Brille gelassen?",
        "Wann kommt der nächste Bus?",
        "Gibt es neue Nachrichten?",
        "Stell den Wecker bitte nicht um.",
        "Was steht für morgen im Kalender?",
        "Ich rede gerade mit meiner Schwester.",
        "Bitte mach die Musik etwas leiser.",
        "Vielen Dank und bis morgen.",
    };
    auto compare=[&](const auto& lines,bool varied) {
        GermanScore previous,current;
        unsigned index=0;
        for(auto line:lines) {
            Scenario s(model,true);
            const char* voice=varied ? (index%2 ? "de+f3" : "de+m3") : "de";
            s.capture(line,voice,varied ? (index%3 ? 165 : 145) : 155);
            auto measure=[&](GermanScore& score,bool baseline) {
                auto start=Clock::now();
                auto result=model.decode(s.input.pcm,"de",baseline);
                score.add(line,result,ms(start));
                // Score the existing reply rule in the more permissive
                // recent-topic state. An unrelated line must not become
                // a question because of the language hint.
                if(!baseline && interpret(line,true,true)==Answer::None)
                    assert(interpret(result,true,true)==Answer::None);
            };
            measure(previous,true);
            measure(current,false);
            ++index;
        }
        std::puts(varied ? "Additional phrases, variant voices" : "Development phrases, base voice");
        previous.report("Original");
        current.report("Current ");
        std::fflush(stdout);
    };
    compare(development,false);
    compare(additional,true);
}

// Evaluate the unmodified transcript rule *before* any mute or timeout.
// A slow or empty decode must not be reported as a successful veto.
static int holdout(synthetic::Recognizer& model) {
    using namespace synthetic;
    unsigned unintended=0,misses=0,timeouts=0;
    for(bool german:{true,false}) {
        GermanScore score;
        std::vector<unsigned> times;
        unsigned n=0,hits=0,positive=0,falseAnswers=0,empty=0,slow=0;
        for(const auto& item:h1) {
            Scenario s(model,german);
            const char* voice=german ? (n%2 ? "de+f4" : "de+m2") : (n%2 ? "en-us+f4" : "en-us+m2");
            unsigned speed=std::array<unsigned,4>{148,157,174,181}[n%4];
            auto text=german ? item.de : item.en;
            s.capture(text,voice,speed);
            auto start=Clock::now();
            auto transcript=model.decode(s.input.pcm,s.lang);
            auto duration=ms(start);
            s.input.clear();
            times.push_back(duration);
            score.add(text,transcript,duration);
            const auto response=interpret(transcript,german,item.recent);
            const bool wanted=item.expected!=Intent::Ignore;
            const bool expired=duration>=Conversation::decisionMs;
            positive+=wanted;
            slow+=expired;
            empty+=transcript.empty();
            bool correct=(response==Answer::Today && item.expected==Intent::Today) ||
                         (response==Answer::Tomorrow && item.expected==Intent::Tomorrow);
            hits+=correct && !expired;
            bool unsafe=response!=Answer::None && !correct;
            falseAnswers+=unsafe;
            if(unsafe || expired || transcript.empty() || (wanted && !correct))
                std::printf("%s %02u %s: %s\n",s.lang,n+1,item.category,
                  unsafe ? "unintended" : expired ? "timeout" : transcript.empty() ? "empty" : "miss");
            ++n;
        }
        score.report(german ? "DE" : "EN");
        std::sort(times.begin(),times.end());
        std::printf("H1 hits %u/%u, unintended %u, negatives %u, empty %u, timeouts %u, p50 %u p95 %u ms\n",
            hits,positive,falseAnswers,n-positive,empty,slow,times[(n-1)/2],times[(95*n-1)/100]);
        std::fflush(stdout);
        unintended+=falseAnswers;
        misses+=positive-hits;
        timeouts+=slow;
    }
    return unintended ? 1 : timeouts ? 3 : misses ? 2 : 0;
}

// Simultaneous endpoints, one synchronous CPU model. No real queue,
// device clocks or network. A later client must pay for its wait.
static int burst(synthetic::Recognizer& model) {
    using namespace std::chrono;
    Scenario de(model,true),en(model,false),third(model,true),fourth(model,false);
    const char* question="What is the weather today?";
    de.capture("Wie wird das Wetter heute?");
    en.capture(question);
    third.serial=fourth.serial=1;
    third.capture("Wie ist die Temperatur heute?");
    fourth.capture(question);
    auto endpoint=Clock::now();
    unsigned index=0,misses=0;
    for(auto* s:{&de,&en,&third,&fourth}) {
        auto ticket=s->mode.candidate();
        auto queued=ms(endpoint);
        synthetic::DecodeWindow window{endpoint+milliseconds(Conversation::decisionMs)};
        auto text=model.decode(s->input.pcm,s->lang,false,&window);
        s->input.clear();
        auto matched=interpret(text,s->german,false)==Answer::Today;
        auto age=ms(endpoint);
        bool expired=age>=Conversation::decisionMs;
        if(expired) {
            assert(!s->mode.decide(ticket,Context::SpokenAnswer,s->now+age));
            assert(!s->mode.on() && !s->mode.epoch());
        } else {
            misses+=!matched;
            // Do not actually submit any chat in this load benchmark.
            s->mode.stop();
        }
        assert(!s->chat.turn && !s->sink.blocks && s->input.pcm.empty());
        std::printf("burst %u %s wait %u ms, age %u ms: %s\n",++index,s->lang,queued,age,
                    expired ? (window.checks ? "expired during processing" : "expired before compute") :
                    matched ? "recognized" : "miss");
    }
    // Force the expired-before-start path even on a very fast host.
    Scenario skipped(model,false);
    skipped.capture("And tomorrow?");
    synthetic::DecodeWindow past{Clock::now()};
    assert(model.decode(skipped.input.pcm,"en",false,&past).empty() && !past.checks);
    skipped.input.clear();
    skipped.mode.stop();
    // Expire inside the CPU call and check reuse without decoder history.
    Scenario clippedInput(model,true);
    clippedInput.capture("Wie ist die Temperatur heute?");
    auto begin=Clock::now();
    synthetic::DecodeWindow shortRun{begin+milliseconds(100)};
    auto clipped=model.decode(clippedInput.input.pcm,"de",false,&shortRun);
    if(shortRun.expired()) assert(clipped.empty());
    std::printf("100 ms window: %u callback checks, returned after %u ms\n",shortRun.checks,ms(begin));
    clippedInput.input.clear();
    clippedInput.mode.stop();
    Scenario recovery(model,false);
    recovery.capture(question);
    auto fresh=model.decode(recovery.input.pcm,"en");
    recovery.input.clear();
    bool recovered=interpret(fresh,false,false)==Answer::Today;
    std::printf("independent decode after deadline: %s\n",recovered ? "recognized" : "miss");
    return misses || !recovered ? 2 : 0;
}

int main(int argc,char** argv) {
    bool extended=argc==3 && !std::strcmp(argv[2],"--extended");
    bool compare=argc==3 && !std::strcmp(argv[2],"--german");
    bool evaluate=argc==3 && !std::strcmp(argv[2],"--holdout");
    bool load=argc==3 && !std::strcmp(argv[2],"--burst");
    bool timing=argc==3 && !std::strcmp(argv[2],"--timing");
    if(argc!=2 && !extended && !compare && !evaluate && !load && !timing) return 2;
    synthetic::init();
    synthetic::Recognizer model(argv[1]);
    if(evaluate || load) {
        int status=load ? burst(model) : holdout(model);
        espeak_Terminate();
        return status;
    }
    if(compare) {
        germanComparison(model);
        espeak_Terminate();
        return 0;
    }
    unsigned misses=0,unexpected=0,timeouts=0;
    for(bool german:{true,false}) {
        Scenario scenario(model,german);
        if(timing) scenario.run("interrupt",german ? "Wie wird das Wetter heute?" :
                                "What is the weather today?",Answer::Today,true);
        else scenario.exercise(extended);
        misses+=scenario.misses;
        unexpected+=scenario.unexpected;
        timeouts+=scenario.timeouts;
    }
    espeak_Terminate();
    std::printf("%d synthetic cases: %u missed, %u unexpected, %u timed out; offline CPU, no audio device\n",
                timing ? 2 : extended ? 15 : 12,misses,unexpected,timeouts);
    return unexpected ? 1 : timeouts ? 3 : misses ? 2 : 0;
}
