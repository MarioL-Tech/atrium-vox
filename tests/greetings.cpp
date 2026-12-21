#define SDL_MAIN_HANDLED
#include "../sim/greetings.hpp"
#include <cassert>
#include <cstdio>

int main() {
    SDL_SetMainReady();
    SDL_setenv("SDL_AUDIODRIVER","dummy",1);
    Greetings voice;
    assert(voice.init());
    assert(std::strcmp(SDL_GetCurrentAudioDriver(),"dummy")==0);
    SDL_PauseAudioDevice(voice.output,1);
    vox::Mock mock;
    vox::Vox device(mock,voice);
    device.link(true);
    device.mute(false);
    device.local.briefing=true;
    device.goodMorning();
    voice.greet(device,true);
    assert(SDL_GetQueuedAudioSize(voice.output)>0);
    device.talk(true);
    assert(!SDL_GetQueuedAudioSize(voice.output));
    device.talk(false);
    assert(mock.display(device,vox::DisplayIntent::Bedtime));
    voice.greet(device,false);
    assert(voice.quiet && SDL_GetQueuedAudioSize(voice.output)>0);
    device.link(false);
    device.link(true);
    voice.greet(device,false);
    assert(!SDL_GetQueuedAudioSize(voice.output));
    voice.close();
    SDL_Quit();
    std::puts("PASS: synthetic greetings, dummy output, PTT flush, no replay");
}
