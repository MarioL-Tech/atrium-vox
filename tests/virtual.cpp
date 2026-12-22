#include "../sim/virtual.hpp"
#include "projected.hpp"
#include <iostream>
#include <limits>
#include <fcntl.h>
#include <set>
#include <sys/stat.h>
#include <unistd.h>

using namespace vox;
using namespace vox::sim;
using Out=VirtualVox::Out;
using Result=VoiceDraft::Result;
static std::vector<Json> trace;
static void record(const Json& e) { trace.push_back(e); }

struct Run {
    FixturePeer peer;
    VirtualVox app{peer,record};
    uint32_t now=0;
    Run() { peer.prepare(german); }
    void step() {
        now+=20;
        if(app.epoch()) assert(app.visible(app.epoch(),now));
        app.tick(now);
    }
    void begin() {
        trace.clear();
        assert(app.begin(now) && !app.begin(now));
        assert(app.view().state()==State::Listening || app.view().state()==State::Settling);
    }
    void preview() {
        begin();
        for(unsigned n=0;n<400;++n) {
            step();
            if(app.text() && !app.text()->provisional().empty()) break;
        }
        assert(app.view().state()==State::Processing && app.text() && !app.epoch());
        assert(app.text()->submissions()==1 && app.text()->provisional()==peer.script.preview);
        assert(app.text()->lastRequest()["message"]==peer.script.question && app.text()->reply().empty());
    }
    void finish() {
        for(unsigned n=0;n<600 && (app.active() || app.waiting());++n) step();
        assert(!app.active() && !app.waiting() && !app.epoch());
        assert(peer.answer.empty());
        assert(app.text() && app.text()->submissions()==1 && app.text()->reply()==peer.script.answer);
        assert(!app.receiveText(peer.text(app.text()->lastRequest()["request_id"],true)));
        assert(!app.view().pending() && !app.sink().peak && !app.sink(true).peak);
    }
    void signal(bool remote) {
        for(unsigned n=0;n<300 && !app.sink(remote).peak;++n) step();
        assert(app.sink(remote).peak && app.remotePlaying()==remote && !app.epoch());
        if(!remote) assert(app.view().state()==State::Speaking);
    }
};

// Fixed local comparison data, never input to synthesis. Check the whole
// fixture before sending any bytes to the optional independent reader.
static bool matchingFixture(const Json& expected) {
    int dir=open("tests",O_RDONLY|O_DIRECTORY|O_NOFOLLOW);
    if(dir<0) return false;
    int fd=openat(dir,"relay-draft1.json",O_RDONLY|O_NONBLOCK|O_NOFOLLOW);
    close(dir);
    if(fd<0) return false;
    struct stat info{};
    char bytes[4097];
    bool regular=!fstat(fd,&info) && S_ISREG(info.st_mode) && info.st_nlink==1 &&
                 info.st_size>0 && info.st_size<=4096;
    auto n=regular ? read(fd,bytes,sizeof bytes) : -1;
    close(fd);
    if(n<=0 || n!=info.st_size || std::memchr(bytes,0,n)) return false;
    using Event=Json::parse_event_t;
    std::set<std::string> keys;
    try {
        auto actual=Json::parse(bytes,bytes+n,[&](int depth,Event event,Json& value) {
            if(depth>2 || (event==Event::key && !keys.insert(value.get<std::string>()).second))
                throw std::invalid_argument("fixture structure");
            if(event==Event::object_start) keys.clear();
            return true;
        });
        return actual==expected && actual.at(1).at("sequence").is_number_integer();
    } catch(const std::exception&) { return false; }
}

static bool emit(bool interrupt) {
    Run run;
    auto& a=run.app;
    a.privacy();
    assert(a.select(Out::Headphones));
    if(interrupt) {
        run.begin();
        a.stop();
        run.peer.prepare(english);
    }
    run.preview();
    run.signal(true);
    assert(!a.sink().blocks);
    if(!interrupt) {
        Json get={{"v","atrium.draft1"},{"type","turn.get"},{"request_id","example-01"}};
        if(!matchingFixture(Json::array({a.text()->lastRequest(),run.peer.text("example-01",false),
                                         get,a.text()->finalSnapshot()}))) {
            a.stop();
            std::fputs("Virtual Vox: run from the project root with the original tests/relay-draft1.json.\n",stderr);
            return false;
        }
    } else {
        auto n=trace.back().at("sequence").get<unsigned>();
        VoiceGrant dst{"fixture","headphones-01","session-02","example-02",1,3,false,true,true};
        auto late=synthetic::playbackFrame(dst,n+1,run.peer.answer.at(n+1));
        assert(a.receive(late,run.now)==Result::Frame);
        auto delayed=synthetic::playbackFrame(dst,n+2,run.peer.answer.at(n+2));
        auto stop=late;
        stop.erase("audio");
        stop.erase("sequence");
        stop["type"]="playback.stop";
        stop["reason"]="user";
        assert(a.receive(stop,run.now)==Result::Stop);
        assert(!a.active() && !a.sink(true).peak);
        assert(run.peer.answer.empty() && a.receive(delayed,run.now)==Result::Ignore);
        trace.push_back(delayed);
    }
    run.finish();
    for(auto& e:trace) std::cout<<e.dump()<<'\n';
    return true;
}

// Trusted, decoded reader traces, never user speech or synthesis input.
// Pause the scripted clock at submit; only supplied T1 callbacks may settle.
static bool readers(const Json& cases) {
    if(!cases.is_array() || cases.empty() || cases.size()>16) return false;
    const bool pair=cases.size()==2 && cases.at(0).at("request_id")=="example-01" &&
                    cases.at(1).at("request_id")=="example-02";
    std::optional<Run> session;
    for(const auto& item:cases) {
        bool second=pair && session.has_value();
        if(!second) session.emplace();
        auto& run=*session;
        auto& app=run.app;
        if(second && !app.choose(english)) return false;
        if(!app.select(Out::Text)) return false;
        run.begin();
        for(unsigned n=0;n<400 && !app.text();++n) run.step();
        auto* turn=app.text();
        if(!turn || turn->lastRequest().at("message")!=run.peer.script.question ||
           turn->lastRequest().at("request_id")!=item.at("request_id") ||
           app.audio().current!=Out::Text || !turn->provisional().empty()) return false;
        Json observations=Json::array();
        const auto& steps=item.at("steps");
        if(!steps.is_array() || steps.size()>512) return false;
        for(const auto& step:steps) {
            const auto& op=step.at("op");
            if(op=="receive") app.receiveText(step.at("event"));
            else if(op=="disconnect") app.reconnect();
            else if(op=="observe") {
                Json recovery=turn->state()==RelayTurn::Phase::Waiting ? turn->lastRequest() : Json(nullptr);
                observations.push_back({{"preview",turn->provisional()},{"final",turn->finalSnapshot()},
                                        {"recovery",recovery}});
            } else return false;
        }
        if(observations.empty() || observations!=item.at("expected") ||
           turn->state()!=RelayTurn::Phase::Complete || !turn->provisional().empty()) return false;
        run.step();
        if(app.active() || app.epoch() || app.view().pending() || app.sink().blocks ||
           app.sink(true).blocks || turn->submissions()!=1 || app.audio().submissions!=(second ? 2u : 1u) ||
           app.audio().producing || app.synthesizedReply() || !run.peer.answer.empty() || trace.empty() ||
           trace.back().at("type")!="capture.end" ||
           (turn->lastRequest().at("type")=="turn.submit" && turn->stops())) return false;
    }
    return true;
}

// A damaged preview requests the saved result, not a second submission.
// Exercise the live controller clock as well as decoded callback traces.
static void brokenPreview() {
    for(bool overflow:{false,true}) for(auto out:{Out::Vox,Out::Headphones,Out::Text}) {
        Run run;
        auto& app=run.app;
        assert(app.select(out));
        if(out==Out::Headphones) app.privacy();
        run.preview();
        auto* turn=app.text();
        const auto id=turn->lastRequest().at("request_id").get<std::string>();
        auto next=run.peer.text(id,false);
        next["sequence"]=2;
        if(overflow) {
            next["text"]=std::string(8192-turn->provisional().size(),'a');
            assert(app.receiveText(next) && turn->provisional().size()==8192);
        }
        auto damaged=next;
        damaged["sequence"]=3;
        damaged["text"]="x";
        assert(!app.receiveText(damaged));
        assert(turn->state()==RelayTurn::Phase::Waiting && turn->provisional().empty());
        assert(turn->lastRequest().at("type")=="turn.get" && turn->lastRequest().at("request_id")==id);
        assert(turn->snapshotRequests()==1);
        assert(!turn->playbackTicket() && !app.active() && !app.epoch() && !app.begin(run.now));
        auto running=run.peer.text(id,true);
        running.erase("reply");
        running["state"]="running";
        assert(!app.receiveText(running) && !app.receiveText(next) && !app.receiveText(damaged));
        assert(!app.receiveText(run.peer.text("other",true)) && turn->provisional().empty());
        run.finish();
        assert(!app.receiveText(next) && turn->reply()==german.answer && turn->snapshotRequests()==1);
        assert(!app.sink().blocks && !app.sink(true).blocks && !app.synthesizedReply());
        assert(trace.back().at("type")=="capture.end" && app.audio().submissions==1);
        run.begin();
        assert(app.epoch() && app.audio().submissions==1);
        app.stop();
    }
}

template<unsigned Hz>
static void checkSpeechPacking() {
    constexpr long n=Hz/50;
    std::vector<float> samples(n+2,0.f);
    auto pack=[&](long count,double expected) { return synthetic::packSpeech<Hz>(samples,count,expected); };
    assert(pack(n,n).empty());
    samples[0]=1.f/65536; // rounds toward zero in signed PCM16
    assert(pack(n,n).empty());
    samples[0]=-0.5f;
    samples[n]=0.5f;
    assert(pack(n/2,n).empty() && pack(n+2,n).empty());
    assert(pack(-1,n).empty() && pack(n+3,n+3).empty());
    auto clip=pack(n+1,n+0.25);
    assert(clip.size()==2 && clip[0][0]==-16384 && clip[1][0]==16384 && !clip[1][1]);
    assert(pack(n,n+1).size()==1 && pack(n+1,n).size()==2);
    samples[n]=std::numeric_limits<float>::quiet_NaN();
    assert(pack(n+1,n+1).empty() && pack(n,n).size()==1);
}

static void generationFailure() {
    checkSpeechPacking<16000>();
    checkSpeechPacking<24000>();
    // Drop the synthetic source rate after preflight. No provider or
    // external audio input is involved. Restore before testing recovery.
    auto fail=[](auto operation) {
        int saved=synthetic::rate;
        synthetic::rate=0;
        bool refused=false;
        try { operation(); }
        catch(const SampleFailure&) { refused=true; }
        synthetic::rate=saved;
        assert(refused);
    };
    Run run;
    auto& app=run.app;
    assert(app.select(Out::Text,true));
    auto original=run.peer.question;
    fail([&]{ app.scenario(true,false); });
    assert(app.needsSample() && !app.begin(run.now) && !app.guided());
    assert(run.peer.question==original && app.audio().oneShot() && !app.audio().submissions);
    assert(app.silence(VirtualVox::Quiet::Ambiguous,true));
    run.begin();
    for(unsigned n=0;n<400 && app.active();++n) run.step();
    assert(app.canCompare());
    original=run.peer.question;
    fail([&]{ app.compareWeather(); });
    assert(run.peer.question==original && app.needsSample() && !app.begin(run.now));
    assert(app.canCompare() && app.compareWeather() && !app.needsSample());
    assert(app.audio().oneShot() && !app.audio().submissions);
    for(auto out:{Out::Vox,Out::Headphones}) {
        Run reply;
        auto& a=reply.app;
        assert(a.select(out));
        reply.preview();
        fail([&]{ for(unsigned n=0;n<50 && a.waiting();++n) reply.step(); });
        assert(a.halt()==VirtualVox::Halt::Synthesis && !a.active() && !a.buffered());
        assert(!a.synthesizedReply() && !a.replyBlocks() && !a.replyBlocks(true));
        reply.finish();
        assert(a.audio().submissions==1 && a.text()->reply()==german.answer);
        reply.preview();
        reply.finish();
        assert(a.audio().submissions==2 && a.replyBlocks(out==Out::Headphones));
    }
    std::puts("PASS: incomplete samples refused, retained text and explicit recovery");
}

// Synthesis can occupy a whole host step. No frame has arrived yet;
// only delay AFTER insertion counts against the 60 ms queue lifetime.
static void firstBlock() {
    using Halt=VirtualVox::Halt;
    {
        Run run;
        auto& app=run.app;
        run.begin();
        auto epoch=app.epoch();
        assert(app.visible(epoch,run.now));
        assert(!app.visible(epoch+1,run.now+120) && app.halt()==Halt::None);
        run.now+=120;
        assert(!app.visible(epoch,run.now) && app.halt()==Halt::Display && !app.active());
        run.begin();
        assert(app.halt()==Halt::None && app.epoch()!=epoch);
        app.stop();
        assert(app.halt()==Halt::Stop);
    }
    enum Cut { Stop, Mute, Route, Disconnect, Expiry };
    for(bool remote:{false,true}) for(auto cut:{Stop,Mute,Route,Disconnect,Expiry}) {
        Run run;
        auto& app=run.app;
        if(remote) { app.privacy(); assert(app.select(Out::Headphones)); }
        run.preview();
        for(unsigned n=0;n<50 && app.waiting();++n) run.step();
        assert(app.active() && !app.buffered() && !run.peer.answer.empty());
        assert(trace.back().at("type")=="playback.start");
        auto late=trace.back();
        late.erase("format");
        late["type"]="playback.frame";
        late["sequence"]=0;
        late["audio"]=std::string(1280,'A');
        switch(cut) {
        case Stop: app.stop(); break; // also used by SDL focus loss
        case Mute: app.mute(); break;
        case Route:
            if(remote) app.availability();
            else assert(app.select(Out::Text));
            break;
        case Disconnect: app.reconnect(); break;
        case Expiry: run.now+=10000; app.tick(run.now); break;
        }
        assert(app.halt()==(cut==Stop ? Halt::Stop : cut==Mute ? Halt::Mute :
               cut==Route ? Halt::Route : cut==Disconnect ? Halt::Reconnect : Halt::Expired));
        assert(!app.active() && !app.epoch() && !app.buffered());
        assert(app.synthesizedReply() && run.peer.answer.empty());
        assert(app.receive(late,run.now)==Result::Ignore);
        if(cut==Mute) app.mute();
        if(cut==Route && remote) app.availability();
        run.step();
        assert(app.receive(late,run.now)==Result::Ignore);
        assert(trace.back().at("type")=="playback.start");
        assert(!app.active() && !app.buffered() && !app.sink().blocks && !app.sink(true).blocks);
        assert(!app.sink().tails && !app.sink(true).tails);
        assert(!app.replyBlocks() && !app.replyBlocks(true));
        assert(app.text()->reply()==german.answer && app.audio().submissions==1);
    }
    for(bool remote:{false,true}) for(unsigned delay:{59u,60u,75u,10000u}) {
        Run run;
        auto& app=run.app;
        if(remote) assert(app.select(Out::Headphones));
        run.preview();
        for(unsigned n=0;n<50 && app.waiting();++n) run.step();
        assert(app.active() && !run.peer.answer.empty() && !app.buffered());
        assert(trace.back().at("type")=="playback.start" && !app.sink(remote).blocks);
        const auto opened=run.now;
        app.tick(opened+delay);
        if(delay<10000) {
            assert(app.active() && app.buffered()==unsigned(!remote));
            assert(app.sink(remote).blocks==unsigned(remote));
            app.tick(opened+delay+delay);
            assert(app.active()==(remote || delay<60));
            assert(app.halt()==(remote || delay<60 ? Halt::None : Halt::Queue));
            assert(app.sink(remote).blocks==(remote ? 2u : unsigned(delay<60)));
        }
        app.tick(opened+10000);
        assert(!app.active() && !app.buffered() && !app.sink(remote).tails);
        assert(app.text()->reply()==german.answer && app.audio().submissions==1);
    }
}

// Compare the same bounded grant at ordinary uptime, crossing the counter
// after expiry, while still valid, and before the grant even opens.
static void playbackClock() {
    // Measure the synthetic question length rather than assuming a
    // particular synthesizer version will always open at the same tick.
    auto open=[](Run& run,uint32_t base,bool remote) {
        run.now=base;
        if(remote) {
            run.app.privacy();
            assert(run.app.select(Out::Headphones));
        }
        run.preview();
        for(unsigned n=0;n<50 && run.app.waiting();++n) run.step();
        assert(run.app.active() && run.app.remotePlaying()==remote);
        assert(trace.back().at("type")=="playback.start");
        return run.now;
    };
    Run calibration;
    const auto delay=open(calibration,0,false);
    calibration.app.stop();
    const uint32_t starts[]={delay,0u-12000u,0u-10000u,0u-5000u,0u-1u,0u};
    for(auto opened:starts)
    for(bool remote:{false,true}) for(bool queued:{false,true})
    for(unsigned age:{9999u,10000u,10001u,13000u}) {
        Run run;
        auto& app=run.app;
        assert(open(run,opened-delay,remote)==opened);
        run.step();
        assert(trace.back().at("type")=="playback.frame");
        auto frame=trace.back();
        frame["sequence"]=1;
        auto stale=frame;
        stale["session_id"]="different";
        assert(app.receive(stale,opened+13000)==Result::Ignore && app.active());
        const auto before=app.sink(remote).blocks;
        if(queued) {
            assert(app.receive(frame,opened+9998)==Result::Frame);
            assert(app.buffered()==(remote ? 1u : 2u));
            frame["sequence"]=2;
        }
        auto result=app.receive(frame,opened+age);
        assert(result==(age<10000 ? Result::Frame : Result::Ignore));
        assert(app.active()==(age<10000));
        run.now=opened+std::max(age,10000u);
        app.tick(run.now);
        assert(!app.active() && !app.epoch() && !app.buffered());
        assert(!app.sink(remote).peak && app.sink(remote).blocks==before && !app.sink(remote).tails);
        assert(app.receive(frame,run.now)==Result::Ignore && app.text()->reply()==german.answer);
        assert(app.audio().submissions==1);
        if(!queued && age==10000) {
            run.preview();
            run.signal(remote);
            run.finish();
        }
    }
    // Keep feeding the driver until 9980 so a stale queue entry's 60 ms
    // cutoff cannot mask a broken grant check on the boundary tick.
    for(auto opened:starts)
    for(bool remote:{false,true}) for(unsigned age:{9999u,10000u,10001u,13000u}) {
        Run run;
        auto& app=run.app;
        assert(open(run,opened-delay,remote)==opened);
        run.peer.answer.resize(502);
        for(unsigned n=0;n<499;++n) run.step();
        assert(app.active() && run.now-opened==9980 && app.buffered()==unsigned(!remote));
        auto played=app.sink(remote).blocks;
        app.tick(opened+age);
        if(age==9999) {
            assert(app.active() && app.sink(remote).blocks==played+1);
            ++played;
            app.tick(opened+10000);
        }
        assert(!app.active() && !app.epoch() && !app.buffered());
        assert(app.sink(remote).blocks==played && !app.sink(remote).peak);
        assert(app.text()->reply()==german.answer && app.audio().submissions==1);
    }
    std::puts("PASS: bounded 32-bit wrap, stale bindings, grant edges, queues and new opt-in");
}

static void guidedTurns() {
    for(auto state:{"failed","cancelled","interrupted","succeeded"}) {
        Run run;
        auto& app=run.app;
        assert(app.scenario(true,false));
        run.preview();
        assert(app.nextQuestion().empty());
        app.reconnect();
        assert(app.nextQuestion().empty());
        auto saved=run.peer.text("example-01",true);
        saved["state"]=state;
        if(std::string_view(state)=="succeeded") saved["reply"]="Different context.";
        else saved.erase("reply");
        assert(app.receiveText(saved));
        assert(!app.receiveText(run.peer.text("example-01",true)));
        assert(app.finishedGuide() && app.nextQuestion().empty() && !app.begin(run.now));
        assert(!app.sink().blocks && !app.sink(true).blocks && app.audio().submissions==1);
    }
    // Aborting before dispatch never consumes a question or its route.
    {
        Run run;
        auto& app=run.app;
        assert(app.scenario(true,true) && app.select(Out::Text,true));
        run.begin();
        run.step();
        app.stop();
        assert(!app.text() && !app.audio().submissions && !app.followReady());
        run.preview();
        run.finish();
        assert(!app.sink().blocks && app.followReady());
        run.begin();
        run.step();
        app.mute();
        assert(!app.active() && app.priorAnswer()==kiteDE[0].answer && !app.text());
        app.mute();
        run.preview();
        assert(app.text()->lastRequest().at("request_id")=="example-04");
        run.finish();
        assert(app.sink().blocks && app.finishedGuide() && app.audio().submissions==2);
    }
    enum Path { Spoken,StopFirst,StopSecond,ReadFirst,ReadSecond,PrivateLoss,Silent };
    for(bool de:{false,true}) for(auto path:{Spoken,StopFirst,StopSecond,ReadFirst,ReadSecond,PrivateLoss,Silent}) {
        Run run;
        auto& app=run.app;
        const auto* lines=de ? kiteDE : kiteEN;
        assert(!app.guided() && app.scenario(true,de));
        if(path==Silent) assert(app.select(Out::Text));
        if(path==PrivateLoss) { app.privacy(); assert(app.select(Out::Headphones)); }
        Json old;
        for(unsigned i=0;i<2;++i) {
            run.preview();
            const char* id=i ? "example-02" : "example-01";
            assert(!app.scenario(false,de) && !app.begin(run.now));
            assert(app.text()->lastRequest().at("request_id")==id);
            assert(app.text()->lastRequest().at("message")==lines[i].question);
            assert(app.priorAnswer()==(i ? lines[0].answer : ""));
            if(i) assert(!app.receiveText(old));
            bool read=i ? path==ReadSecond : path==ReadFirst;
            bool stop=i ? path==StopSecond : path==StopFirst;
            unsigned before=app.sink().blocks;
            if(read) {
                app.reconnect();
                assert(app.text()->snapshotRequests()==1 && app.text()->lastRequest().at("request_id")==id);
                assert(!app.active() && app.text()->provisional().empty());
            } else if(stop) {
                run.signal(false);
                app.stop();
                before=app.sink().blocks;
            } else if(!i && path==PrivateLoss) {
                run.signal(true);
                app.availability();
                app.availability();
                assert(app.audio().needsSelection());
            }
            run.finish();
            if(read || stop || path==Silent || path==PrivateLoss) assert(app.sink().blocks==before);
            else assert(app.sink().blocks>before);
            if(read || path==Silent || (i && path==PrivateLoss)) assert(!app.synthesizedReply());
            assert(app.text()->reply()==lines[i].answer && app.audio().submissions==i+1);
            old=app.text()->finalSnapshot();
            auto blocks=app.sink(true).blocks;
            run.step();
            assert(!app.active() && app.sink(true).blocks==blocks && app.followReady()==!i);
            assert(app.nextQuestion()==(i ? "" : lines[1].question));
            app.mute();
            assert(!app.begin(run.now));
            app.mute();
        }
        assert(app.finishedGuide() && !app.begin(run.now) && app.audio().submissions==2);
        assert(app.scenario(false,de) && !app.guided() && !app.text());
    }
    std::puts("PASS: scripted pair, explicit follow-up, two IDs, interruption and read-only recovery");
}

static void silentExamples() {
    using Quiet=VirtualVox::Quiet;
    for(bool de:{false,true}) for(bool remote:{false,true}) for(bool once:{false,true}) {
        Run run;
        auto& app=run.app;
        if(remote) { app.privacy(); assert(app.select(Out::Headphones)); }
        run.preview();
        run.finish();
        auto old=app.text()->finalSnapshot();
        auto blocks=app.sink(remote).blocks;
        assert(blocks);
        if(once) assert(app.select(Out::Text,true));
        for(auto which:{Quiet::Unrelated,Quiet::Thanks,Quiet::Ambiguous}) {
            assert(app.silence(which,de) && !app.text() && !app.stayedSilent());
            assert(!run.peer.question.empty() && !app.guided());
            run.begin();
            run.step();
            app.mute();
            assert(!app.stayedSilent() && !app.begin(run.now));
            app.mute();
            run.begin();
            assert(!app.scenario(false,de) && !app.silence(Quiet::Thanks,!de));
            for(unsigned n=0;n<400 && app.active();++n) run.step();
            assert(app.stayedSilent() && !app.epoch() && !app.text() && !app.waiting());
            assert(trace.size()>2 && trace.front().at("type")=="capture.start" &&
                   trace.back().at("type")=="capture.end");
            for(const auto& e:trace) assert(e.at("type").get<std::string>().find("capture.")==0);
            assert(!app.receiveText(old) && app.audio().submissions==1 && app.audio().oneShot()==once);
            assert(!app.sink(!remote).blocks && app.sink(remote).blocks==blocks);
            assert(run.peer.answer.empty() && !app.buffered());
            run.step();
            assert(app.stayedSilent() && !app.active());
        }
        assert(app.scenario(false,de) && !app.stayedSilent());
        run.preview();
        run.finish();
        assert(app.audio().submissions==2 && !app.audio().oneShot() && app.synthesizedReply()==!once);
        assert((app.sink(remote).blocks==blocks)==once);
    }
    std::puts("PASS: scripted DE/EN ignore, capture only, no submit or playback, one-shot retained");
}

static void samePhrase() {
    using Quiet=VirtualVox::Quiet;
    auto frames=[] {
        std::vector<std::string> pcm;
        for(const auto& e:trace)
            if(e.at("type")=="capture.frame") pcm.push_back(e.at("audio").get<std::string>());
        assert(!pcm.empty());
        return pcm;
    };
    for(bool de:{false,true}) for(bool recover:{false,true}) {
        Run run;
        auto& app=run.app;
        assert(!app.compareWeather());
        assert(app.silence(Quiet::Ambiguous,de) && !app.compareWeather());
        run.begin();
        assert(!app.compareWeather());
        for(unsigned n=0;n<400 && app.active();++n) run.step();
        assert(app.stayedSilent() && !app.audio().submissions && !app.sink().blocks);
        auto question=std::string(run.peer.script.question);
        auto source=run.peer.question;
        auto original=frames();
        assert(app.compareWeather() && !app.active() && !app.epoch() && !app.compareWeather());
        assert(app.guided() && app.weatherGuide() && !app.text());
        assert(app.select(Out::Text));
        run.preview();
        assert(app.text()->lastRequest().at("request_id")=="example-02");
        if(recover) app.reconnect();
        run.finish();
        auto prior=app.text()->reply();
        assert(app.nextQuestion()==question && app.audio().submissions==1);
        assert(app.select(Out::Vox));
        run.preview();
        assert(app.text()->lastRequest().at("request_id")=="example-03");
        assert(app.text()->lastRequest().at("message")==question);
        assert(run.peer.question==source && frames()==original && app.priorAnswer()==prior);
        if(recover) app.reconnect();
        run.finish();
        assert(app.finishedGuide() && app.audio().submissions==2);
        assert(bool(app.sink().blocks)==!recover && app.synthesizedReply()==!recover);
        assert(app.scenario(false,de) && !app.weatherGuide() && app.priorAnswer().empty());
    }
    std::puts("PASS: identical synthetic phrase, no topic vs scripted weather, distinct grants and IDs");
}

static void reconnectOverride() {
    for(auto persistent:{Out::Vox,Out::Headphones,Out::Text})
    for(auto temporary:{Out::Vox,Out::Headphones,Out::Text})
    for(bool afterDraft:{false,true}) {
        Run run;
        auto& app=run.app;
        assert(app.select(persistent) && app.select(temporary,true));
        if(afterDraft) run.preview();
        else run.begin();
        app.reconnect();
        assert(!app.active() && !app.epoch() && !app.buffered());
        if(afterDraft) {
            assert(app.waiting() && !app.canUndoOnce());
            assert(app.text()->snapshotRequests()==1 && app.text()->provisional().empty());
        } else {
            assert(!app.text() && !app.audio().submissions && app.canUndoOnce());
            assert(app.audio().resolve()==Out::Text && app.audio().needsSelection());
            run.preview();
        }
        run.finish();
        assert(app.audio().submissions==1 && !app.audio().oneShot());
        assert(!app.replyBlocks() && !app.replyBlocks(true) && !app.synthesizedReply());
        assert(app.audio().needsSelection()==(persistent==Out::Headphones));
        assert(app.audio().resolve()==(persistent==Out::Vox ? Out::Vox : Out::Text));
        run.preview();
        run.finish();
        assert(app.audio().submissions==2 && !app.replyBlocks(true));
        assert(bool(app.replyBlocks())==(persistent==Out::Vox));
    }
}

static void cancelOverride() {
    for(bool held:{false,true}) for(bool privateReply:{false,true}) {
        Run run;
        auto& app=run.app;
        if(privateReply) app.privacy();
        if(held) {
            assert(app.select(Out::Headphones));
            app.availability();
            app.availability();
        }
        auto original=app.audio().resolve();
        assert(!app.undoOnce());
        for(auto choice:{Out::Vox,Out::Headphones,Out::Text}) {
            assert(app.select(choice,true));
            assert(app.audio().persistentHeld()==held && !app.audio().needsSelection());
            run.begin();
            assert(!app.undoOnce() && app.active());
            app.stop();
            app.mute();
            assert(app.undoOnce() && !app.undoOnce() && !app.begin(run.now));
            assert(!app.audio().oneShot() && app.audio().needsSelection()==held);
            assert(app.audio().resolve()==original && app.audio().privacy==privateReply);
            app.mute();
        }
        assert(!app.audio().submissions && !app.epoch());
        assert(app.select(Out::Headphones,true));
        run.preview();
        assert(!app.undoOnce());
        run.signal(true);
        assert(!app.undoOnce() && app.remotePlaying());
        assert(app.audio().persistentHeld()==held && !app.audio().needsSelection());
        run.finish();
        assert(!app.canUndoOnce() && app.audio().resolve()==original);
        run.preview();
        run.finish();
        assert(!app.replyBlocks(true) && bool(app.replyBlocks())==(original==Out::Vox));
    }
}

static void replySinks() {
    for(bool remote:{false,true}) for(bool interrupt:{false,true}) {
        Run run;
        auto& app=run.app;
        assert(app.select(Out::Text) && app.select(remote ? Out::Headphones : Out::Vox,true));
        run.preview();
        assert(!app.replyBlocks() && !app.replyBlocks(true));
        run.signal(remote);
        if(interrupt) app.stop();
        run.finish();
        auto sent=app.sink(remote).blocks;
        assert(app.synthesizedReply() && run.peer.answer.capacity()==0);
        assert(sent && app.replyBlocks(remote)==sent && !app.replyBlocks(!remote));
        assert(app.audio().resolve()==Out::Text);
        app.reconnect();
        assert(app.replyBlocks(remote)==sent);
        run.preview();
        run.finish();
        assert(!app.synthesizedReply() && run.peer.answer.empty());
        assert(!app.replyBlocks() && !app.replyBlocks(true) && app.sink(remote).blocks==sent);
        assert(app.select(remote ? Out::Headphones : Out::Vox));
        run.preview();
        assert(!app.synthesizedReply() && run.peer.answer.empty());
        run.finish();
        assert(app.synthesizedReply() && run.peer.answer.empty());
        assert(app.replyBlocks(remote)==app.sink(remote).blocks-sent && app.replyBlocks(remote)>0);
        assert(app.clearView() && !app.replyBlocks(remote));
    }
}

// Exercise the desktop dispatcher, not only a retired playback bridge.
// The old callbacks carry a clock that would expire the live grant.
static void delayedPair() {
    for(bool de:{false,true}) for(bool first:{false,true})
    for(bool second:{false,true}) for(bool stop:{false,true}) {
        Run run;
        auto& app=run.app;
        assert(app.scenario(true,de) && app.select(first ? Out::Headphones : Out::Vox));
        run.preview();
        run.signal(first);
        auto start=std::find_if(trace.begin(),trace.end(),[](const Json& e) {
            return e.at("type")=="playback.start";
        });
        assert(start!=trace.end() && trace.back().at("type")=="playback.frame");
        auto end=*start;
        end.erase("format");
        end["type"]="playback.end";
        end["frame_count"]=run.peer.answer.size();
        auto cancel=end;
        cancel.erase("frame_count");
        cancel["type"]="playback.stop";
        cancel["reason"]="user";
        const std::array<Json,4> old{*start,trace.back(),end,cancel};
        auto saved=app.text()->finalSnapshot();
        if(stop) app.stop();
        run.finish();
        assert(app.followReady() && app.audio().submissions==1);
        if(second) app.privacy();
        assert(app.select(second ? Out::Headphones : Out::Vox));
        auto inject=[&] {
            auto entries=trace.size();
            auto epoch=app.epoch();
            auto queued=app.buffered();
            auto local=app.sink().blocks,remote=app.sink(true).blocks;
            assert(!app.receiveText(saved));
            for(const auto& e:old) assert(app.receive(e,UINT32_MAX)==Result::Ignore);
            assert(trace.size()==entries);
            assert(app.active() && app.epoch()==epoch && app.buffered()==queued);
            assert(app.sink().blocks==local && app.sink(true).blocks==remote);
        };
        run.begin();
        for(unsigned n=0;n<20 && !app.epoch();++n) run.step();
        assert(app.epoch());
        inject();
        for(unsigned n=0;n<400 && (!app.text() || app.text()->provisional().empty());++n) run.step();
        assert(app.waiting());
        inject();
        assert(app.text()->provisional()==run.peer.script.preview);
        for(unsigned n=0;n<50 && app.waiting();++n) run.step();
        assert(app.synthesizedReply() && !app.buffered());
        inject();
        run.signal(second);
        inject();
        run.finish();
        assert(app.finishedGuide() && app.audio().submissions==2 && !app.text()->stops());
        assert(app.replyBlocks(second) && !app.replyBlocks(!second));
        assert(app.priorAnswer()==saved.at("reply") && app.text()->lastRequest().at("request_id")=="example-02");
        for(const auto& e:trace) assert(e.at("request_id")=="example-02");
        for(auto type:{"capture.start","capture.end","playback.start","playback.end"})
            assert(std::count_if(trace.begin(),trace.end(),[&](const Json& e){ return e.at("type")==type; })==1);
    }
    std::puts("PASS: delayed Guided messages across both routes, stop and completion");
}

static void clearSettled() {
    for(bool guided:{false,true}) for(bool second:{false,true}) {
        Run run;
        auto& app=run.app;
        assert(app.scenario(guided,false) && !app.clearView());
        app.privacy();
        assert(app.select(Out::Headphones));
        if(second) {
            run.preview();
            run.signal(true);
            assert(!app.clearView());
            run.finish();
        }
        run.preview();
        assert(!app.clearView());
        app.reconnect();
        assert(!app.clearView());
        run.finish();
        auto old=app.text()->finalSnapshot();
        auto count=app.audio().submissions;
        auto played=app.sink(true).blocks;
        assert(app.audio().needsSelection() && app.select(Out::Text,true));
        app.mute();
        assert(app.clearView() && !app.text() && !app.clearView());
        assert(!app.receiveText(old) && app.priorAnswer().empty() && app.nextQuestion().empty());
        assert(!app.begin(run.now) && !app.epoch() && !app.active() && app.guided()==guided);
        assert(app.audio().submissions==count && app.audio().oneShot() && app.audio().privacy);
        assert(app.audio().persistentOutput()==Out::Text && run.peer.answer.empty());
        app.mute();
        run.preview();
        assert(app.text()->lastRequest().at("request_id")!=old.at("request_id") && !app.receiveText(old));
        run.finish();
        assert(app.audio().needsSelection() && app.sink(true).blocks==played && !app.sink().blocks);
    }
}

static bool callbacks() {
    try {
        std::string input(1024*1024+1,'\0');
        std::cin.read(input.data(),input.size());
        if(!std::cin.eof() || std::cin.bad()) return false;
        input.resize(size_t(std::cin.gcount()));
        auto suite=Json::parse(input,[](int depth,Json::parse_event_t,Json&) {
            if(depth>16) throw std::invalid_argument("fixture depth");
            return true;
        });
        return readers(suite.at("readers"));
    } catch(const std::exception&) { return false; }
}

static void projectedAnswers() {
    // Not the canned spoken line. Normal and recovered projections must
    // both settle as text and keep later stale events out of the view.
    synthetic::Projection projection;
    const Json delta=projection.text("example-01",false);
    auto snapshot=[&](std::string state) {
        Json e=projection.text("example-01",true);
        e["state"]=state;
        if(state!="succeeded") e.erase("reply");
        return e;
    };
    const Json get={{"v","atrium.draft1"},{"type","turn.get"},{"request_id","example-01"}};
    const Json see={{"op","observe"}};
    const Json first={{"op","receive"},{"event",delta}};
    for(auto state:{"succeeded","cancelled","failed","interrupted"}) for(bool disconnect:{false,true}) {
        auto saved=snapshot(state);
        Json steps=Json::array({first,see});
        Json expected=Json::array({{{"preview",delta.at("text")},{"final",nullptr},{"recovery",nullptr}}});
        if(disconnect) {
            steps.push_back({{"op","disconnect"}});
            steps.push_back({{"op","receive"},{"event",snapshot("running")}});
            steps.push_back(first);
            steps.push_back(see);
            expected.push_back({{"preview",""},{"final",nullptr},{"recovery",get}});
        }
        steps.push_back({{"op","receive"},{"event",saved}});
        steps.push_back({{"op","receive"},{"event",snapshot("succeeded")}});
        steps.push_back(first);
        steps.push_back(see);
        expected.push_back({{"preview",""},{"final",saved},{"recovery",nullptr}});
        Json suite=Json::array({{{"request_id","example-01"},{"steps",steps},{"expected",expected}}});
        assert(readers(suite));
        if(std::string_view(state)=="succeeded" && !disconnect) {
            Json second=suite.front();
            second["request_id"]="example-02";
            auto other=saved;
            other["request_id"]="example-02";
            other["reply"]="Second answer.";
            second["steps"]=Json::array({steps.at(2),Json{{"op","receive"},{"event",other}},see});
            second["expected"]=Json::array({{{"preview",""},{"final",other},{"recovery",nullptr}}});
            assert(readers(Json::array({suite.front(),second})));
            assert(!readers(Json::array({second})) && !readers(Json::array({second,suite.front()})));
        }
        suite.at(0)["expected"].back()["final"]["reply"]="Different answer.";
        assert(!readers(suite));
    }
}

int main(int argc,char** argv) try {
    if(!prepareVoices()) return 1;
    if(argc==2 && std::string_view(argv[1])=="--t1") {
        bool ok=callbacks();
        espeak_Terminate();
        if(ok) std::puts("PASS: synthetic T1 controller callbacks, one submit per trace, no playback");
        return ok ? 0 : 1;
    }
    if(argc>1) {
        if(std::string_view(argv[1])!="--v1" || argc>3 ||
           (argc==3 && std::string_view(argv[2])!="stop")) return 2;
        struct stat output{};
        if(fstat(1,&output) || !S_ISFIFO(output.st_mode)) return 2;
        bool ok=emit(argc==3);
        espeak_Terminate();
        return ok ? 0 : 1;
    }
    projectedAnswers();
    guidedTurns();
    delayedPair();
    silentExamples();
    samePhrase();
    clearSettled();
    replySinks();
    cancelOverride();
    reconnectOverride();
    brokenPreview();
    generationFailure();
    firstBlock();
    playbackClock();
    Run run;
    auto& a=run.app;
    assert(!a.active() && !a.epoch());
    run.begin();
    a.tick(20); // no presented indicator
    assert(!a.active() && trace.empty());
    run.begin();
    a.mute();
    assert(!a.begin(run.now));
    a.mute();
    assert(!a.active() && !a.epoch());
    run.preview();
    a.stop();
    run.finish();
    assert(!a.sink().blocks && a.text()->stops()==1);
    auto stale=run.peer.text(a.text()->lastRequest()["request_id"],true);
    run.preview();
    assert(!a.receiveText(stale));
    a.reconnect();
    assert(a.text()->lastRequest()["type"]=="turn.get");
    run.finish();
    assert(!a.sink().blocks);
    run.preview();
    run.signal(false);
    auto old=trace.back();
    a.stop();
    auto count=a.sink().blocks;
    assert(a.receive(old,run.now)==Result::Ignore && !a.sink().tails);
    run.finish();
    assert(a.sink().blocks==count);
    assert(a.choose(english) && !a.text());
    run.preview();
    run.signal(false);
    assert(a.receive(old,UINT32_MAX)==Result::Ignore && a.active());
    run.finish();
    assert(a.sink().tails==1 && a.sink().blocks>count);
    run.preview();
    run.signal(false);
    old=trace.back();
    a.reconnect();
    assert(a.receive(old,run.now)==Result::Ignore && !a.sink().peak);
    run.finish();
    assert(a.text()->lastRequest()["type"]=="turn.submit" && a.sink().tails==1);
    count=a.sink().blocks;
    a.privacy();
    run.preview();
    run.finish();
    assert(a.sink().blocks==count && !a.sink(true).blocks);
    assert(a.select(Out::Headphones));
    run.preview();
    run.signal(true);
    old=trace.back();
    a.availability();
    a.availability();
    assert(a.audio().needsSelection() && a.receive(old,run.now)==Result::Ignore);
    run.finish();
    auto remote=a.sink(true).blocks;
    run.preview();
    run.finish();
    assert(a.sink(true).blocks==remote && a.sink().blocks==count);
    assert(a.select(Out::Headphones,true));
    run.preview();
    run.finish();
    assert(a.audio().needsSelection() && a.sink(true).tails==1 && a.sink().blocks==count);
    assert(a.select(Out::Headphones));
    run.preview();
    run.signal(true);
    auto expired=trace.back();
    expired["sequence"]=expired.at("sequence").get<unsigned>()+1;
    auto unrelated=expired;
    unrelated["session_id"]="old-session";
    assert(a.receive(unrelated,UINT32_MAX)==Result::Ignore && a.active());
    run.now+=10000;
    assert(a.receive(expired,run.now)==Result::Ignore && !a.active() && !a.sink(true).peak);
    run.finish();
    a.privacy();
    assert(a.select(Out::Vox));
    run.preview();
    run.signal(false);
    a.mute();
    run.finish();
    a.mute();
    assert(!a.active() && !a.epoch() && a.sink().tails==1);
    espeak_Terminate();
    std::puts("PASS: Virtual Vox DE/EN one-turn, provisional/final, stop, mute, recovery and private loss");
} catch(const SampleFailure&) {
    espeak_Terminate();
    return SampleFailure::report();
}
