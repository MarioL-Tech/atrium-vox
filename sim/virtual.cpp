#define SDL_MAIN_HANDLED
#include "virtual_panel.hpp"
#include <chrono>
#include <cstdio>
#ifdef VOX_RELAY_TRIAL
#include "../tests/relay_trial.hpp"
#endif

using namespace vox;
using namespace vox::sim;
using Out=VirtualVox::Out;
using Quiet=VirtualVox::Quiet;

int main(int argc,char** argv) {
    if(argc!=1) {
        if(argc==2 && (std::string_view(argv[1])=="--help" || std::string_view(argv[1])=="-h")) {
            std::puts("Virtual Vox: offline simulation. No microphone, speakers or account.\n"
                      "Run virtual-vox without arguments in a graphical desktop session.\n"
                      "Prepared samples only. Tab switches DE/EN. No speech recognition.\n"
                      "\n"
                      "S  Single (default)   G  Guided pair   Q  Silence\n"
                      "In Silence: U unrelated speech, T thanks, A ambiguous question.\n"
                      "W  After Ambiguous, prepare a weather comparison. Delete clears the view.\n"
                      "Enter or keypad Enter starts ONE sample. Start each follow-up separately.\n"
                      "Arrows browse controls; Enter selects the outline. F6 leaves navigation.\n"
                      "X  Stop the sample or audio, not submitted text. M  Toggle mute. Esc  Exit.\n"
                      "\n"
                      "1  Mock Vox    2  Mock headphones    3  Text only    P  Private mode\n"
                      "Shift + 1/2/3 applies to one submission. Undo once discards an unused choice.\n"
                      "Private replies use mock headphones or text. 9 toggles headphone availability.\n"
                      "After loss, reselect an available output. Reconnecting alone keeps text.\n"
                      "R  Simulate reconnect; recover pending text without replay.\n"
                      "B  Open or leave a fixed recovery illustration while idle. No request is sent.");
            return 0;
        }
        std::fputs("Usage: virtual-vox [--help]\n",stderr);
        return 2;
    }
    SDL_SetMainReady();
    SDL_setenv("SDL_AUDIODRIVER","dummy",1);
    // The panel already uses a software renderer. Avoid a second graphics
    // context just for uploading the window framebuffer.
    SDL_SetHint(SDL_HINT_FRAMEBUFFER_ACCELERATION,"0");
    auto failure=[](const char* reason) {
        std::fprintf(stderr,"Virtual Vox: %s\n",reason);
        SDL_Quit();
        return 1;
    };
    if(SDL_Init(SDL_INIT_VIDEO)!=0)
        return failure("no SDL video display. Run in a graphical desktop session or use --help.");
    // Keep the 11:7 panel inside small usable desktops. SDL applies the
    // same logical transform to the pointer and the software renderer.
    auto fit=[](int display) {
        SDL_Rect desktop{};
        if(SDL_GetDisplayUsableBounds(display,&desktop)!=0) return 80;
        // Sacrifice optional margins before denying a usable first frame.
        // The actual client area and indicator bounds are still checked.
        int floor=desktop.w>=550 && desktop.h>=350 ? 50 : 1;
        return std::max(floor,std::min({80,(desktop.w-16)/11,(desktop.h-32)/7}));
    };
    int unit=fit(0);
    auto window=SDL_CreateWindow("Virtual Vox",SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,
                                 11*unit,7*unit,SDL_WINDOW_RESIZABLE);
    auto renderer=window ? SDL_CreateRenderer(window,-1,SDL_RENDERER_SOFTWARE) : nullptr;
    auto texture=renderer ? SDL_CreateTexture(renderer,SDL_PIXELFORMAT_RGB565,SDL_TEXTUREACCESS_STREAMING,240,240) : nullptr;
    if(!window) return failure("could not open a window. Check the graphical session.");
    if(!renderer || !texture || SDL_RenderSetLogicalSize(renderer,880,560)!=0)
        return failure("could not prepare the SDL software display. Check SDL2 support.");
    // At fractional scales, scaling each 2-pixel glyph cell independently
    // leaves gaps. Compose at native size, then filter the finished panel.
    SDL_Texture* canvas=nullptr;
    struct Layout { int width,height,display; bool faceVisible; };
    // X11 reports global window coordinates. Do not invent coordinates
    // on compositors that keep placement private. This is not occlusion
    // detection; focus and presentation checks still apply separately.
    bool positioned=SDL_strcmp(SDL_GetCurrentVideoDriver(),"x11")==0;
    auto layout=[&] {
        Layout result{0,0,SDL_GetWindowDisplayIndex(window),!positioned};
        SDL_GetWindowSize(window,&result.width,&result.height);
        SDL_Rect bounds{};
        if(positioned && result.display>=0 && !SDL_GetDisplayBounds(result.display,&bounds)) {
            int x=0,y=0;
            SDL_GetWindowPosition(window,&x,&y);
            // Same centered logical viewport as SDL. Include the status
            // under the face, plus a small margin for pixel rounding.
            double scale=std::min(result.width/880.,result.height/560.);
            double left=double(x)-bounds.x+(result.width-880*scale)/2;
            double top=double(y)-bounds.y+(result.height-560*scale)/2;
            result.faceVisible=left+25*scale>=2 && top+74*scale>=2 &&
                left+395*scale<=bounds.w-2 && top+481*scale<=bounds.h-2;
        }
        return result;
    };
    auto surface=layout();
    auto changed=[&] {
        auto current=layout();
        return surface.width!=current.width || surface.height!=current.height ||
               surface.display!=current.display || surface.faceVisible!=current.faceVisible;
    };
    if(!prepareVoices()) { SDL_Quit(); return 1; }
    Panel panel{renderer,texture};
    FixturePeer peer;
    try { peer.prepare(german); }
    catch(const SampleFailure&) {
        espeak_Terminate();
        SDL_Quit();
        return SampleFailure::report();
    }
#ifdef VOX_RELAY_TRIAL
    VirtualVox app(peer,trial::record);
    trial::Exchange exchange;
    if(!trial::setup() || !app.startTrial()) return failure("use the isolated offline trial runner.");
#else
    VirtualVox app(peer);
#endif
    bool running=true,de=true,focused=false;
    auto foreground=[&] {
        auto flags=SDL_GetWindowFlags(window);
        return SDL_GetKeyboardFocus()==window && (flags&SDL_WINDOW_SHOWN) &&
               !(flags&(SDL_WINDOW_MINIMIZED|SDL_WINDOW_HIDDEN));
    };
    focused=foreground();
    // A long event-loop stall must not look like a recent presentation
    // merely because the simulated 32-bit device tick wrapped back around.
    using Clock=std::chrono::steady_clock;
    std::optional<Clock::time_point> presented;
    auto fresh=[&] {
        return presented && !changed() &&
               Clock::now()-*presented<std::chrono::milliseconds(VirtualVox::presentationMs);
    };
    auto pressed=Panel::None;
    Panel::Control shown=Panel::None;
    struct Presented {
        bool start=false,clear=false,undo=false,unmute=false,privateOn=false;
    } controls;
    auto supersede=[&](Panel::Control control) {
        shown=Panel::None;
        // A shortcut supersedes an unfinished click. Preserve a pending
        // Stop or mute, but never let a release undo a newer mute.
        if(pressed!=Panel::Stop && !(pressed==Panel::Mute && control!=Panel::Mute &&
                                    app.view().state()!=State::Muted))
            pressed=Panel::None;
    };
    auto dispatch=[&](Panel::Control control,bool once) {
        supersede(control);
        // A newly selected script, output or unmute needs a presentation
        // of its own. Never reuse Start from an earlier event in the batch.
        auto permit=controls;
        controls={};
        // Buffered input may still make things quieter, never unmute,
        // clear a held route, or grant a fresh listening epoch.
        if((!fresh() || !foreground()) && control!=Panel::Stop &&
           !(control==Panel::Mute && app.view().state()!=State::Muted)) return;
        if((panel.examples || app.trial()) && !panel.enabled(control,app)) return;
        if(panel.enabled(control,app)) panel.pausedInput=false;
        switch(control) {
        case Panel::Examples: case Panel::Back:
            // Opening a different page would discard the pending mute
            // preserved by supersede(). Let the owner finish it first.
            if(pressed==Panel::Mute) break;
            if(panel.enabled(control,app)) {
                panel.examples=control==Panel::Examples;
                panel.step=panel.ending=0;
                pressed=panel.hover=panel.cursor=Panel::None;
                if(panel.navigating) panel.cursor=panel.examples ? Panel::Advance : Panel::Examples;
                presented.reset(); // do not transfer buffered input between pages
            }
            break;
        case Panel::Advance: panel.step=(panel.step+1)%3; break;
        case Panel::Cycle:
            panel.ending=(panel.ending+1)%std::size(Panel::endings);
            panel.step=0;
            break;
        case Panel::Start:
            if(permit.start && panel.enabled(control,app)) app.begin(SDL_GetTicks());
            break;
        case Panel::DE: case Panel::EN:
            if((control==Panel::DE)!=de) {
                auto quiet=app.weatherGuide() ? Quiet::Ambiguous : app.silenceCase();
                if(quiet==Quiet::Off ? app.scenario(app.guided(),!de) : app.silence(quiet,!de)) de=!de;
            }
            break;
        case Panel::Weather: app.compareWeather(); break;
        case Panel::Clear: if(permit.clear) app.clearView(); break;
        case Panel::UndoOnce: if(permit.undo) app.undoOnce(); break;
        case Panel::Single: case Panel::Guided: app.scenario(control==Panel::Guided,de); break;
        case Panel::Silence: app.silence(Quiet::Unrelated,de); break;
        case Panel::Unrelated: case Panel::Thanks: case Panel::Ambiguous:
            if(app.silenceCase()!=Quiet::Off)
                app.silence(control==Panel::Unrelated ? Quiet::Unrelated :
                            control==Panel::Thanks ? Quiet::Thanks : Quiet::Ambiguous,de);
            break;
        case Panel::Stop: if(app.active()) app.stop(); break;
        case Panel::Mute:
            // Mute immediately. Its inverse needs a new, visible Unmute
            // control, not a second key or click queued against Mute.
            if(app.view().state()!=State::Muted || permit.unmute) app.mute();
            break;
        case Panel::Reconnect: app.reconnect(); break;
        case Panel::Privacy:
            if(!app.audio().privacy || permit.privateOn) app.privacy();
            break;
        case Panel::Link: app.availability(); break;
        case Panel::OnceLocal: case Panel::OncePhones: case Panel::OnceText:
            app.select(control==Panel::OnceLocal ? Out::Vox : control==Panel::OncePhones ?
                       Out::Headphones : Out::Text,true);
            break;
        case Panel::Local: case Panel::Phones: case Panel::Text:
            app.select(control==Panel::Local ? Out::Vox : control==Panel::Phones ?
                       Out::Headphones : Out::Text,once);
            break;
        case Panel::None: break;
        }
    };
    auto action=[&](Panel::Control control,bool once) {
        try { dispatch(control,once); }
        catch(const SampleFailure&) { /* Start stays disabled until a complete selection. */ }
    };
    constexpr int chordMask=KMOD_CTRL|KMOD_ALT|KMOD_GUI|KMOD_MODE;
    bool pressOnce=false,shift=false,chord=false;
    auto quieter=[&](Panel::Control c) {
        return c==Panel::Stop || (c==Panel::Mute && app.view().state()!=State::Muted);
    };
    auto suspend=[&](VirtualVox::Halt reason=VirtualVox::Halt::Focus) {
        if(!app.active() && reason==VirtualVox::Halt::Display) panel.pausedInput=true;
        presented.reset();
        controls={};
        shown=panel.cursor=Panel::None;
        pressed=panel.hover=Panel::None;
        // A stall or resize retires the pointer gesture, not a held key.
        // SDL_GetModState can already include a release queued after the
        // next mouse-down, so retain the event-ordered modifier state.
        if(reason==VirtualVox::Halt::Focus) shift=chord=false;
        if(app.active()) app.stop(reason);
    };
    uint32_t last=SDL_GetTicks();
    while(running) {
        if(changed()) suspend(VirtualVox::Halt::Geometry);
        else if(presented && !fresh()) suspend(VirtualVox::Halt::Display);
        SDL_Event e;
        // Closing the window is final. Do not process a buffered Start
        // or output change while waiting for SDL's subsequent quit event.
        while(running && SDL_PollEvent(&e)) {
            if(e.type==SDL_QUIT ||
               (e.type==SDL_WINDOWEVENT && e.window.event==SDL_WINDOWEVENT_CLOSE)) {
                running=false;
                break;
            }
            if(e.type==SDL_WINDOWEVENT) {
                if(e.window.event==SDL_WINDOWEVENT_FOCUS_LOST || e.window.event==SDL_WINDOWEVENT_MINIMIZED ||
                   e.window.event==SDL_WINDOWEVENT_HIDDEN) {
                    focused=false;
                    suspend();
                } else if(e.window.event==SDL_WINDOWEVENT_FOCUS_GAINED) focused=true;
                else if(e.window.event==SDL_WINDOWEVENT_SIZE_CHANGED ||
                        e.window.event==SDL_WINDOWEVENT_RESIZED) suspend(VirtualVox::Halt::Geometry);
                else if(e.window.event==SDL_WINDOWEVENT_LEAVE) pressed=panel.hover=Panel::None;
            }
            if(!focused) continue;
            // Read modifiers in event order, even if a key release is
            // already queued by the time we handle a pointer press.
            if(e.type==SDL_KEYDOWN || e.type==SDL_KEYUP) {
                shift=e.key.keysym.mod&KMOD_SHIFT;
                chord=e.key.keysym.mod&chordMask;
                // Modifiers pressed and released during a click must not
                // turn a desktop gesture into a Start or permanent choice.
                if(chord && !quieter(pressed)) pressed=Panel::None;
                if(shift && pressed!=Panel::None) pressOnce=true;
            }
            if(e.type==SDL_MOUSEMOTION) panel.hover=panel.hit(e.motion.x,e.motion.y,app);
            if((e.type==SDL_MOUSEBUTTONDOWN || e.type==SDL_MOUSEBUTTONUP) &&
               e.button.button==SDL_BUTTON_LEFT) {
                auto control=panel.hit(e.button.x,e.button.y,app);
                if((chord || (SDL_GetModState()&chordMask)) && !quieter(control)) control=Panel::None;
                if(e.type==SDL_MOUSEBUTTONDOWN) {
                    if((control==Panel::Start && !controls.start) ||
                       (control==Panel::Mute && !quieter(control) && !controls.unmute) ||
                       (control==Panel::Privacy && app.audio().privacy && !controls.privateOn) ||
                       (control==Panel::Clear && !controls.clear) ||
                       (control==Panel::UndoOnce && !controls.undo)) control=Panel::None;
                    shown=panel.cursor=Panel::None;
                    if(!fresh() && !quieter(control)) control=Panel::None;
                    pressed=control;
                    pressOnce=shift || (SDL_GetModState()&KMOD_SHIFT);
                } else {
                    if(control==pressed) action(control,pressOnce || shift || (SDL_GetModState()&KMOD_SHIFT));
                    pressed=Panel::None;
                }
            }
            if(e.type!=SDL_KEYDOWN || e.key.repeat) continue;
            auto key=e.key.keysym.sym;
            if(chord && key!=SDLK_x && !(key==SDLK_m && quieter(Panel::Mute))) continue;
            switch(key) {
            case SDLK_ESCAPE: running=false; break;
            case SDLK_LEFT: case SDLK_UP: case SDLK_RIGHT: case SDLK_DOWN:
                if(fresh() && foreground()) {
                    supersede(Panel::None);
                    panel.pausedInput=false;
                    panel.navigate(app,key==SDLK_RIGHT || key==SDLK_DOWN);
                }
                break;
            case SDLK_F6:
                if(fresh() && foreground()) {
                    supersede(Panel::None);
                    panel.pausedInput=false;
                    panel.cursor=Panel::None;
                    panel.navigating=!panel.navigating;
                    if(panel.navigating) panel.navigate(app,true);
                    else controls.start=false; // no queued Enter fallback to Start
                }
                break;
            case SDLK_RETURN: case SDLK_KP_ENTER:
                if(!panel.navigating) action(panel.examples ? Panel::Advance : Panel::Start,false);
                else if(shown==panel.cursor && panel.enabled(shown,app)) {
                    action(shown,shift);
                }
                break;
            case SDLK_b: action(panel.examples ? Panel::Back : Panel::Examples,false); break;
            case SDLK_s: action(Panel::Single,false); break;
            case SDLK_g: action(Panel::Guided,false); break;
            case SDLK_q: action(Panel::Silence,false); break;
            case SDLK_w: action(Panel::Weather,false); break;
            case SDLK_DELETE: action(Panel::Clear,false); break;
            case SDLK_u: action(Panel::Unrelated,false); break;
            case SDLK_t: action(Panel::Thanks,false); break;
            case SDLK_a: action(Panel::Ambiguous,false); break;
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
#ifdef VOX_RELAY_TRIAL
        exchange.step(app,SDL_GetTicks());
#endif
        auto flags=SDL_GetWindowFlags(window);
        if(flags&(SDL_WINDOW_MINIMIZED|SDL_WINDOW_HIDDEN)) {
            suspend();
            // Text may settle while hidden. Never render, acknowledge a
            // scanout, or replay missed input blocks on restore.
            if(app.waiting()) app.tick(SDL_GetTicks());
            SDL_WaitEventTimeout(nullptr,app.waiting() ? 20 : 500);
            continue;
        }
        if(changed()) {
            suspend(VirtualVox::Halt::Geometry);
            auto prior=surface;
            surface=layout();
            if(surface.display>=0 && prior.display!=surface.display) {
                int limit=fit(surface.display);
                if(surface.width>11*limit || surface.height>7*limit)
                    SDL_SetWindowSize(window,11*limit,7*limit);
            }
        }
        if(surface.width<550 || surface.height<350 || !surface.faceVisible) {
            suspend(VirtualVox::Halt::Geometry);
            if(app.waiting()) app.tick(SDL_GetTicks());
            panel.lastTitle.clear();
            SDL_SetWindowTitle(window,surface.faceVisible ? "Virtual Vox | Enlarge window to 550 x 350" :
                               "Virtual Vox | Move face on screen");
            SDL_SetRenderDrawColor(renderer,10,14,31,255);
            SDL_RenderClear(renderer);
            panel.label(188,205,surface.faceVisible ? "ENLARGE WINDOW" : "MOVE ON SCREEN",Panel::white,6);
            if(surface.faceVisible) panel.label(236,284,"MINIMUM 550 X 350",Panel::mint,4);
            panel.label(308,362,"ESC TO EXIT",Panel::dim,4);
            SDL_RenderPresent(renderer);
            SDL_WaitEventTimeout(nullptr,100);
            continue;
        }
        // A newly enabled epoch must be presented before its first sample.
        auto epoch=app.epoch();
        bool scale=surface.width!=880 || surface.height!=560;
        if(scale && !canvas) {
            canvas=SDL_CreateTexture(renderer,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_TARGET,880,560);
            if(!canvas || SDL_SetTextureScaleMode(canvas,SDL_ScaleModeLinear)!=0) {
                app.stop();
                return failure("could not scale the desktop panel. Check SDL2 support.");
            }
        }
        SDL_SetRenderDrawColor(renderer,10,14,31,255);
        if((scale && (SDL_RenderClear(renderer)!=0 || SDL_SetRenderTarget(renderer,canvas)!=0)) ||
           !panel.draw(window,app,peer,SDL_GetTicks()) ||
           (scale && (SDL_SetRenderTarget(renderer,nullptr)!=0 ||
                       SDL_RenderCopy(renderer,canvas,nullptr,nullptr)!=0))) {
            app.stop();
            return failure("desktop rendering failed. The simulated turn has stopped.");
        }
        SDL_RenderPresent(renderer);
        SDL_PumpEvents();
        auto now=SDL_GetTicks();
        // Never credit a late presentation to the preceding activation.
        // Drain buffered presses against an invalid frame first.
        if(changed()) suspend(VirtualVox::Halt::Geometry);
        else if(!focused || !foreground()) suspend();
        else if(presented && !fresh()) suspend(VirtualVox::Halt::Display);
        else {
            presented=Clock::now();
            shown=panel.cursor;
            // Before tick: it can settle the reply and enable a follow-up
            // that was not actually shown on this frame.
            controls.start=panel.enabled(Panel::Start,app);
            controls.clear=panel.enabled(Panel::Clear,app);
            controls.undo=panel.enabled(Panel::UndoOnce,app);
            controls.unmute=app.view().state()==State::Muted && panel.enabled(Panel::Mute,app);
            controls.privateOn=app.audio().privacy && panel.enabled(Panel::Privacy,app);
            if(epoch && !app.visible(epoch,now)) suspend(VirtualVox::Halt::Display);
        }
        if(now-last>=20) {
            try { app.tick(now); }
            catch(const SampleFailure&) { /* The controller retired playback and retained final text. */ }
            last=now;
        }
        // A visible idle frame stays well inside the freshness budget.
        // Wake on real events even between 20 ms audio deadlines.
        auto elapsed=SDL_GetTicks()-last;
        if(!app.active() && !app.waiting()) SDL_WaitEventTimeout(nullptr,40);
        else if(elapsed<20) SDL_WaitEventTimeout(nullptr,int(20-elapsed));
    }
    app.stop();
    espeak_Terminate();
    if(canvas) SDL_DestroyTexture(canvas);
    SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
}
