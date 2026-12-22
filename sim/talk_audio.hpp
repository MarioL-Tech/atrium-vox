#pragma once
#include "local_voice.hpp"
#include <SDL.h>

namespace vox::talk {
// Main-thread owner. The SDL mic callback has only a short-lived gate and
// a fixed staging buffer. It neither performs inference nor calls Relay.
class Sound {
    SDL_AudioDeviceID mic=0,out=0;
    std::array<Uint8,4096> input{};
    unsigned size=0;
    bool overflow=false;
    Clock::time_point visibleUntil{};
    std::string chosen;
    bool initialized=false;
    bool init() {
        if(!initialized) initialized=SDL_InitSubSystem(SDL_INIT_AUDIO)==0;
        return initialized;
    }
    static void collect(void* ctx,Uint8* bytes,int n) {
        auto& self=*static_cast<Sound*>(ctx);
        if(n<0 || self.size+size_t(n)>self.input.size() || Clock::now()>=self.visibleUntil) {
            self.overflow=true;
            return;
        }
        std::memcpy(self.input.data()+self.size,bytes,n);
        self.size+=unsigned(n);
    }
    bool unique() const {
        int count=0;
        for(int i=0,n=SDL_GetNumAudioDevices(0);i<n;++i) {
            auto name=SDL_GetAudioDeviceName(i,0);
            if(name && chosen==name) ++count;
        }
        return count==1;
    }
#ifdef VOX_TALK_CHECK
    synthetic::Clip generated;
    size_t index=0;
    unsigned turn=0;
    Clock::time_point next;
#endif
public:
    ~Sound() { stop(); }
    const std::string& output() const { return chosen; }
    // Explicit cycling, including Text. Never select a replacement device.
    void choose() {
        if(!init()) return;
        bool found=chosen.empty();
        for(int i=0,n=SDL_GetNumAudioDevices(0);i<n;++i) {
            auto name=SDL_GetAudioDeviceName(i,0);
            if(!name) continue;
            if(found) {
                chosen=name;
                if(unique()) return;
            } else if(chosen==name) found=true;
        }
        chosen.clear();
    }
    bool bindOutput() {
        if(chosen.empty() || !unique()) return false;
        SDL_AudioSpec want{};
        want.freq=24000;
        want.format=AUDIO_S16SYS;
        want.channels=1;
        want.samples=512;
        out=SDL_OpenAudioDevice(chosen.c_str(),0,&want,nullptr,0);
        return out!=0;
    }
    bool bound() const { return out && SDL_GetAudioDeviceStatus(out)!=SDL_AUDIO_STOPPED; }
    void closeMic() {
        if(mic) SDL_CloseAudioDevice(mic);
        mic=0;
        size=0;
        overflow=false;
        input.fill(0);
#ifdef VOX_TALK_CHECK
        generated.clear();
#endif
    }
    void stop() {
        if(out) {
            SDL_PauseAudioDevice(out,1);
            SDL_ClearQueuedAudio(out);
            SDL_CloseAudioDevice(out);
            out=0;
        }
        closeMic();
    }
    bool removed(const SDL_AudioDeviceEvent& e) const {
        // A reappearing name is not consent for a replacement device.
        // Retire even an unopened selection if the output list changes.
        return e.iscapture ? mic!=0 : !chosen.empty();
    }
    // Called only after a freshly presented Listening indicator.
    bool listen(bool de,Clock::time_point until) {
#ifdef VOX_TALK_CHECK
        if(generated.empty()) {
            if(turn>=2) return true;
            espeak_ng_SetRandSeed(123);
            bool follow=turn!=0;
            // Text-only check: first present the very same follow-up
            // without a prior topic. It should not evoke a response.
            if(chosen.empty()) follow=!follow;
            auto text=de ? (follow ? "Und morgen?" : "Wie ist die Temperatur heute?") :
                           (follow ? "And tomorrow?" : "What is the weather today?");
            ++turn;
            generated=synthetic::synth(de ? "de" : "en",155,text);
            generated.insert(generated.begin(),8,{});
            generated.resize(generated.size()+42);
            index=0;
            next=Clock::now();
        }
        return Clock::now()<until;
#else
        (void)de;
        if(!mic) {
            if(!init()) return false;
            SDL_AudioSpec want{};
            want.freq=16000;
            want.format=AUDIO_S16LSB;
            want.channels=1;
            want.samples=512;
            want.userdata=this;
            want.callback=collect;
            mic=SDL_OpenAudioDevice(nullptr,1,&want,nullptr,0);
            if(!mic || Clock::now()>=until) return false;
            visibleUntil=until;
            SDL_PauseAudioDevice(mic,0);
        } else {
            SDL_LockAudioDevice(mic);
            visibleUntil=until;
            SDL_UnlockAudioDevice(mic);
        }
        return SDL_GetAudioDeviceStatus(mic)==SDL_AUDIO_PLAYING;
#endif
    }
    int read(CaptureBlock& block) {
#ifdef VOX_TALK_CHECK
        if(index>=generated.size() || Clock::now()<next) return 0;
        std::memcpy(block.data(),generated[index++].data(),block.size());
        next+=20ms;
        return 1;
#else
        if(!mic) return -1;
        SDL_LockAudioDevice(mic);
        int state=overflow ? -1 : size>=block.size() ? 1 : 0;
        if(state==1) {
            std::memcpy(block.data(),input.data(),block.size());
            size-=block.size();
            std::memmove(input.data(),input.data()+block.size(),size);
        }
        SDL_UnlockAudioDevice(mic);
        return state;
#endif
    }
    // Keep at most three 20 ms blocks on the SDL side. Do not reopen a
    // lost output, and do not queue an entire answer beyond Stop.
    int play(const Speech& blocks,size_t& pos) {
        if(!bound() || !unique()) return -1;
        while(pos<blocks.size() && SDL_GetQueuedAudioSize(out)<2*sizeof(Block)) {
            if(SDL_QueueAudio(out,blocks[pos].data(),sizeof(Block))) return -1;
            ++pos;
        }
        if(SDL_GetAudioDeviceStatus(out)==SDL_AUDIO_PAUSED) SDL_PauseAudioDevice(out,0);
        return pos==blocks.size() && SDL_GetQueuedAudioSize(out)==0 ? 1 : 0;
    }
};
}
