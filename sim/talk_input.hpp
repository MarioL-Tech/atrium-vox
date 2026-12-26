#pragma once
#include <SDL.h>

namespace vox::talk {
enum Action { None, Language, Consent, Conversation, Destination, Public, Start, Stop, Mute, Exit };

// Hit boxes use client coordinates and paint uses renderer coordinates.
// Only authorize the unscaled, unclipped mapping used by this desktop.
struct CanvasMapping {
    static constexpr int width=960,height=640;
    int clientW=0,clientH=0,outputW=0,outputH=0;
    SDL_Rect viewport{};
    float scaleX=0,scaleY=0;
    int logicalW=-1,logicalH=-1;

    bool complete() const {
        return clientW>=width && clientH>=height && outputW==clientW && outputH==clientH &&
               viewport.x==0 && viewport.y==0 && viewport.w==outputW && viewport.h==outputH &&
               scaleX==1 && scaleY==1 && logicalW==0 && logicalH==0;
    }
};

inline bool completeCanvas(SDL_Window* window,SDL_Renderer* renderer) {
    CanvasMapping m;
    SDL_GetWindowSize(window,&m.clientW,&m.clientH);
    if(SDL_GetRendererOutputSize(renderer,&m.outputW,&m.outputH)!=0 ||
       SDL_GetRenderTarget(renderer) || SDL_RenderIsClipEnabled(renderer)) return false;
    SDL_RenderGetViewport(renderer,&m.viewport);
    SDL_RenderGetScale(renderer,&m.scaleX,&m.scaleY);
    SDL_RenderGetLogicalSize(renderer,&m.logicalW,&m.logicalH);
    return m.complete();
}

// SDL may have pumped a later key release before we poll the mouse press.
// Either the ordered key events or the current snapshot can veto setup.
class Pointer {
    Action pressed=None;
    bool chord=false;
public:
    static constexpr int mask=KMOD_CTRL|KMOD_GUI|KMOD_ALT|KMOD_MODE;
    static bool safety(Action a) { return a==Stop || a==Mute || a==Exit; }
    void key(const SDL_KeyboardEvent& e) {
        chord=e.keysym.mod&mask;
        if(!safety(pressed) && (chord || (e.type==SDL_KEYDOWN && !e.repeat)))
            pressed=None;
    }
    // Losing the frame retires a click, not a held modifier.
    void cancel() { pressed=None; }
    bool edge(Action a,bool down,SDL_Keymod current) {
        if(!safety(a) && (chord || (current&mask))) a=None;
        if(down) {
            pressed=a;
            return false;
        }
        bool activate=a!=None && pressed==a;
        pressed=None;
        return activate;
    }
};
}
