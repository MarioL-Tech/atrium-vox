#define SDL_MAIN_HANDLED
#include "../sim/greetings.hpp"
#include "../sim/audio_routes.hpp"
#include <cassert>
#include <cstdio>

int main() {
    SDL_SetMainReady();
    SDL_setenv("SDL_AUDIODRIVER","dummy",1);
    Greetings voice;
    vox::AudioRoutes mock(&voice);
    assert(voice.init());
    assert(std::strcmp(SDL_GetCurrentAudioDriver(),"dummy")==0);
    SDL_PauseAudioDevice(voice.output,1);
    vox::Vox device(mock,voice);
    device.link(true);
    device.mute(false);
    device.local.briefing=true;
    mock.setPrivate(device,true);
    device.goodMorning();
    voice.greet(device,mock,true);
    assert(!SDL_GetQueuedAudioSize(voice.output));
    mock.setPrivate(device,false);
    device.goodMorning();
    voice.greet(device,mock,true);
    assert(SDL_GetQueuedAudioSize(voice.output)>0);
    mock.setPrivate(device,true);
    assert(voice.drained());
    mock.setPrivate(device,false);
    assert(voice.drained());
    using Out=vox::AudioRoutes::Output;
    for(auto target:{Out::Headphones,Out::Laptop,Out::TV,Out::Text}) {
        assert(mock.select(device,mock.phrases[unsigned(target)]));
        device.goodMorning();
        voice.greet(device,mock,true);
        assert(voice.drained());
        mock.available(device,target,false);
        device.talk(true);
        device.talk(false);
        assert(mock.display(device,vox::DisplayIntent::Bedtime));
        voice.greet(device,mock,false);
        assert(voice.drained());
        device.interrupt();
        mock.available(device,target,true);
        assert(voice.drained());
    }
    assert(mock.select(device,"Sprich über Vox"));
    device.goodMorning();
    voice.greet(device,mock,true);
    assert(!voice.drained());
    assert(mock.select(device,"Sprich über meine Kopfhörer",true));
    assert(voice.drained());
    voice.greet(device,mock,true);
    assert(voice.drained() && mock.temporary);
    device.talk(true);
    device.talk(false);
    assert(mock.current==Out::Headphones && !mock.temporary);
    device.interrupt();
    device.goodMorning();
    voice.greet(device,mock,true);
    assert(SDL_GetQueuedAudioSize(voice.output)>0);
    device.talk(true);
    assert(!SDL_GetQueuedAudioSize(voice.output));
    device.talk(false);
    assert(mock.display(device,vox::DisplayIntent::Bedtime));
    voice.greet(device,mock,false);
    assert(voice.quiet && SDL_GetQueuedAudioSize(voice.output)>0);
    device.link(false);
    device.link(true);
    voice.greet(device,mock,false);
    assert(!SDL_GetQueuedAudioSize(voice.output));
    assert(mock.select(device,"Sprich über Vox",true));
    device.link(false);
    device.link(true);
    device.goodMorning();
    voice.greet(device,mock,true);
    assert(voice.drained() && mock.resolve()==Out::Text);
    assert(mock.select(device,"Sprich über Vox"));
    device.goodMorning();
    voice.greet(device,mock,true);
    assert(!voice.drained());
    voice.close();
    SDL_Quit();
    std::puts("PASS: synthetic greetings, dummy output, PTT flush, no replay");
}
