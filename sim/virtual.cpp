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
    auto action=[&](Panel::Control control,bool once) {
        switch(control) {
        case Panel::Start: app.begin(SDL_GetTicks()); break;
        case Panel::DE: case Panel::EN:
            if((control==Panel::DE)!=de && app.choose(de ? english : german)) de=!de;
            break;
        case Panel::Stop: if(app.active()) app.stop(); break;
        case Panel::Mute: app.mute(); break;
        case Panel::Reconnect: app.reconnect(); break;
        case Panel::Privacy: app.privacy(); break;
        case Panel::Link: app.availability(); break;
        case Panel::Local: case Panel::Phones: case Panel::Text:
            app.select(control==Panel::Local ? Out::Vox : control==Panel::Phones ?
                       Out::Headphones : Out::Text,once);
            break;
        case Panel::None: break;
        }
    };
    auto pressed=Panel::None;
    uint32_t last=SDL_GetTicks();
    while(running) {
        SDL_Event e;
        while(SDL_PollEvent(&e)) {
            if(e.type==SDL_QUIT) running=false;
            if(e.type==SDL_WINDOWEVENT) {
                if(e.window.event==SDL_WINDOWEVENT_FOCUS_LOST || e.window.event==SDL_WINDOWEVENT_MINIMIZED) {
                    focused=false;
                    pressed=panel.hover=Panel::None;
                    if(app.active()) app.stop();
                } else if(e.window.event==SDL_WINDOWEVENT_FOCUS_GAINED) focused=true;
                else if(e.window.event==SDL_WINDOWEVENT_LEAVE) pressed=panel.hover=Panel::None;
            }
            if(!focused) continue;
            if(e.type==SDL_MOUSEMOTION) panel.hover=Panel::hit(e.motion.x,e.motion.y);
            if((e.type==SDL_MOUSEBUTTONDOWN || e.type==SDL_MOUSEBUTTONUP) &&
               e.button.button==SDL_BUTTON_LEFT) {
                auto control=Panel::hit(e.button.x,e.button.y);
                if(e.type==SDL_MOUSEBUTTONDOWN) {
                    bool ready=!app.active() && !app.waiting();
                    if(control==Panel::Start && (!ready || app.view().state()==State::Muted))
                        control=Panel::None;
                    if((control==Panel::DE || control==Panel::EN) && !ready) control=Panel::None;
                    pressed=control;
                }
                else {
                    if(control==pressed) action(control,SDL_GetModState()&KMOD_SHIFT);
                    pressed=Panel::None;
                }
            }
            if(e.type!=SDL_KEYDOWN || e.key.repeat) continue;
            auto key=e.key.keysym.sym;
            switch(key) {
            case SDLK_ESCAPE: running=false; break;
            case SDLK_RETURN: action(Panel::Start,false); break;
            case SDLK_TAB: action(de ? Panel::EN : Panel::DE,false); break;
            case SDLK_x: action(Panel::Stop,false); break;
            case SDLK_m: action(Panel::Mute,false); break;
            case SDLK_r: action(Panel::Reconnect,false); break;
            case SDLK_p: action(Panel::Privacy,false); break;
            case SDLK_9: action(Panel::Link,false); break;
            case SDLK_1: case SDLK_2: case SDLK_3:
                action(key==SDLK_1 ? Panel::Local : key==SDLK_2 ? Panel::Phones : Panel::Text,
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
