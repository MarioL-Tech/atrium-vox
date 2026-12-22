#define SDL_MAIN_HANDLED
#include <SDL.h>
#include "setup_demo.hpp"

using namespace vox::demo;

struct Panel {
    vox::Color pixels[240][240]{};
    void span(int x,int y,int n,vox::Color color) {
        std::fill_n(&pixels[y][x],n,color);
    }
};
static const char* instruction(Step s) {
    switch(s) {
    case Step::Wifi: return "Enter: simulate phone joining";
    case Step::Portal: return "Enter: Wi-Fi + HTTPS Studio | W: Wi-Fi only";
    case Step::Joining: return "Enter: IPv4 success | F: fail";
    case Step::Studio: return "Studio URL | fingerprint follows";
    case Step::Verify: return "Compare fingerprint on phone | code follows";
    case Step::Code: return "Enter: simulate redemption";
    case Step::Offline: return "O: restore router";
    default: return "R: restart | O: router | I: paired Studio invite";
    }
}
int main() {
    SDL_SetMainReady();
    if(SDL_Init(SDL_INIT_VIDEO)!=0) return 1;
    auto window=SDL_CreateWindow("Vox setup demo",SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,480,480,0);
    auto renderer=window ? SDL_CreateRenderer(window,-1,SDL_RENDERER_SOFTWARE) : nullptr;
    auto texture=renderer ? SDL_CreateTexture(renderer,SDL_PIXELFORMAT_RGB565,
                                             SDL_TEXTUREACCESS_STREAMING,240,240) : nullptr;
    if(!texture) { SDL_Quit(); return 1; }
    Board board;
    Wizard wizard(board);
    Panel panel;
    bool running=true,started=false;
    Step previous=Step::Failed;
    unsigned seconds=0;
    while(running) {
        const int64_t now=int64_t(SDL_GetTicks64())*1000;
        wizard.tick(now);
        SDL_Event e;
        while(SDL_PollEvent(&e)) {
            if(e.type==SDL_QUIT) running=false;
            if(started && e.type==SDL_WINDOWEVENT && e.window.event==SDL_WINDOWEVENT_FOCUS_LOST) {
                wizard.cancel();
            }
            if(e.type!=SDL_KEYDOWN || e.key.repeat) continue;
            auto key=e.key.keysym.sym;
            if(key==SDLK_ESCAPE) running=false;
            if(!started) continue;
            if(key==SDLK_r) { wizard.begin(now); seconds=301; }
            if(key==SDLK_i && wizard.invite(board.cookie,now)) seconds=301;
            if(key==SDLK_o && board.saved) { board.connected=!board.connected; wizard.tick(now); }
            if(key==SDLK_w) submitDemo(wizard,now,form);
            if(key==SDLK_f && wizard.step()==Step::Joining) wizard.joined(now);
            if(key!=SDLK_RETURN) continue;
            switch(wizard.step()) {
            case Step::Wifi: wizard.phoneJoined(now); break;
            case Step::Portal: submitDemo(wizard,now); break;
            case Step::Joining: board.connected=true; wizard.joined(now); break;
            case Step::Code: wizard.redeem(wizard.code(),now); break;
            default: break;
            }
        }
        // SDL can queue transient focus changes while creating the renderer.
        // Boot once after those events, never on a later refocus.
        if(!started && SDL_GetKeyboardFocus()==window) {
            started=true;
            wizard.begin(now);
        }
        if(!started) { SDL_Delay(20); continue; }
        if(previous!=wizard.step() || seconds!=wizard.remaining(now) || wizard.step()==Step::Idle) {
            previous=wizard.step();
            seconds=wizard.remaining(now);
            std::string title=std::string("SIMULATION | ")+instruction(previous);
            if(seconds) title+=" | "+std::to_string(seconds)+"s";
            SDL_SetWindowTitle(window,title.c_str());
            renderSetup(panel,wizard,now);
            SDL_UpdateTexture(texture,nullptr,panel.pixels,sizeof panel.pixels[0]);
        }
        SDL_RenderCopy(renderer,texture,nullptr,nullptr);
        SDL_RenderPresent(renderer);
        SDL_Delay(20);
    }
    SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
}
