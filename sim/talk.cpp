#define SDL_MAIN_HANDLED
#include "talk_input.hpp"
#include "talk_reply.hpp"
#include "talk_session.hpp"
#include "../firmware/display/face.hpp"
#include <SDL_ttf.h>
#include <memory>

namespace vt=vox::talk;
using namespace vt;
namespace {
constexpr SDL_Color ink{10,14,31,255},paper{233,241,252,255},sub{170,190,218,255},
                    mint{93,228,209,255},pink{255,135,162,255},card{23,34,58,255};
constexpr int width=CanvasMapping::width,height=CanvasMapping::height;
constexpr SDL_Rect transcriptCard{381,90,553,105};
constexpr SDL_Rect transcriptText{398,131,520,58},replyText{398,255,520,183};
constexpr SDL_Rect outputName{28,508,891,42};

// Only the open conversation uses localized window chrome. The small
// face font has ASCII capitals; the main status uses the full sans font.
struct GermanStage { const char* status; const char* face; };
constexpr GermanStage germanStages[]={
    {"Mikrofon aus","BEREIT"}, {"Vox hört zu","MIKRO AN"},
    {"Lokale Erkennung","ERKENNUNG"}, {"Warte auf Relay","WARTE"},
    {"Antwort wird vertont","STIMME"}, {"Vox spricht","SPRICHT"},
    {"Pause · Mikrofon aus","PAUSE"}, {"Sitzung beendet","ENDE"}
};
static_assert(std::size(germanStages)==int(Stage::Closed)+1);

struct Scroll {
    int offset=0,limit=0;
    bool startAtEnd=false;
    void move(int pixels) { offset=std::clamp(offset+pixels,0,limit); }
};
struct Reading {
    Scroll transcript,reply,output;
    void review(bool down) { output.move(down ? outputName.h/2 : -outputName.h/2); }
    void step(bool question,bool down) {
        // Overlap consecutive views, even in the short transcript card.
        int pixels=question ? transcriptText.h/2 : 60;
        (question ? transcript : reply).move(down ? pixels : -pixels);
    }
    void wheel(const SDL_MouseWheelEvent& event,bool setup) {
        if(!event.y) return;
#if SDL_VERSION_ATLEAST(2,26,0)
        SDL_Point cursor{event.mouseX,event.mouseY};
#else
        SDL_Point cursor{};
        SDL_GetMouseState(&cursor.x,&cursor.y);
#endif
        bool down=(event.y<0)!=(event.direction==SDL_MOUSEWHEEL_FLIPPED);
        if(!setup) step(SDL_PointInRect(&cursor,&transcriptCard),down);
        else if(SDL_PointInRect(&cursor,&outputName)) review(down);
    }
};

struct Button { Action action; SDL_Rect box; };
constexpr Button buttons[]={
    {Language,{386,106,210,47}}, {Consent,{386,326,544,48}},
    {Conversation,{28,342,318,60}},
    {Destination,{386,390,544,48}}, {Public,{386,449,544,48}},
    {Start,{28,556,282,57}}, {Stop,{324,556,181,57}},
    {Mute,{518,556,206,57}}, {Exit,{738,556,192,57}}
};
Action hit(int x,int y) {
    SDL_Point p{x,y};
    for(auto b:buttons) if(SDL_PointInRect(&p,&b.box)) return b.action;
    return None;
}
struct Canvas {
    SDL_Renderer* r;
    SDL_Texture* eyes;
    TTF_Font *body,*heading;
    vox::Color pixels[240][240]{};
    const char* faceStatus=nullptr;
    ReplyTexture current{};
    // Override the caption only on this desktop canvas, not in firmware.
    friend void caption(Canvas& screen,std::string_view label,int top,vox::Color color) {
        vox::caption(screen,screen.faceStatus && top==189 ? screen.faceStatus : label,top,color);
    }
    void span(int x,int y,int n,vox::Color c) { std::fill_n(&pixels[y][x],n,c); }
    void box(SDL_Rect b,SDL_Color c) {
        if(SDL_SetRenderDrawColor(r,c.r,c.g,c.b,255) || SDL_RenderFillRect(r,&b))
            throw std::runtime_error("paint");
    }
    void label(SDL_Rect b,Scroll* scroll,SDL_Texture* texture,int w,int h) {
        if(scroll) {
            scroll->limit=std::max(0,h-b.h);
            scroll->offset=scroll->startAtEnd ? scroll->limit : std::min(scroll->offset,scroll->limit);
            scroll->startAtEnd=false;
            if(scroll->limit) {
                int thumb=std::max(8,b.h*b.h/h);
                int top=scroll->offset*(b.h-thumb)/scroll->limit;
                box({b.x+b.w+5,b.y+top,4,thumb},mint);
            }
        }
        SDL_Rect src{0,scroll ? scroll->offset : 0,std::min(b.w,w),std::min(b.h,h)};
        b.w=src.w; b.h=src.h;
        if(!texture || SDL_RenderCopy(r,texture,&src,&b)) throw std::runtime_error("label");
    }
    void text(SDL_Rect b,const std::string& line,SDL_Color c=paper,bool large=false,Scroll* scroll=nullptr,
              bool mustFit=false,ReplyTexture* cache=nullptr) {
        if(line.empty()) { if(scroll) *scroll={}; return; }
        if(cache && cache->pixels) {
            label(b,scroll,cache->pixels.get(),cache->w,cache->h);
            return;
        }
        auto font=large ? heading : body;
        std::unique_ptr<SDL_Surface,decltype(&SDL_FreeSurface)> s(
            TTF_RenderUTF8_Blended_Wrapped(font,line.c_str(),c,b.w),SDL_FreeSurface);
        if(!s) throw std::runtime_error("text");
        if(mustFit && (s->h>b.h || s->w>b.w)) throw std::runtime_error("disclosure");
        ReplyTexture::Texture t(SDL_CreateTextureFromSurface(r,s.get()),SDL_DestroyTexture);
        label(b,scroll,t.get(),s->w,s->h);
        if(cache) cache->retain(std::move(t),s->w,s->h);
    }
    void button(Action a,const std::string& title,bool on=false,bool enabled=true) {
        for(auto b:buttons) if(b.action==a) {
            box(b.box,!enabled ? SDL_Color{18,25,42,255} : on ? (a==Stop ? pink : mint) : card);
            text({b.box.x+12,b.box.y+11,b.box.w-22,b.box.h-12},title,!enabled ? sub : on ? ink : paper);
        }
    }
    void paint(Session& s,bool live,bool conversation,Time now,Reading& reading) {
        const bool setup=s.stage==Stage::Setup,closed=s.stage==Stage::Closed;
        const bool de=conversation && s.de;
        auto state=closed ? vox::State::Muted : setup ? vox::State::Idle :
            s.stage==Stage::Listening ? vox::State::Listening :
            s.stage==Stage::Quiet ? vox::State::Settling :
            s.stage==Stage::Speaking ? vox::State::Speaking : vox::State::Processing;
        const char* status=de ? germanStages[int(s.stage)].status :
            closed ? "Session ended" : setup ? "Mic off" :
            s.stage==Stage::Listening ? "Listening" : s.stage==Stage::Decoding ? "Local recognition" :
            s.stage==Stage::Waiting ? "Waiting for Relay" : s.stage==Stage::Synthesis ? "Local synthesis" :
            s.stage==Stage::Speaking ? "Speaking" : "Mic off · pause";
        box({0,0,width,height},ink);
        text({28,23,340,46},conversation ? (de ? "Freies Gespräch" : "Open conversation") :
             "Virtual Vox",mint,true);
        text({386,25,548,42},live ? "Actuarius  /  ChatGPT" :
             de ? "Actuarius  /  Lokales Test-Relay" : "Actuarius  /  Offline Relay",paper,true);
        std::memset(pixels,0,sizeof pixels);
        faceStatus=de ? germanStages[int(s.stage)].face : nullptr;
        vox::face(*this,state,SDL_GetTicks());
        SDL_Rect dst{26,86,320,320};
        if(conversation && setup) dst={65,82,240,240};
        if(SDL_UpdateTexture(eyes,nullptr,pixels,sizeof pixels[0]) || SDL_RenderCopy(r,eyes,nullptr,&dst))
            throw std::runtime_error("eyes");
        text({28,422,348,42},status,s.stage==Stage::Listening ? pink : mint,true);
        std::string timer=de ? "Mikrofon aus · keine Wiederholung" : "Mic off · no replay";
        if(!closed) timer=std::to_string(s.seconds(now))+
            (de ? " s übrig · max. 5 Min.\n" : "s left · 5 min maximum\n")+(s.de ? "Deutsch" : "English");
        if(conversation && s.running())
            timer+=(de ? " · Eingaben übrig: " : " · Inputs left: ")+std::to_string(s.remainingInputs());
        text({28,setup ? 459 : 470,335,59},timer,sub);
        if(setup) {
            button(Language,de ? "DE  /  Zu Englisch" : s.de ? "DE  /  Switch to EN" : "EN  /  Switch to DE");
            text({610,115,319,35},de ? "Nur allein nutzen" : "One speaker · quiet room",mint);
            std::string disclosure=de ?
                "Vox nutzt den Standardeingang des Systems. Er kann sich von Frage zu Frage ändern. "
                "Vor dem Wechsel mit X stoppen. O/P: nur Ausgabe.\n" :
                "Vox uses the system default input. It can change between turns. "
                "Stop (X) before changing it. O/P: output only.\n";
            if(conversation) {
                disclosure+=de ?
                    "Alle Themen, kein Weckwort. Nach jeder Antwort hört Vox wieder zu. "
                    "Auch fremde Stimmen, TV und Erkennungsfehler können geteilt werden. Audio bleibt lokal. " :
                    "Any topic, no wake word. Listening resumes after replies. "
                    "Use alone: nearby voices, TV and recognition errors may be shared. Audio stays local. ";
                disclosure+=de ?
                    (live ? "Relay sendet zugelassene Transkripte und bis zu 12 frühere Dialogpaare an OpenAI. " :
                            "Transkripte und bis zu 12 frühere Dialogpaare bleiben im lokalen Test-Relay. ") :
                    (live ? "Relay sends eligible transcripts and up to 12 prior exchanges to OpenAI. " :
                            "Transcripts and up to 12 prior exchanges stay in local test Relay. ");
                disclosure+=de ?
                    "Keine Sprachfreigaben. Ende: 30 s inaktiv, 30 Beiträge, max. 5 min oder X." :
                    "No voice approvals. Ends at 30 s idle, 30 inputs or 5 min. X stops.";
                text({386,165,543,215},disclosure,paper,false,nullptr,true);
                button(Conversation,s.consent ? (de ? "✓  Gespräch erlaubt" : "✓  Conversation allowed") :
                    (de ? "N   Zuhören + Text erlauben" : "N   Allow mic + text sharing"),s.consent);
            } else {
                disclosure+=live ?
                    "Audio stays here. Relay checks final transcripts locally. Eligible text and this session’s context go to OpenAI. No tools or approvals. Listening resumes after replies. Stop ends the session." :
                    "Local mic and recognition. Final text goes to disposable offline Relay, not a provider. No tools or approvals. Listening resumes after replies. Stop ends the session.";
                text({386,170,545,149},disclosure);
                button(Consent,s.consent ? "✓  I agree to this listening and text sharing" :
                                       "C   Allow listening and text sharing",s.consent);
            }
            if(s.output().empty()) {
                button(Destination,de ? "O   Nur Text    /    Ausgabe wählen" :
                                        "O   Private · text only    /    choose output");
            } else {
                // Render the actual name separately, not a clipped button
                // label. Start at the suffix on every explicit selection.
                text(outputName,s.output(),mint,false,&reading.output);
                std::string label=de ? "O   Ausgabe wechseln · unten prüfen" :
                                       "O   Change output · check name below";
                if(reading.output.limit) label+=de ? "   /   ↑ ↓ mehr" : "   /   ↑ ↓ more";
                button(Destination,label);
            }
            button(Public,s.publicOutput ? (de ? "✓  P   Vorlesen an · Andere können Privates hören" :
                   "✓  P   Speech on · Others may hear private details") :
                   (de ? "P   Vorlesen · Andere können trotz Filter Privates hören" :
                         "P   Read aloud · Others may hear secrets despite filters"),
                   s.publicOutput,!s.output().empty());
        } else {
            box(transcriptCard,card);
            text(transcriptText,s.heard.empty() ? "—" : s.heard,paper,false,&reading.transcript);
            const bool previous=s.unconfirmedFollowup || (s.withheld && !s.heard.empty());
            const bool german=s.withheld || s.unconfirmedFollowup ? s.de : de;
            std::string question=previous ? (german ? "VORHER · DU" : "PREVIOUS · YOU") :
                (de || (german && reading.transcript.limit) ? "DU" : "YOU");
            if(reading.transcript.limit)
                question+=german ? "   /   Umschalt + Pfeile · Mausrad hier" : "   /   Shift + Up/Down · wheel here";
            else if(!previous) question+=de ? "   /   lokal erkannt" : "   /   local transcript";
            text({398,101,520,26},question,mint);
            box({381,208,553,246},card);
            if(conversation && s.ignored && s.remainingInputs()) {
                reading.reply={};
                // Local guidance only. Never put this in the reply or speech queue.
                text({398,220,520,27},de ? "VOX   /   Hinweis" : "VOX   /   Tip",mint);
                text({398,255,520,183},de ?
                     "Keine Antwort · vom lokalen Relay ignoriert\n\n"
                     "Falls du etwas fragen wolltest, nenne das Thema und stelle die ganze Frage noch einmal." :
                     "No reply · ignored by local Relay\n\n"
                     "If you meant to ask something, name the subject and repeat the full question.",
                     paper,false,nullptr,true);
            } else {
                // Only an ignored submission can rearm without an answer.
                // Its old result is not a decision on the unconfirmed input.
                const bool priorIgnore=s.unconfirmedFollowup && s.reply.empty();
                if(s.ignored || priorIgnore)
                    text(replyText,german ? "Keine Antwort · vom lokalen Relay ignoriert" :
                         "No reply · ignored by local Relay",paper,false,&reading.reply);
                else if(s.reply.empty()) text(replyText,"—",paper,false,&reading.reply);
                else text(replyText,s.reply,paper,false,&reading.reply,false,&current);
                std::string answer=priorIgnore ? (german ? "VORHER · RELAY" : "PREVIOUS · RELAY") :
                    previous && !s.reply.empty() ?
                    (german ? "VORHER · ACTUARIUS" : "PREVIOUS · ACTUARIUS") : "ACTUARIUS";
                if(reading.reply.limit)
                    answer+=german ? "   /   Pfeile · Mausrad hier" : "   /   Up/Down · wheel here";
                text({398,220,520,27},answer,mint);
            }
            text({388,465,541,40},closed ? (de ? "Ausgabe aus" : "Output off") : s.publicOutput ?
                 (de ? "Stimme  /  " : "Speech  /  ")+s.output() :
                 (de ? "Nur Text  /  keine Wiedergabe" : "Text only  /  no playback"),sub);
        }
        if(setup) {
            if(s.output().empty()) {
                const char* hint=s.outputUnavailable ?
                    (de ? "Keine eindeutige Ausgabe verfügbar. Nur Text. Mit O neu wählen." :
                          "No unique output available. Text only. Press O to choose again.") :
                    (de ? "Mikrofon aus. Nur Text. Vor dem Start die Freigaben prüfen." :
                          "Mic off. Text only. Review permissions before starting.");
                text({28,514,910,37},hint,s.outputUnavailable ? pink : sub);
            }
        } else if(closed && s.safetyDetail) {
            text({28,504,910,25},s.notice,pink);
            text({28,529,910,25},s.safetyDetail,paper);
        } else text({28,514,910,37},s.notice,closed || s.withheld ? pink : sub);
        button(Start,setup ? (de ? "Enter   Gespräch starten" : "Enter   Begin session") :
               (de ? (closed ? "Zum Start neu öffnen" : "Gespräch läuft") : "One session"),
               setup && s.consent,setup && s.consent);
        button(Stop,de ? "X   Stopp" : "X   Stop",s.running(),!closed);
        button(Mute,de ? "M   Stumm & Ende" : "M   Mute & end",false,!closed);
        button(Exit,de ? "Esc   Schließen" : "Esc   Close");
    }
};

int run(const char* model,const char* font,bool live,bool conversation,Time ready) {
    Channel pipe;
    if(!pipe.connect()) return 2;
    std::unique_ptr<LocalVoice> voice;
    try { voice=std::make_unique<LocalVoice>(model); }
    catch(...) { return 13; }
    if(Clock::now()>=ready+30s) return 14;
    Session s(*voice,pipe,ready,conversation);
    std::unique_ptr<SDL_Window,decltype(&SDL_DestroyWindow)> win(
        SDL_CreateWindow("Virtual Vox",SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,width,height,0),
        SDL_DestroyWindow);
    if(!win) return 12;
    std::unique_ptr<SDL_Renderer,decltype(&SDL_DestroyRenderer)> renderer(
        SDL_CreateRenderer(win.get(),-1,SDL_RENDERER_SOFTWARE),SDL_DestroyRenderer);
    if(!renderer) return 12;
    std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> eyes(
        SDL_CreateTexture(renderer.get(),SDL_PIXELFORMAT_RGB565,SDL_TEXTUREACCESS_STREAMING,240,240),SDL_DestroyTexture);
    std::unique_ptr<TTF_Font,decltype(&TTF_CloseFont)> body(TTF_OpenFont(font,18),TTF_CloseFont),
        heading(TTF_OpenFont(font,28),TTF_CloseFont);
    if(!body || !heading) return 11;
    if(!eyes) return 12;
    Canvas ui{renderer.get(),eyes.get(),body.get(),heading.get()};
    auto front=[&] {
        auto flags=SDL_GetWindowFlags(win.get());
        return SDL_GetKeyboardFocus()==win.get() && (flags&SDL_WINDOW_SHOWN) &&
               !(flags&(SDL_WINDOW_MINIMIZED|SDL_WINDOW_HIDDEN));
    };
    bool running=true;
    Time shown{};
    const Uint32 reviewBoundary=SDL_RegisterEvents(1);
    if(reviewBoundary==Uint32(-1)) return 12;
    unsigned pendingReviews=0;
    Pointer pointer;
    Reading reading;
    auto retireView=[&] {
        shown={};
        pointer.cancel();
        if(s.stage==Stage::Setup) s.consent=s.publicOutput=false;
    };
    auto windowChanged=[&] {
        if(s.running())
            s.stopSafety(s.de ? "Fenster geändert. Mikrofon aus." : "Window changed. Mic off.");
        retireView();
    };
    auto available=[&] {
        if(!completeCanvas(win.get(),renderer.get())) {
            // Retire once on loss. Don't cancel a new Stop/Mute/Exit
            // press on every frame while the client remains too small.
            if(s.running() || shown!=Time{} || s.consent || s.publicOutput) windowChanged();
            return false;
        }
        if(front()) return true;
        if(shown!=Time{} || s.consent || s.publicOutput) retireView();
        return false;
    };
    auto fresh=[&] {
        return available() && freshFrame(shown,Clock::now());
    };
    auto reviewing=[&] {
        // A queued shrink and restore can leave the current dimensions
        // looking valid before we have retired the previous frame.
        return s.stage==Stage::Setup && !pendingReviews && !SDL_HasEvent(SDL_WINDOWEVENT) && fresh();
    };
    auto dispatch=[&](Action action) {
        if(action==Exit) { running=false; return; }
        if(action==Mute || action==Stop) { s.stopLocal(); return; }
        if(!reviewing()) return;
        const auto presented=shown;
        shown={};
        if(action==(conversation ? Conversation : Consent)) s.consent=!s.consent;
        if(action==Language) {
            s.de=!s.de;
            if(conversation) s.consent=false;
        }
        if(action==Destination) {
            s.choose();
            reading.output={};
            reading.output.startAtEnd=true;
        }
        if(action==Public && !s.output().empty()) s.publicOutput=!s.publicOutput;
        if(action==Start) s.begin(presented);
    };
    while(running) {
        if(s.running() && !fresh())
            s.stopSafety(s.de ? "Fokus verloren oder Anzeige verzögert. Mikrofon aus." :
                                "Focus lost or display stalled. Mic off.");
        SDL_Event e;
        while(running && SDL_PollEvent(&e)) {
            ui.current.event(e.type);
            if(e.type==reviewBoundary) {
                if(pendingReviews) --pendingReviews;
                continue;
            }
            if(e.type==SDL_QUIT || (e.type==SDL_WINDOWEVENT && e.window.event==SDL_WINDOWEVENT_CLOSE))
                { running=false; break; }
            if(e.type==SDL_WINDOWEVENT && (e.window.event==SDL_WINDOWEVENT_FOCUS_LOST ||
               e.window.event==SDL_WINDOWEVENT_MINIMIZED || e.window.event==SDL_WINDOWEVENT_HIDDEN ||
               e.window.event==SDL_WINDOWEVENT_MOVED || e.window.event==SDL_WINDOWEVENT_SIZE_CHANGED ||
               e.window.event==SDL_WINDOWEVENT_RESIZED)) {
                if(s.running() && e.window.event==SDL_WINDOWEVENT_FOCUS_LOST)
                    s.stopSafety(s.de ? "Fokus verloren. Mikrofon aus." : "Focus lost. Mic off.");
                windowChanged();
            }
            if(e.type==SDL_AUDIODEVICEREMOVED) s.deviceLost(e.adevice);
            if(e.type==SDL_MOUSEWHEEL) reading.wheel(e.wheel,s.stage==Stage::Setup);
            if(e.type==SDL_KEYDOWN || e.type==SDL_KEYUP) pointer.key(e.key);
            if((e.type==SDL_MOUSEBUTTONDOWN || e.type==SDL_MOUSEBUTTONUP) && e.button.button==SDL_BUTTON_LEFT) {
                auto a=hit(e.button.x,e.button.y);
                const bool down=e.type==SDL_MOUSEBUTTONDOWN;
                if(down && !Pointer::safety(a) && !reviewing()) a=None;
                if(pointer.edge(a,down,SDL_GetModState())) dispatch(a);
            }
            if(e.type!=SDL_KEYDOWN || e.key.repeat) continue;
            auto k=e.key.keysym.sym;
            if(k==SDLK_ESCAPE) dispatch(Exit);
            if(k==SDLK_x || k==SDLK_m) dispatch(Stop);
            if(e.key.keysym.mod&Pointer::mask) continue;
            if(k==SDLK_UP || k==SDLK_DOWN) {
                if(s.stage==Stage::Setup) reading.review(k==SDLK_DOWN);
                else reading.step(e.key.keysym.mod&KMOD_SHIFT,k==SDLK_DOWN);
            }
            if(k==SDLK_c) dispatch(Consent);
            if(k==SDLK_n) dispatch(Conversation);
            if(k==SDLK_o) dispatch(Destination);
            if(k==SDLK_p) dispatch(Public);
            if(k==SDLK_TAB) dispatch(Language);
            if(k==SDLK_RETURN || k==SDLK_KP_ENTER) dispatch(Start);
        }
        if(!running) break;
        const bool beforePaint=available();
        auto stage=s.stage;
        // State only; never put the reply, transcript or device name into a title.
        static constexpr const char* names[]={"Setup","Listening","Decoding","Waiting",
            "Synthesis","Speaking","Quiet","Closed"};
#ifdef VOX_TALK_CHECK
        std::string title=std::string("Vox check | ")+names[int(stage)];
        if(s.consent) title+=" | Consent";
        if(s.publicOutput) title+=" | Public";
        if(s.ignored) title+=" | Ignored";
        if(!s.reply.empty() && !s.publicOutput) title+=" | Text";
        if(s.reply.find("Previous: ")!=std::string::npos) title+=" | Context";
#else
        std::string title=std::string("Virtual Vox | ")+
            (conversation && s.de ? germanStages[int(stage)].status : names[int(stage)]);
#endif
        if(title!=SDL_GetWindowTitle(win.get())) SDL_SetWindowTitle(win.get(),title.c_str());
        auto paint=Clock::now();
        if(paint==Time::max()) s.stopSafety(s.de ? "Zeit nicht verfügbar. Mikrofon aus." :
                                                   "Clock unavailable. Mic off.");
        ui.paint(s,live,conversation,paint,reading);
        const bool beforeSubmit=available();
        SDL_RenderPresent(renderer.get());
        SDL_PumpEvents();
        const bool foreground=available() && beforePaint && beforeSubmit;
        auto now=Clock::now();
        if(now==Time::max()) s.stopSafety(s.de ? "Zeit nicht verfügbar. Mikrofon aus." :
                                                 "Clock unavailable. Mic off.");
        else if(s.running() && (!foreground || !freshFrame(paint,now) ||
                                (shown!=Time{} && !freshFrame(shown,now))))
            s.stopSafety(s.de ? "Anzeige nicht aktuell. Mikrofon aus." : "Display not current. Mic off.");
        if(s.stage==Stage::Setup && foreground && shown==Time{}) {
            // A key or button press queued during a changed setup frame
            // must not approve it on the next poll. Leave safety events
            // in order. This marks SDL submission, not physical scanout.
            SDL_Event boundary{};
            boundary.type=reviewBoundary;
            if(SDL_PushEvent(&boundary)!=1) return 12;
            ++pendingReviews;
        }
        shown=foreground && now!=Time::max() ? now : Time{};
        // A focus or Stop event queued during rendering wins over the
        // next microphone open, transcript submission or output write.
        const bool pending=SDL_HasEvent(SDL_QUIT) || SDL_HasEvent(SDL_WINDOWEVENT) ||
           SDL_HasEvent(SDL_AUDIODEVICEREMOVED) || SDL_HasEvent(SDL_KEYDOWN) ||
           SDL_HasEvent(SDL_MOUSEBUTTONDOWN) || SDL_HasEvent(SDL_MOUSEBUTTONUP);
        s.advance(now,stage,pending);
        ui.current.afterAdvance(s.reply);
        // A successful submission replaces both cards, even for repeated text.
        if(stage==Stage::Decoding && s.stage==Stage::Waiting) reading={};
        SDL_WaitEventTimeout(nullptr,s.running() ? 12 : 32);
    }
    s.stop("Closed");
    return 0;
}
}

int main(int argc,char** argv) try {
    // Version check before any session authorization. Neither path starts
    // SDL video/audio, runs a decode or opens a conversation channel.
    if(argc==2 && std::string_view(argv[1])=="--supports-conversation") {
        if(Clock::now()==Time::max()) return 14;
#ifdef VOX_TALK_CHECK
        std::puts("vox-talk-check conversation 2 boot1");
#else
        std::puts("vox-talk conversation 2 boot1");
#endif
        return 0;
    }
#ifndef VOX_TALK_CHECK
    if(argc==4 && std::string_view(argv[1])=="--check-conversation") {
        if(TTF_Init()) return 11;
        auto font=TTF_OpenFont(argv[3],18);
        if(!font) { TTF_Quit(); return 11; }
        TTF_CloseFont(font);
        TTF_Quit();
        try { LocalVoice local(argv[2]); }
        catch(...) { return 13; }
        return 0;
    }
#endif
    if(argc!=5) return 2;
    std::string_view mode=argv[1];
    bool conversation=mode=="--conversation-offline" || mode=="--conversation-chatgpt";
    bool live=mode=="--chatgpt" || mode=="--conversation-chatgpt";
    if(!live && !conversation && mode!="--offline") return 2;
    Time ready;
    if(!readiness(argv[4],ready)) return 14;
#ifdef VOX_TALK_CHECK
    if(live || conversation) return 2;
    SDL_setenv("SDL_AUDIODRIVER","dummy",1);
#endif
    SDL_SetMainReady();
    SDL_SetHint(SDL_HINT_FRAMEBUFFER_ACCELERATION,"0");
    if(SDL_Init(SDL_INIT_VIDEO)) return 10;
    if(TTF_Init()) return 11;
    int code=run(argv[2],argv[3],live,conversation,ready);
    TTF_Quit();
    SDL_Quit();
    return code;
} catch(...) {
    std::fputs("Virtual Vox: check local multilingual model, font, voices and graphical session.\n",stderr);
    return 1;
}
