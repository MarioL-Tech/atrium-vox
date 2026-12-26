#pragma once
#include <SDL.h>

namespace vox::talk {
enum Action { None, Language, Consent, Conversation, Destination, Public, Start, Stop, Mute, Exit };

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
