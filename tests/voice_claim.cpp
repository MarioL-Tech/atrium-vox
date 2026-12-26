// Linux L1 supervisor probe. Link no device, model, UI or provider library.
// Exercise the same session, endpoint and Sound::listen down to SDL open.
#include "../sim/talk_session.hpp"
#include "voice_claim.hpp"
#include <cassert>
#include <poll.h>
#include <thread>

using namespace vox::talk;
namespace {
bool stopped=false,retired=false;
unsigned opens=0,closes=0;
SDL_AudioSpec mic{};
bool feeding=false;
const std::string stem="Studio Audio · Digital Output · Multichannel · USB Interface · Room ";
const std::string speakers[]={"Twin","Twin",stem+"West",stem+"East",stem+"West"};
int available=0;
std::string opened;
struct Voice : VoiceWork {
    void cancel() { VoiceWork::cancel(); stopped=true; }
    // Deliberately keep a worker alive past Stop, without any real engine.
    void delay(bool speech,std::future<void> gate) {
        auto late=[this,g=std::move(gate)] {
            g.wait();
            assert(cancelled && !fixture::Claim{}.acquire());
        };
        if(speech)
            speaking=std::async(std::launch::async,[f=std::move(late)] { f(); return Speech(1); });
        else
            decoding=std::async(std::launch::async,[f=std::move(late)] { f(); return std::string("late"); });
    }
    bool cleared() const { return !decoding.valid() && !speaking.valid(); }
    Time decode(std::vector<float>,bool) { std::abort(); }
    bool decoded(std::string&) { std::abort(); }
    void say(std::string,bool) { std::abort(); }
    bool spoken(Speech&) { std::abort(); }
};
struct Link {
    void retire() { retired=true; }
    Channel::Result receive(std::string&) { return Channel::Wait; }
    bool submit(const std::string&,Time) { std::abort(); }
};
}

// Link-time stand-ins only. No driver starts.
int SDL_InitSubSystem(Uint32 flags) { assert(flags==SDL_INIT_AUDIO); return 0; }
SDL_AudioDeviceID SDL_OpenAudioDevice(const char* name,int capture,const SDL_AudioSpec* spec,
                                      SDL_AudioSpec*,int) {
    if(!capture) {
        assert(name && opened.empty() && !stopped && !retired);
        opened=name;
        return 2;
    }
    assert(capture && spec->callback==MicBuffer::collect && !stopped && !retired);
    mic=*spec;
    ++opens;
    return 1;
}
void SDL_CloseAudioDevice(SDL_AudioDeviceID) {
    assert(feeding || (stopped && retired));
    ++closes;
}
SDL_AudioStatus SDL_GetAudioDeviceStatus(SDL_AudioDeviceID) { return SDL_AUDIO_PLAYING; }
void SDL_LockAudioDevice(SDL_AudioDeviceID) {}
void SDL_UnlockAudioDevice(SDL_AudioDeviceID) {}
void SDL_PauseAudioDevice(SDL_AudioDeviceID,int) {}
int SDL_GetNumAudioDevices(int capture) { assert(!capture); return available; }
const char* SDL_GetAudioDeviceName(int i,int capture) {
    assert(!capture && i>=0 && i<available);
    return speakers[i].c_str();
}
Uint32 SDL_GetQueuedAudioSize(SDL_AudioDeviceID) { std::abort(); }
int SDL_QueueAudio(SDL_AudioDeviceID,const void*,Uint32) { std::abort(); }
void SDL_ClearQueuedAudio(SDL_AudioDeviceID id) { assert(id==2 && !opened.empty()); }

enum class Choice { Text, Switched, Approved, Duplicate };

static void selection(int failure,Choice choice) {
    Voice voice;
    Link link;
    stopped=retired=false;
    opened.clear();
    SessionCore<Voice,Link,fixture::Claim> s(voice,link,Clock::now());
    s.consent=true;
    available=2; // only the two identical names
    s.choose();
    assert(s.output().empty() && s.outputUnavailable && !s.publicOutput);
    available=4;
    s.choose();
    assert(s.output()==speakers[2] && !s.outputUnavailable);
    s.publicOutput=true;
    available=failure;
    s.choose();
    available=4;
    assert(s.consent && s.output().empty() && !s.publicOutput && s.outputUnavailable);
    if(choice!=Choice::Text) {
        s.choose();
        assert(s.output()==speakers[2] && !s.outputUnavailable && !s.publicOutput);
        s.publicOutput=true;
        if(choice==Choice::Duplicate) available=5;
        else {
            s.choose();
            assert(s.output()==speakers[3] && !s.publicOutput && s.consent);
            if(choice==Choice::Approved) s.publicOutput=true;
        }
    }
    assert(opened.empty());
    assert(s.begin(Clock::now())==(choice!=Choice::Duplicate));
    assert(opened==(choice==Choice::Approved ? speakers[3] : ""));
    if(choice==Choice::Duplicate) assert(s.stage==Stage::Closed && stopped && retired);
    s.stopLocal();
}

// Same fake device, with a known endpoint and a controlled result. Only
// the session clock advances; no sleeps, real recognition or Relay.
struct Ticks {
    static inline Time time;
    static Time now() { return time; }
};
struct Result : Voice {
    Time ready{},due{};
    std::string result="Synthetic question?";
    Time decode(std::vector<float> samples,bool) {
        assert(samples.size()==44*320 && opens && closes==opens);
        return due=Ticks::now()+12s;
    }
    bool decoded(std::string& text) {
        if(Ticks::now()<ready) return false;
        text=result;
        return true;
    }
};
struct Peer : Link {
    unsigned calls=0,polls=0;
    bool written=true;
    const char* expected="Synthetic question?";
    const char* answer="Synthetic answer.";
    Time bound{};
    Channel::Result next=Channel::Wait;
    Channel::Result receive(std::string& reply) {
        ++polls;
        if(next==Channel::Reply) reply=answer;
        return std::exchange(next,Channel::Wait);
    }
    bool submit(const std::string& text,Time by) {
        assert(!retired && text==expected);
        ++calls;
        bound=by;
        return written;
    }
};

template<class Present> static void utter(Present present) {
    present();
    feeding=true;
    for(int i=0;i<44;++i) {
        vox::CaptureBlock block{};
        if(i<4) for(int j=0;j<320;++j) {
            int sample=std::lround(8000*std::sin(6.283185307179586*j/16));
            block[j*2]=uint8_t(sample);
            block[j*2+1]=uint8_t(uint16_t(sample)>>8);
        }
        Ticks::time+=20ms;
        mic.callback(mic.userdata,block.data(),int(block.size()));
        present();
    }
    feeding=false;
}

enum class End { Before, Waiting, Lost, WriteFailed };

static void delivery(bool de,End end) {
    stopped=retired=false;
    opens=closes=0;
    Result voice;
    Peer peer;
    Ticks::time=Clock::now();
    SessionCore<Result,Peer,fixture::Claim,Ticks> s(voice,peer,Ticks::now());
    s.de=de;
    s.consent=true;
    assert(s.begin(Ticks::now()));
    auto present=[&]{ s.advance(Ticks::now(),s.stage); };
    auto says=[&](const char* phrase){ return std::string_view(s.notice).find(phrase)!=std::string_view::npos; };
    utter(present);
    assert(s.stage==Stage::Decoding && !peer.calls);
    if(end==End::Before) {
        s.stopLocal();
        assert(says(de ? "Kein Text" : "No text sent"));
    } else {
        peer.written=end!=End::WriteFailed;
        present();
        if(peer.written) {
            assert(s.stage==Stage::Waiting && !s.heard.empty());
            if(end==End::Waiting) {
                peer.next=Channel::Reply; // Stop must not poll for a result.
                s.stopLocal();
                assert(says(de ? "Ausgang unklar" : "Outcome unknown"));
                assert(says(de ? "Nicht zurückholbar" : "cannot recall"));
            } else {
                peer.next=Channel::Lost;
                present();
            }
        } else {
            assert(s.heard.empty() && !s.unconfirmedFollowup);
            assert(std::string_view(s.notice)==(de ?
                "Senden nicht bestätigt. Zustellung unklar. Kein neuer Versuch." :
                "Write not confirmed. Delivery unknown. No retry."));
        }
        if(end!=End::Waiting) assert(says(de ? "Zustellung unklar" : "Delivery unknown"));
    }
    assert(s.stage==Stage::Closed && stopped && retired);
    const std::string reason=s.notice;
    s.stopLocal();
    present();
    assert(s.notice==reason && s.reply.empty() && !s.begin(Ticks::now()));
    assert(peer.calls==(end==End::Before ? 0u : 1u));
    if(end==End::Waiting) assert(peer.next==Channel::Reply);
}

static void followup(bool de,bool ignored,bool written) {
    stopped=retired=false;
    opens=closes=0;
    Result voice;
    Peer peer;
    Ticks::time=Clock::now();
    SessionCore<Result,Peer,fixture::Claim,Ticks> s(voice,peer,Ticks::now(),true);
    s.de=de;
    s.consent=true;
    assert(s.begin(Ticks::now()));
    auto present=[&]{ s.advance(Ticks::now(),s.stage); };
    utter(present);
    present();
    assert(s.stage==Stage::Waiting && peer.calls==1);
    peer.next=ignored ? Channel::Ignore : Channel::Reply;
    present();
    assert(s.stage==Stage::Quiet && s.ignored==ignored && s.heard==peer.expected);
    assert(s.reply==(ignored ? "" : peer.answer));
    for(int i=0;i<5;++i) {
        Ticks::time+=100ms;
        present();
    }
    assert(s.stage==Stage::Listening);
    voice.result=peer.expected="New question?";
    peer.answer="New answer.";
    peer.written=written;
    utter(present);
    assert(s.stage==Stage::Decoding && !s.ignored);
    auto polls=peer.polls;
    present();
    assert(peer.calls==2 && peer.polls==polls+1);
    if(written) {
        assert(s.stage==Stage::Waiting && s.heard==peer.expected && s.reply.empty());
        peer.next=Channel::Reply;
        present();
        assert(s.stage==Stage::Quiet && s.reply==peer.answer);
        s.stopLocal();
    } else {
        assert(s.heard=="Synthetic question?" && s.reply==(ignored ? "" : "Synthetic answer."));
        assert(std::string_view(s.notice)==(de ?
            "Neue Eingabe (nicht angezeigt): Senden nicht bestätigt. Zustellung unklar. Kein neuer Versuch." :
            "New input (not shown): write not confirmed. Delivery unknown. No retry."));
    }
    assert(s.stage==Stage::Closed && stopped && retired && !s.withheld && !s.ignored);
    assert(s.unconfirmedFollowup==!written && !s.safetyDetail);
    const std::string notice=s.notice;
    polls=peer.polls;
    s.stopLocal();
    present();
    assert(!s.begin(Ticks::now()) && s.notice==notice && s.unconfirmedFollowup==!written);
    assert(peer.calls==2 && peer.polls==polls);
}

enum class Cut { Before, Waiting, Consumed, Answered, Ignored };

static void safety(bool de,Cut cut) {
    stopped=retired=false;
    opens=closes=0;
    Result voice;
    Peer peer;
    Ticks::time=Clock::now();
    SessionCore<Result,Peer,fixture::Claim,Ticks> s(voice,peer,Ticks::now());
    s.de=de;
    s.consent=true;
    assert(s.begin(Ticks::now()));
    auto present=[&]{ s.advance(Ticks::now(),s.stage); };
    utter(present);
    assert(s.stage==Stage::Decoding);
    if(cut!=Cut::Before) {
        present();
        assert(s.stage==Stage::Waiting);
        peer.next=cut==Cut::Ignored ? Channel::Ignore : Channel::Reply;
        if(cut==Cut::Consumed) {
            // Model the instant after receive but before leaving Waiting.
            assert(peer.receive(s.reply)==Channel::Reply && s.stage==Stage::Waiting);
        } else if(cut!=Cut::Waiting) {
            present();
            assert(s.stage==Stage::Quiet && s.ignored==(cut==Cut::Ignored));
        }
    }
    const auto polls=peer.polls;
    if(cut==Cut::Consumed) s.stopSafety("Display not current. Mic off.");
    else {
        Ticks::time=s.limit();
        present();
        assert(std::string_view(s.notice).find(de ? "abgelaufen. Mikrofon aus" : "expired. Mic off")!=
               std::string_view::npos);
    }
    assert(s.stage==Stage::Closed && stopped && retired && s.safetyDetail);
    const std::string detail=s.safetyDetail,reason=s.notice;
    if(cut==Cut::Before) assert(detail.find(de ? "Kein Text" : "No text sent")!=detail.npos);
    else if(cut==Cut::Waiting) {
        assert(detail.find(de ? "Ausgang unklar" : "Outcome unknown")!=detail.npos);
        assert(peer.next==Channel::Reply && s.reply.empty());
    } else {
        assert(detail.find(de ? "Bereits gesendete" : "Previously sent")!=detail.npos);
        assert(s.reply.empty()==(cut==Cut::Ignored));
    }
    s.stopSafety("Later event");
    s.stopLocal();
    present();
    assert(detail==s.safetyDetail && reason==s.notice && !s.begin(Ticks::now()));
    assert(peer.polls==polls && peer.calls==(cut==Cut::Before ? 0u : 1u));
}

static void withheld(bool de) {
    stopped=retired=false;
    opens=closes=0;
    Result voice;
    Peer peer;
    Ticks::time=Clock::now();
    SessionCore<Result,Peer,fixture::Claim,Ticks> s(voice,peer,Ticks::now());
    s.de=de;
    s.consent=true;
    assert(s.begin(Ticks::now()));
    auto present=[&]{ s.advance(Ticks::now(),s.stage); };
    auto attempt=[&](const char* text) {
        voice.result=text;
        utter(present);
        assert(s.stage==Stage::Decoding && !s.withheld && !s.ignored);
        present();
    };
    auto rearm=[&] {
        for(int i=0;i<4;++i) {
            Ticks::time+=100ms;
            present();
        }
        Ticks::time+=99ms;
        present();
        assert(s.stage==Stage::Quiet);
        Ticks::time+=1ms;
        present();
        assert(s.stage==Stage::Listening);
    };
    attempt("Synthetic question?");
    assert(s.stage==Stage::Waiting && peer.calls==1);
    peer.next=Channel::Reply;
    present();
    const auto idle=s.limit();
    rearm();
    for(auto invalid:{"","[invalid]"}) {
        attempt(invalid);
        std::string notice=s.notice;
        assert(s.withheld && notice.find(de ? "Diesmal nichts gesendet" : "Nothing sent this time")!=notice.npos);
        rearm();
        assert(s.withheld && !s.ignored && notice==s.notice && peer.calls==1 && s.limit()==idle);
        assert(s.heard=="Synthetic question?" && s.reply=="Synthetic answer.");
    }
    attempt("Synthetic question?");
    peer.next=Channel::Ignore;
    present();
    rearm();
    assert(s.ignored && !s.withheld && s.reply.empty() && peer.calls==2);
    attempt("");
    rearm();
    assert(s.withheld && !s.ignored && s.limit()==idle);
    if(de) {
        s.stopLocal();
        assert(std::string_view(s.notice).find("Diesmal nichts gesendet")!=std::string_view::npos);
    }
    else { Ticks::time=idle; present(); }
    assert(s.stage==Stage::Closed && !s.withheld && stopped && retired && peer.calls==2);
}

static void timing(int readyMs,int pickupMs,int expectedRemainingMs,bool stop=false,int priorMs=0) {
    stopped=retired=false;
    opens=closes=0;
    Result voice;
    Peer peer;
    Ticks::time=Clock::now();
    SessionCore<Result,Peer,fixture::Claim,Ticks> s(voice,peer,Ticks::now()-std::chrono::milliseconds(priorMs));
    auto present=[&]{ s.advance(Ticks::now(),s.stage); };
    s.consent=true;
    assert(s.begin(Ticks::now()));
    utter(present);
    const auto start=Ticks::now();
    assert(s.stage==Stage::Decoding && voice.due==start+12s);
    voice.ready=start+std::chrono::milliseconds(readyMs);
    while(Ticks::now()+20ms<voice.ready) {
        Ticks::time+=20ms;
        present();
    }
    Ticks::time=voice.ready;
    assert(s.stage==Stage::Decoding && !peer.calls);
    if(stop) s.stop("Stop");
    Ticks::time=start+std::chrono::milliseconds(pickupMs);
    assert(Ticks::now()<s.limit());
    const auto polls=peer.polls;
    present();
    present(); // no retry
    if(expectedRemainingMs) {
        assert(s.stage==Stage::Waiting && peer.calls==1);
        assert(peer.bound==Ticks::now()+std::chrono::milliseconds(expectedRemainingMs));
    } else {
        assert(s.stage==Stage::Closed && !peer.calls && s.heard.empty() && stopped && retired);
        assert(peer.polls==polls);
    }
}

int main(int argc,char** argv) {
    std::string_view mode=argc==2 ? argv[1] : "";
    if(mode=="selection") {
        for(int failure:{0,-1})
            for(auto choice:{Choice::Text,Choice::Switched,Choice::Approved,Choice::Duplicate})
                selection(failure,choice);
        std::puts("selection");
        return 0;
    }
    if(mode=="delivery") {
        for(bool de:{true,false}) {
            for(auto end:{End::Before,End::Waiting,End::Lost,End::WriteFailed}) delivery(de,end);
            for(bool ignored:{false,true})
                for(bool written:{false,true}) followup(de,ignored,written);
            for(auto cut:{Cut::Before,Cut::Waiting,Cut::Consumed,Cut::Answered,Cut::Ignored}) safety(de,cut);
        }
        std::puts("delivery");
        return 0;
    }
    if(mode=="withheld") {
        withheld(true);
        withheld(false);
        std::puts("withheld");
        return 0;
    }
    if(mode=="timing") {
        timing(100,120,120); // presentation bound
        timing(7000,7000,120);
        timing(11999,11999,1); // decode bound
        timing(11999,12000,0);
        timing(11999,12001,0);
        timing(12000,12000,0);
        timing(7000,7000,0,true);
        timing(7000,7000,20,false,22100); // earlier idle bound, including 880 ms input
        std::puts("timing");
        return 0;
    }
    assert(argc==1 || mode=="decode" || mode=="synthesis");
    Voice voice;
    Link link;
    SessionCore<Voice,Link,fixture::Claim> session(voice,link,Clock::now());
    assert(!session.begin(Clock::now()) && session.stage==Stage::Setup && !opens);
    session.consent=true;
    if(!session.begin(Clock::now())) {
        assert(session.stage==Stage::Closed && !opens && retired && stopped);
        session.consent=true;
        assert(!session.begin(Clock::now()));
        std::puts("denied");
        return 0;
    }
    session.advance(Clock::now(),Stage::Setup);
    assert(!opens);
    session.advance(Clock::now(),Stage::Listening);
    assert(opens==1 && !closes && session.running());
    if(!mode.empty()) {
        std::promise<void> gate;
        voice.delay(mode=="synthesis",gate.get_future());
        session.stop("Closed");
        session.advance(Clock::now(),Stage::Closed);
        assert(closes==1 && stopped && retired && !voice.cleared() && !fixture::Claim{}.acquire());
        gate.set_value();
        if(mode=="decode") {
            // Closed UI polls without blocking. Synthesis instead tests
            // immediate teardown, which must join before dropping the fd.
            while(!voice.cleared()) {
                session.advance(Clock::now(),Stage::Closed);
                std::this_thread::yield();
            }
            assert(fixture::Claim{}.acquire());
        }
        std::puts("closed");
        return 0;
    }
    std::puts("held");
    std::fflush(stdout);
    pollfd input{STDIN_FILENO,POLLIN,0};
    while(poll(&input,1,20)==0) {
        session.advance(Clock::now(),Stage::Listening);
        if(!session.running()) break;
    }
    session.stop("Closed");
    session.consent=true;
    assert(!session.begin(Clock::now()) && opens==1 && closes==1);
}
