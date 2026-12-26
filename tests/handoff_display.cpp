// Standalone Hx1 status walkthrough. No Relay pipe, capture or output.
#define SDL_MAIN_HANDLED
#include "handoff.hpp"
#include <SDL.h>
#include <SDL_ttf.h>
#include <algorithm>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>

namespace {
enum class Page { Start, Stay, Leaving, Node, Returning, Back, Missing, Paused, Late, Stopped };

struct Tour {
    // One Vox fixture at a time. Node and Relay events are supplied slides,
    // never a second selection engine or a new handoff transport.
    std::optional<hx::Endpoint> endpoint{std::in_place,true};
    Page page=Page::Start;
    bool de=true;

    bool ended() const { return page==Page::Late || page==Page::Stopped; }
    void stop() {
        endpoint->stop();
        page=Page::Stopped;
    }
    void next() {
        switch(page) {
        case Page::Start:
            // Supplied preflight: Node is unavailable; no break attempted.
            page=endpoint->active() ? Page::Stay : Page::Paused;
            break;
        case Page::Stay:
            // A new directed request, not reconnect or replay.
            page=endpoint->retire("ok") ? Page::Leaving : Page::Paused;
            break;
        case Page::Leaving:
            page=Page::Node; // supplied Node selection confirmation
            break;
        case Page::Node:
            endpoint.emplace(false);
            page=endpoint->probe() ? Page::Returning : Page::Paused;
            break;
        case Page::Returning:
            // Supplied Node retirement confirmation precedes local recheck.
            page=endpoint->take(hx::Local{}) ? Page::Back : Page::Paused;
            break;
        case Page::Back:
            endpoint->stop();
            endpoint.emplace(true); // next leg starts with the confirmed Vox selection
            page=endpoint->retire("ok") ? Page::Missing : Page::Paused;
            break;
        case Page::Missing:
            page=Page::Paused; // target may have taken; no receipt
            break;
        case Page::Paused:
            page=Page::Late; // late confirmation cannot resume the thread
            break;
        case Page::Late: case Page::Stopped: break;
        }
    }
};

struct Copy { const char *title,*reason,*detail; };
Copy copy(Page page,bool de) {
    switch(page) {
    case Page::Start:
        return de ? Copy{"Verbunden · Vox","Ein Gespräch mit Actuarius","Nur Testdaten · keine Spracherkennung"} :
                    Copy{"Connected · Vox","One conversation with Actuarius","Supplied text · no speech recognition"};
    case Page::Stay:
        return de ? Copy{"Weiter auf Vox","Node nicht verfügbar","Vox bleibt bestätigt. Kein neuer Versuch."} :
                    Copy{"Still on Vox","Node unavailable","Vox is still confirmed. No automatic retry."};
    case Page::Leaving:
        return de ? Copy{"Wechsel zu Node","Neue Anfrage · Vox gestoppt","Bestätigung von Node steht aus."} :
                    Copy{"Switching to Node","Fresh request · Vox stopped","Waiting for Node confirmation."};
    case Page::Node:
        return de ? Copy{"Verbunden · Node","Node bestätigt · Vox inaktiv","Nur die nächste neue Frage geht an Node."} :
                    Copy{"Connected · Node","Node confirmed · Vox inactive","Only the next fresh turn goes to Node."};
    case Page::Returning:
        return de ? Copy{"Zurück zu Vox","Vox bereit · Gespräch erlaubt","Noch nicht verbunden. Warte auf Node."} :
                    Copy{"Returning to Vox","Vox ready · Conversation approved","Not connected yet. Waiting for Node."};
    case Page::Back:
        return de ? Copy{"Verbunden · Vox","Node gestoppt · Vox bestätigt","Keine Übernahme der Mikrofonfreigabe."} :
                    Copy{"Connected · Vox","Node stopped · Vox confirmed","Microphone permission did not transfer."};
    case Page::Missing:
        return de ? Copy{"Wechsel zu Node","Vox gestoppt · Bestätigung fehlt","Auswahl von Node ist ungewiss."} :
                    Copy{"Switching to Node","Vox stopped · No confirmation","Node selection is uncertain."};
    case Page::Paused: case Page::Late:
        return de ? Copy{"Gespräch pausiert",page==Page::Late ? "Späte Bestätigung ignoriert" : "Ausgang unklar · keine Rückkehr",
                         "Gerät erneut wählen. Kein Neustart."} :
                    Copy{"Conversation paused",page==Page::Late ? "Late confirmation ignored" : "Outcome unknown · No fallback",
                         "Choose where to continue. No restart."};
    case Page::Stopped:
        return de ? Copy{"Lokal gestoppt","Test beendet · Vox bleibt aus","Späte Änderungen starten nichts neu."} :
                    Copy{"Stopped locally","Walkthrough ended · Vox remains off","Late changes cannot restart this test."};
    }
    throw std::logic_error("page");
}

constexpr int W=960,H=576;
constexpr SDL_Rect language{790,26,138,42},advance{32,494,476,52},halt{524,494,194,52},exitBox{734,494,194,52};
constexpr SDL_Color bg{10,14,31,255},panel{21,32,55,255},field{32,46,74,255},
    mint{93,228,209,255},paper{233,241,252,255},sub{175,194,220,255},
    gold{255,201,122,255},rose{255,144,167,255};

struct Canvas {
    SDL_Renderer* renderer;
    SDL_Texture* eyes;
    TTF_Font *body,*medium,*large;
    vox::Color pixels[240][240]{};
    void span(int x,int y,int n,vox::Color c) { std::fill_n(pixels[y]+x,n,c); }
    void box(SDL_Rect rect,SDL_Color color) {
        if(SDL_SetRenderDrawColor(renderer,color.r,color.g,color.b,255) ||
           SDL_RenderFillRect(renderer,&rect)) throw std::runtime_error("paint");
    }
    void label(SDL_Rect slot,const char* text,TTF_Font* font,SDL_Color color,bool center=false) {
        std::unique_ptr<SDL_Surface,decltype(&SDL_FreeSurface)> s(
            TTF_RenderUTF8_Blended(font,text,color),SDL_FreeSurface);
        if(!s || s->w>slot.w || s->h>slot.h) throw std::runtime_error("layout");
        SDL_Rect dest{slot.x+(center ? (slot.w-s->w)/2 : 0),slot.y+(slot.h-s->h)/2,s->w,s->h};
        std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> texture(
            SDL_CreateTextureFromSurface(renderer,s.get()),SDL_DestroyTexture);
        if(!texture || SDL_RenderCopy(renderer,texture.get(),nullptr,&dest)) throw std::runtime_error("copy");
    }
    void paint(const Tour& t) {
        const auto p=t.page;
        const bool de=t.de,stopped=p==Page::Stopped,paused=p==Page::Paused || p==Page::Late;
        const bool here=t.endpoint->active(),node=p==Page::Node;
        if(t.endpoint->listening() || t.endpoint->playing() ||
           here!=(p==Page::Start || p==Page::Stay || p==Page::Back)) throw std::logic_error("fixture");
        const auto accent=stopped ? rose : here || node ? mint : gold;
        const auto words=copy(p,de);
        box({0,0,W,H},bg);
        label({32,26,230,42},"Virtual Vox",large,paper);
        label({268,26,510,42},de ? "Hx1   /   Offline-Test · simulierte Übergabe" :
                                     "Hx1   /   Offline test · simulated handoff",body,sub);
        box(language,field);
        label(language,de ? "Tab   DE / en" : "Tab   de / EN",body,mint,true);
        box({32,94,320,374},panel);
        SDL_Rect disk{72,112,240,240};
        vox::face(*this,stopped ? vox::State::Muted : paused ? vox::State::Settling :
                  here || node ? vox::State::Idle : vox::State::Processing,SDL_GetTicks());
        if(SDL_UpdateTexture(eyes,nullptr,pixels,sizeof pixels[0]) ||
           SDL_RenderCopy(renderer,eyes,nullptr,&disk)) throw std::runtime_error("face");
        label({50,360,284,34},de ? "Mikrofon AUS" : "Microphone OFF",medium,paper,true);
        label({50,405,284,34},de ? "Nur Text · Ton aus" : "Text only · Audio off",body,sub,true);

        box({372,94,556,374},panel);
        box({372,94,556,4},accent);
        label({400,120,500,30},de ? "ACTUARIUS   /   GESPRÄCH" : "ACTUARIUS   /   CONVERSATION",body,sub);
        label({400,165,500,50},words.title,large,accent);
        label({400,229,500,36},words.reason,medium,paper);
        label({400,275,500,32},words.detail,body,sub);
        box({396,335,508,108},field);
        bool returning=p==Page::Returning || p==Page::Back;
        bool request=p!=Page::Start && !stopped;
        label({414,348,470,30},request ? (de ? "VORGEGEBENER TEXT" : "SUPPLIED TEXT") :
             (de ? "LOKALE VORSCHAU" : "LOCAL PREVIEW"),body,sub);
        const char* phrase=returning ? (de ? "„Ich bin wieder bei Vox.“" : "“I’m back by Vox.”") :
                                      (de ? "„Ich arbeite jetzt am PC.“" : "“I’m working at my PC now.”");
        label({414,387,470,38},request ? phrase : (de ? "Kein Live-Audio oder Chat" : "No live audio or chat"),medium,paper);

        box(advance,t.ended() ? field : mint);
        label(advance,t.ended() ? (de ? "Ende" : "End") :
              p==Page::Paused ? (de ? "Enter   Späte Bestätigung" : "Enter   Late confirmation") :
                                (de ? "Enter   Weiter" : "Enter   Next"),medium,t.ended() ? sub : bg,true);
        box(halt,field);
        label(halt,de ? "X   Stopp" : "X   Stop",medium,stopped ? sub : rose,true);
        box(exitBox,field);
        label(exitBox,de ? "Esc   Ende" : "Esc   Exit",medium,paper,true);
        SDL_RenderPresent(renderer);
    }
};
}

int main(int argc,char** argv) try {
    if(argc!=3 || std::string_view(argv[1])!="--owner-preview") return 2;
    SDL_SetMainReady();
    SDL_SetHint(SDL_HINT_FRAMEBUFFER_ACCELERATION,"0");
    if(SDL_Init(SDL_INIT_VIDEO) || TTF_Init()) throw std::runtime_error("video");
    SDL_Rect desktop{};
    if(SDL_GetDisplayUsableBounds(0,&desktop) || desktop.w<800 || desktop.h<480)
        throw std::runtime_error("display");
    int w=desktop.w>=W && desktop.h>=H ? W : 800;
    std::unique_ptr<SDL_Window,decltype(&SDL_DestroyWindow)> window(
        SDL_CreateWindow("Virtual Vox · Hx1",SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,w,w*3/5,0),SDL_DestroyWindow);
    std::unique_ptr<SDL_Renderer,decltype(&SDL_DestroyRenderer)> renderer(
        window ? SDL_CreateRenderer(window.get(),-1,SDL_RENDERER_SOFTWARE) : nullptr,SDL_DestroyRenderer);
    if(!renderer || SDL_RenderSetLogicalSize(renderer.get(),W,H)) throw std::runtime_error("renderer");
    std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> eyes(
        SDL_CreateTexture(renderer.get(),SDL_PIXELFORMAT_RGB565,SDL_TEXTUREACCESS_STREAMING,240,240),SDL_DestroyTexture);
    auto font=[&](int size) {
        return std::unique_ptr<TTF_Font,decltype(&TTF_CloseFont)>(TTF_OpenFont(argv[2],size),TTF_CloseFont);
    };
    auto body=font(19),medium=font(23),large=font(34);
    if(!eyes || !body || !medium || !large) throw std::runtime_error("assets");
    Canvas panelUI{renderer.get(),eyes.get(),body.get(),medium.get(),large.get()};
    for(auto& row:panelUI.pixels) std::fill_n(row,240,vox::rgb(panel.r,panel.g,panel.b));
    Tour tour;
    SDL_Rect pressed{};
    for(bool open=true;open;) {
        panelUI.paint(tour);
        SDL_Event e;
        if(!SDL_WaitEventTimeout(&e,50)) continue;
        if(e.type==SDL_QUIT) break;
        if(e.type==SDL_KEYDOWN && !e.key.repeat) {
            switch(e.key.keysym.sym) {
            case SDLK_ESCAPE:open=false;break;
            case SDLK_x:case SDLK_m:tour.stop();break;
            case SDLK_TAB:tour.de=!tour.de;break;
            case SDLK_RETURN:case SDLK_KP_ENTER:case SDLK_RIGHT:tour.next();break;
            }
        }
        if(e.type==SDL_MOUSEBUTTONDOWN && e.button.button==SDL_BUTTON_LEFT) {
            SDL_Point point{e.button.x,e.button.y};
            pressed={};
            for(auto b:{language,advance,halt,exitBox}) if(SDL_PointInRect(&point,&b)) pressed=b;
        }
        if(e.type==SDL_MOUSEBUTTONUP && e.button.button==SDL_BUTTON_LEFT) {
            SDL_Point point{e.button.x,e.button.y};
            if(SDL_PointInRect(&point,&pressed)) {
                if(pressed.x==language.x) tour.de=!tour.de;
                else if(pressed.x==advance.x) tour.next();
                else if(pressed.x==halt.x) tour.stop();
                else open=false;
            }
            pressed={};
        }
    }
    tour.stop();
    return 0;
} catch(...) {
    std::fputs("Virtual Vox Hx1: need SDL video (800x480 or larger) and a fitting sans font.\n",stderr);
    return 1;
}
