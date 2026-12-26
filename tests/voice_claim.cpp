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
    void decode(std::vector<float>,bool) { std::abort(); }
    bool decoded(std::string&) { std::abort(); }
    void say(std::string,bool) { std::abort(); }
    bool spoken(Speech&) { std::abort(); }
};
struct Link {
    void retire() { retired=true; }
    Channel::Result receive(std::string&) { return Channel::Wait; }
    bool submit(const std::string&) { std::abort(); }
};
}

// Link-time stand-ins only. No driver starts and no samples are supplied.
int SDL_InitSubSystem(Uint32 flags) { assert(flags==SDL_INIT_AUDIO); return 0; }
SDL_AudioDeviceID SDL_OpenAudioDevice(const char*,int capture,const SDL_AudioSpec* spec,
                                      SDL_AudioSpec*,int) {
    assert(capture && spec->callback==MicBuffer::collect && !stopped && !retired);
    ++opens;
    return 1;
}
void SDL_CloseAudioDevice(SDL_AudioDeviceID) {
    assert(stopped && retired);
    ++closes;
}
SDL_AudioStatus SDL_GetAudioDeviceStatus(SDL_AudioDeviceID) { return SDL_AUDIO_PLAYING; }
void SDL_LockAudioDevice(SDL_AudioDeviceID) {}
void SDL_UnlockAudioDevice(SDL_AudioDeviceID) {}
void SDL_PauseAudioDevice(SDL_AudioDeviceID,int) {}
int SDL_GetNumAudioDevices(int) { return 0; }
const char* SDL_GetAudioDeviceName(int,int) { return nullptr; }
Uint32 SDL_GetQueuedAudioSize(SDL_AudioDeviceID) { std::abort(); }
int SDL_QueueAudio(SDL_AudioDeviceID,const void*,Uint32) { std::abort(); }
void SDL_ClearQueuedAudio(SDL_AudioDeviceID) { std::abort(); }

int main(int argc,char** argv) {
    std::string_view mode=argc==2 ? argv[1] : "";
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
