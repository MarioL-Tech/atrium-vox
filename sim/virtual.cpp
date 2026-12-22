#define SDL_MAIN_HANDLED
#include "virtual_panel.hpp"

using namespace vox;
using namespace vox::sim;
using Out=VirtualVox::Out;

int main() {
    SDL_SetMainReady();
    SDL_setenv("SDL_AUDIODRIVER","dummy",1);
    if(SDL_Init(SDL_INIT_VIDEO)!=0) return 1;
    auto window=SDL_CreateWindow("Virtual Vox",SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,880,560,0);
    auto renderer=window ? SDL_CreateRenderer(window,-1,SDL_RENDERER_SOFTWARE) : nullptr;
    auto texture=renderer ? SDL_CreateTexture(renderer,SDL_PIXELFORMAT_RGB565,SDL_TEXTUREACCESS_STREAMING,240,240) : nullptr;
    if(!texture) { SDL_Quit(); return 1; }
    synthetic::init();
    Panel panel{renderer,texture};
    FixturePeer peer;
    peer.prepare(german);
    VirtualVox app(peer);
    bool running=true,de=true,focused=true;
    uint32_t last=SDL_GetTicks();
    while(running) {
        SDL_Event e;
        while(SDL_PollEvent(&e)) {
            if(e.type==SDL_QUIT) running=false;
            if(e.type==SDL_WINDOWEVENT) {
                if(e.window.event==SDL_WINDOWEVENT_FOCUS_LOST || e.window.event==SDL_WINDOWEVENT_MINIMIZED) {
                    focused=false;
                    if(app.active()) app.stop();
                } else if(e.window.event==SDL_WINDOWEVENT_FOCUS_GAINED) focused=true;
            }
            if(e.type!=SDL_KEYDOWN || e.key.repeat || !focused) continue;
            auto key=e.key.keysym.sym;
            switch(key) {
            case SDLK_ESCAPE: running=false; break;
            case SDLK_RETURN: app.begin(SDL_GetTicks()); break;
            case SDLK_TAB:
                if(app.choose(de ? english : german)) de=!de;
                break;
            case SDLK_x: app.stop(); break;
            case SDLK_m: app.mute(); break;
            case SDLK_r: app.reconnect(); break;
            case SDLK_p: app.privacy(); break;
            case SDLK_9: app.availability(); break;
            case SDLK_1: case SDLK_2: case SDLK_3:
                app.select(key==SDLK_1 ? Out::Vox : key==SDLK_2 ? Out::Headphones : Out::Text,
                           e.key.keysym.mod & KMOD_SHIFT);
                break;
            }
        }
        if(!running) break;
        // A newly enabled epoch must be presented before its first sample.
        auto epoch=app.epoch();
        if(!panel.draw(window,app,peer,SDL_GetTicks())) { app.stop(); return 1; }
        SDL_RenderPresent(renderer);
        auto now=SDL_GetTicks();
        if(epoch && !app.visible(epoch,now)) app.stop();
        if(now-last>=20) {
            app.tick(now);
            last=now;
        }
        auto elapsed=SDL_GetTicks()-last;
        if(elapsed<20) SDL_Delay(20-elapsed);
    }
    app.stop();
    espeak_Terminate();
    SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
}
