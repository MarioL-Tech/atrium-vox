#pragma once
#include "local_voice.hpp"
#include <SDL.h>

namespace vox::talk {
// Main-thread owner. The SDL mic callback has only a short-lived gate and
// a fixed staging buffer. It neither performs inference nor calls Relay.
class MicBuffer {
    std::array<Uint8,4096> input{};
    unsigned size=0;
    bool fault=false;
    Clock::time_point visibleUntil{};
public:
    void reset() { size=0; fault=false; visibleUntil={}; input.fill(0); }
    bool present(Time until) {
        // A late redraw cannot revive audio accepted under an old frame.
        const auto now=Clock::now();
        if(now>=until || (visibleUntil!=Time{} && now>=visibleUntil)) fault=true;
        visibleUntil=until;
        return !fault;
    }
    static void collect(void* ctx,Uint8* bytes,int n) {
        auto& self=*static_cast<MicBuffer*>(ctx);
        if(self.fault || !bytes || n<=0 || n%2 || size_t(n)>self.input.size()-self.size ||
           Clock::now()>=self.visibleUntil) {
            self.fault=true;
            return;
        }
        std::memcpy(self.input.data()+self.size,bytes,n);
        if(Clock::now()>=self.visibleUntil) { self.fault=true; return; }
        self.size+=unsigned(n);
    }
    int take(CaptureBlock& block) {
        if(fault || Clock::now()>=visibleUntil) { fault=true; return -1; }
        if(size<block.size()) return 0;
        std::memcpy(block.data(),input.data(),block.size());
        size-=block.size();
        std::memmove(input.data(),input.data()+block.size(),size);
        return 1;
    }
};

class Sound {
    SDL_AudioDeviceID mic=0,out=0;
    MicBuffer buffer;
    std::string chosen;
    bool initialized=false;
    bool init() {
        if(!initialized) initialized=SDL_InitSubSystem(SDL_INIT_AUDIO)==0;
        return initialized;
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
    bool choose() {
        const int n=init() ? SDL_GetNumAudioDevices(0) : -1;
        if(n<=0) {
            chosen.clear();
            return false;
        }
        bool found=chosen.empty();
        for(int i=0;i<n;++i) {
            auto name=SDL_GetAudioDeviceName(i,0);
            if(!name) continue;
            if(found) {
                chosen=name;
                if(unique()) return true;
            } else if(chosen==name) found=true;
        }
        chosen.clear();
        return true;
    }
    bool bindOutput(Time until) {
        if(chosen.empty() || !unique()) return false;
        SDL_AudioSpec want{};
        want.freq=24000;
        want.format=AUDIO_S16SYS;
        want.channels=1;
        want.samples=512;
        if(Clock::now()>=until) return false;
        out=SDL_OpenAudioDevice(chosen.c_str(),0,&want,nullptr,0);
        return out!=0 && Clock::now()<until;
    }
    bool bound() const { return out && SDL_GetAudioDeviceStatus(out)!=SDL_AUDIO_STOPPED; }
    bool openedMic() const { return mic!=0; }
    void closeMic() {
        if(mic) SDL_CloseAudioDevice(mic);
        mic=0;
        buffer.reset();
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
    bool listen(bool de,Time until) {
#ifdef VOX_TALK_CHECK
        if(!buffer.present(until)) return false;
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
            want.userdata=&buffer;
            want.callback=MicBuffer::collect;
            if(Clock::now()>=until) return false;
            mic=SDL_OpenAudioDevice(nullptr,1,&want,nullptr,0);
            if(!mic || !buffer.present(until) || Clock::now()>=until) return false;
            SDL_PauseAudioDevice(mic,0);
        } else {
            SDL_LockAudioDevice(mic);
            const bool valid=buffer.present(until);
            SDL_UnlockAudioDevice(mic);
            if(!valid) return false;
        }
        return SDL_GetAudioDeviceStatus(mic)==SDL_AUDIO_PLAYING && Clock::now()<until;
#endif
    }
    int read(CaptureBlock& block) {
#ifdef VOX_TALK_CHECK
        // Feed the same 512-sample callback as a desktop device, not
        // the convenient 320-sample shape consumed by the detector.
        if(index<generated.size()*320 && Clock::now()>=next) {
            std::array<Uint8,1024> bytes{};
            for(unsigned i=0;i<512 && index<generated.size()*320;++i,++index) {
                uint16_t sample=generated[index/320][index%320];
                bytes[2*i]=Uint8(sample);
                bytes[2*i+1]=Uint8(sample>>8);
            }
            MicBuffer::collect(&buffer,bytes.data(),bytes.size());
            next+=32ms;
        }
        return buffer.take(block);
#else
        if(!mic) return -1;
        SDL_LockAudioDevice(mic);
        int state=buffer.take(block);
        SDL_UnlockAudioDevice(mic);
        return state;
#endif
    }
    // Keep at most three 20 ms blocks on the SDL side. Do not reopen a
    // lost output, and do not queue an entire answer beyond Stop.
    int play(const Speech& blocks,size_t& pos,Time until) {
        if(!bound() || !unique()) return -1;
        while(pos<blocks.size() && SDL_GetQueuedAudioSize(out)<2*sizeof(Block)) {
            if(Clock::now()>=until || SDL_QueueAudio(out,blocks[pos].data(),sizeof(Block))) return -1;
            ++pos;
            if(Clock::now()>=until) return -1;
        }
        if(SDL_GetAudioDeviceStatus(out)==SDL_AUDIO_PAUSED) {
            if(Clock::now()>=until) return -1;
            SDL_PauseAudioDevice(out,0);
        }
        if(Clock::now()>=until) return -1;
        return pos==blocks.size() && SDL_GetQueuedAudioSize(out)==0 ? 1 : 0;
    }
};
}
