#pragma once
#include <SDL.h>
#include <espeak-ng/speak_lib.h>
#include <cstring>
#include "audio_routes.hpp"

// Optional host fixture only. Never pass transcripts or model output to eSpeak.
// Synchronous synthesis: no producer is left running after an interruption.
struct Greetings : vox::Meter {
    SDL_AudioDeviceID output = 0;
    bool quiet = false;
    unsigned volume = 100;
    bool init() {
        if (SDL_InitSubSystem(SDL_INIT_AUDIO)) return false;
        int rate = espeak_Initialize(AUDIO_OUTPUT_SYNCHRONOUS,20,nullptr,
                                     espeakINITIALIZE_DONT_EXIT);
        if (rate<=0 || espeak_SetVoiceByName("en")!=EE_OK) return false;
        SDL_AudioSpec format{};
        format.freq = rate;
        format.format = AUDIO_S16SYS;
        format.channels = 1;
        format.samples = 512;
        output = SDL_OpenAudioDevice(nullptr,0,&format,nullptr,0);
        if (!output) return false;
        espeak_SetSynthCallback([](short* pcm,int count,espeak_EVENT* events) -> int {
            if (!pcm || count<=0) return 0;
            auto* self = static_cast<Greetings*>(events->user_data);
            if (!self) return 1;
            for (int i=0;i<count;++i)
                pcm[i] = int(pcm[i])*int(self->volume)/(self->quiet ? 1600 : 400);
            return SDL_QueueAudio(self->output,pcm,count*sizeof(short)) != 0;
        });
        SDL_PauseAudioDevice(output,0);
        return true;
    }
    void silence() override {
        Meter::silence();
        if (output) SDL_ClearQueuedAudio(output);
    }
    bool drained() const override {
        return !output || SDL_GetQueuedAudioSize(output)==0;
    }
    void greet(const vox::Vox& device, const vox::AudioRoutes& routes, bool morning) {
        if (!output || !routes.mayGreet(*this) || device.silentReaction() || !device.screenOn()) return;
        const auto& c = device.local;
        if (morning ? !c.morning : !device.fadeLeft()) return;
        const char* text = !morning ? "Good night." :
            !c.showBriefing ? "Good morning!" :
            c.sky==vox::Sky::Rain ? "Good morning! Rain, twelve degrees. Focus at nine." :
            c.sky==vox::Sky::Cloud ? "Good morning! Cloudy, sixteen degrees. Focus at nine." :
            "Good morning! Sunny, twenty one degrees. Focus at nine.";
        quiet = device.quietOutput();
        volume = c.volume;
        SDL_ClearQueuedAudio(output);
        if (espeak_Synth(text,std::strlen(text)+1,0,POS_CHARACTER,0,espeakCHARS_UTF8,
                         nullptr,this)!=EE_OK) silence();
    }
    void close() {
        silence();
        SDL_CloseAudioDevice(output);
        output = 0;
        espeak_Terminate();
    }
};
