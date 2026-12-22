#pragma once
#include <SDL.h>
#include "virtual.hpp"
#include "../tests/projected.hpp"
#include "../firmware/display/face.hpp"
#include <cctype>

namespace vox::sim {
struct Panel {
    using Quiet=VirtualVox::Quiet;
    static const char* haltReason(VirtualVox::Halt halt) {
        using Halt=VirtualVox::Halt;
        switch(halt) {
        case Halt::Focus: return "FOCUS LOST";
        case Halt::Display: return "DISPLAY STALLED";
        case Halt::Geometry: return "WINDOW CHANGED";
        case Halt::Queue: return "LOCAL QUEUE STOPPED";
        case Halt::Expired: return "GRANT EXPIRED";
        case Halt::Route: return "OUTPUT CHANGED";
        case Halt::Reconnect: return "RECONNECTED";
        case Halt::Mute: return "UNMUTED";
        case Halt::Synthesis: return "REPLY AUDIO FAILED";
        default: return "";
        }
    }
    using Out=VirtualVox::Out;
    SDL_Renderer* renderer;
    SDL_Texture* texture;
    Color pixels[240][240]{};
    std::string lastTitle{};
    static constexpr unsigned mint=0x5de4d1,white=0xe6edf9,dim=0x9cadc6,pink=0xff87a2;
    enum Control { DE, EN, Local, Phones, Text, Link, Start, Stop, Mute, Privacy, Reconnect,
                   Single, Guided, Silence, Unrelated, Thanks, Ambiguous,
                   OnceLocal, OncePhones, OnceText, Weather, Clear, Examples,
                   Advance, Cycle, Back, UndoOnce, None };
    bool examples=false,pausedInput=false;
    unsigned step=0,ending=0;
    static constexpr const char* endings[]={"Recovered","Interrupted","Cancelled","Failed"};
    static constexpr SDL_Rect buttons[]={
        {702,91,62,34},{772,91,62,34},
        {434,359,78,38},{520,359,170,38},{698,359,150,38},
        {434,439,274,34},
        {30,492,206,46},{244,492,106,46},{358,492,124,46},{490,492,176,46},{674,492,174,46},
        {30,19,108,38},{146,19,120,38},{274,19,130,38},
        {442,210,136,36},{586,210,108,36},{702,210,138,36},
        {434,320,104,33},{544,320,184,33},{734,320,114,33},
        {642,250,198,30},{700,210,140,32},{412,19,144,38},
        {434,402,414,48},{434,335,414,48},{434,490,414,48},{716,439,132,34}
    };
    Control hit(int x,int y,const VirtualVox& app) const {
        SDL_Point p{x,y};
        // Clear shares space with the Ambiguous fixture in a different mode.
        for(unsigned i=0;i<None;++i)
            if(SDL_PointInRect(&p,&buttons[i]) && enabled(Control(i),app)) return Control(i);
        return None;
    }
    Control hover=None;
    bool navigating=false;
    Control cursor=None;
    bool enabled(Control control,const VirtualVox& app) const {
        if(app.trial()) {
            if(control==Start) return !app.used() && !app.trialFailed() && app.view().state()!=State::Muted;
            return control==Mute || (control==Stop && app.active());
        }
        if(examples) return control==Advance || control==Cycle || control==Back;
        bool ready=!app.active() && !app.waiting();
        switch(control) {
        case Single: case Guided: case Silence: case DE: case EN: case Examples: return ready;
        case Advance: case Cycle: case Back: return false;
        case Unrelated: case Thanks: case Ambiguous:
            return ready && app.silenceCase()!=Quiet::Off;
        case Weather: return app.canCompare();
        case Clear: return app.canClear();
        case UndoOnce: return app.canUndoOnce();
        case Start: return ready && !app.needsSample() && app.view().state()!=State::Muted && !app.finishedGuide();
        case Stop: return app.active();
        case Link: return app.audio().selected()==Out::Headphones;
        case None: return false;
        default: return true;
        }
    }
    void navigate(const VirtualVox& app,bool forward) {
        static constexpr Control order[]={Single,Guided,Silence,Examples,DE,EN,Unrelated,Thanks,Ambiguous,
            Weather,Clear,OnceLocal,OncePhones,OnceText,Local,Phones,Text,Link,UndoOnce,Start,Stop,Mute,
            Privacy,Reconnect,Cycle,Advance,Back};
        static_assert(std::size(order)==None);
        navigating=true;
        if(cursor==None && app.active()) { cursor=Stop; return; }
        // Opening the illustration offers Next. Subsequent Up/Down
        // follow the rows: Change ending, Next, Back.
        if(cursor==None && examples && forward) { cursor=Advance; return; }
        auto index=std::find(std::begin(order),std::end(order),cursor)-std::begin(order);
        if(index==None && forward) index=None-1;
        for(unsigned n=0;n<None;++n) {
            index=forward ? (index+1)%None : (index+None-1)%None;
            if(enabled(order[index],app)) { cursor=order[index]; return; }
        }
        cursor=None;
    }
    void span(int x,int y,int width,Color color) {
        std::fill_n(&pixels[y][x],width,color);
    }
    void box(int x,int y,int w,int h,unsigned color) {
        SDL_SetRenderDrawColor(renderer,color>>16,(color>>8)&255,color&255,255);
        SDL_Rect rect{x,y,w,h};
        SDL_RenderFillRect(renderer,&rect);
    }
    // Built-in examples only. The bitmap renderer never interprets markup.
    void label(int x,int y,std::string_view s,unsigned color=white,int scale=2) {
        constexpr uint8_t question[]={2,1,81,9,6},j[]={32,64,64,63,0},q[]={62,65,81,33,94};
        constexpr uint8_t amp[]={54,73,85,34,80},left[]={8,20,34,65,0},right[]={0,65,34,20,8};
        for(size_t i=0;i<s.size() && x+5*scale<880;++i,x+=6*scale) {
            unsigned c=std::toupper(static_cast<unsigned char>(s[i]));
            auto pair=s.substr(i,2);
            if(pair=="·") {
                box(x+2*scale,y+3*scale,scale,scale,color);
                ++i;
                continue;
            }
            if(pair=="ä" || pair=="ü" || pair=="ö") {
                c=pair=="ä" ? 'A' : pair=="ö" ? 'O' : 'U';
                ++i;
                box(x+scale,y-2*scale,scale,scale,color);
                box(x+3*scale,y-2*scale,scale,scale,color);
            }
            const auto* glyph=c=='&' ? amp : c=='<' ? left : c=='>' ? right :
                c=='?' ? question : c=='J' ? j : c=='Q' ? q :
                c>='A' && c<='Z' ? letters[c-'A'] : c>='0' && c<=':' ? digits[c-'0'] : nullptr;
            if(c=='.') box(x,y+6*scale,scale,scale,color);
            if(c==',') {
                box(x+scale,y+6*scale,scale,scale,color);
                box(x,y+7*scale,scale,scale,color);
            }
            if(glyph) for(int col=0;col<5;++col) for(int row=0;row<7;++row)
                if(glyph[col]&(1<<row)) box(x+col*scale,y+row*scale,scale,scale,color);
        }
    }
    void answer(std::string_view s,int rows=3) {
        // 31 glyphs at 12 pixels per cell. Never split a UTF-8 character.
        for(int row=0;row<rows && !s.empty();++row) {
            size_t end=0,space=0,last=0;
            for(int col=0;col<31 && end<s.size();++col) {
                if(s[end]==' ') space=end;
                if(col==28) last=end;
                do { ++end; } while(end<s.size() && (s[end]&0xc0)==0x80);
            }
            if(end<s.size() && row==rows-1) {
                label(454,254+22*row,std::string(s.substr(0,last))+"...");
                return;
            }
            if(end<s.size() && s[end]!=' ' && space) end=space;
            label(454,254+22*row,s.substr(0,end));
            s.remove_prefix(end);
            while(!s.empty() && s.front()==' ') s.remove_prefix(1);
        }
    }
    void button(Control id,std::string_view name,bool selected=false,bool enabled=true,unsigned accent=mint) {
        auto b=buttons[id];
        unsigned bg=selected ? accent : 0x20324c;
        if(enabled && hover==id) bg=selected ? white : 0x365374;
        if(navigating && cursor==id && enabled) {
            // Separate the outline from even a white selected hover fill.
            box(b.x-4,b.y-4,b.w+8,b.h+8,white);
            box(b.x-2,b.y-2,b.w+4,b.h+4,0x091525);
        }
        box(b.x,b.y,b.w,b.h,enabled || selected ? bg : 0x141e31);
        if(selected) box(b.x+4,b.y+b.h-5,b.w-8,3,0x091525);
        label(b.x+b.w/2-int(name.size())*6,b.y+b.h/2-7,name,selected ? 0x091525 : enabled ? white : 0x798aa5);
    }
    // A paged illustration only. No turn, route, synthesis or timed callbacks.
    void examplePage(SDL_Window* window) {
        const char* stage=step==0 ? "Draft" : step==1 ? "Recovering" : "Saved";
        std::string title=std::string("Virtual Vox | Example | ")+stage+" | "+endings[ending];
        if(pausedInput) title+=" | DISPLAY STALLED";
        if(title!=lastTitle) {
            SDL_SetWindowTitle(window,title.c_str());
            lastTitle=title;
        }
        box(0,0,880,560,0x0a0e1f);
        label(30,34,"RECOVERY EXAMPLES",mint,3);
        label(434,36,"SIMULATION   NO MIC OR SPEAKERS",dim);
        label(30,72,"FIXED GERMAN TEXT",dim);
        label(30,108,"1   PROVISIONAL DRAFT",step==0 ? mint : dim);
        label(30,154,"2   CONNECTION LOST",step==1 ? mint : dim);
        label(30,200,"3   SAVED RESULT",step==2 ? mint : dim);
        label(30,292,"NO NEW REQUEST OR AUDIO");
        label(30,326,"ILLUSTRATION ONLY");
        if(pausedInput) {
            label(30,370,"DISPLAY STALLED",pink);
            label(30,398,"CHOOSE A CONTROL AGAIN",white);
        }
        label(30,450,"ARROWS MOVE   ENTER SELECTS",dim);
        label(30,492,"B RETURNS TO YOUR DEMO",dim);
        box(434,82,414,106,0x151f36);
        label(454,106,step==0 ? "DRAFT MAY CHANGE" :
              step==1 ? "DRAFT REMOVED" : "SAME REQUEST   NO REPLAY",mint);
        label(454,144,step==0 ? "NOT SAVED YET" :
              step==1 ? "READ ORIGINAL REQUEST" : ending ? "NO REPLY TEXT" : "FINAL TEXT RECOVERED");
        box(434,202,414,112,0x151f36);
        label(454,222,stage,step==2 ? mint : pink);
        answer(step==0 ? synthetic::Projection::draftLine : step==1 ? "..." :
               ending ? endings[ending] : synthetic::Projection::finalLine);
        button(Cycle,std::string("CHANGE ENDING: ")+endings[ending]);
        button(Advance,step==0 ? "NEXT: LOSE CONNECTION" : step==1 ? "NEXT: READ RESULT" : "SHOW DRAFT AGAIN",true);
        button(Back,"B BACK TO DEMO");
    }
    bool draw(SDL_Window* window,VirtualVox& app,const FixturePeer& peer,uint32_t now) {
        if(!enabled(cursor,app)) cursor=None;
        if(examples) { examplePage(window); return true; }
        auto epoch=app.epoch();
        auto& routes=app.audio();
        auto state=app.view().state();
        auto text=app.text();
        const char* outcome=nullptr;
        if(text && text->state()==RelayTurn::Phase::Complete && text->reply().empty()) {
            const auto& terminal=text->finalSnapshot().at("state");
            outcome=terminal=="cancelled" ? "Cancelled" : terminal=="interrupted" ? "Interrupted" : "Failed";
        }
        bool missing=app.needsSample();
        const char* status=app.trialFailed() ? "Unavailable" :
            state==State::Muted ? "Muted" : app.trial() && !app.used() ? "Ready" :
            missing ? "Unavailable" : epoch ? "Listening" :
            state==State::Settling ? "Wait" : app.remotePlaying() ? "Headphones" :
            state==State::Speaking ? "Speaking" : app.active() ? "Processing" :
            outcome ? outcome : app.stopped() ? "Stopped" : app.stayedSilent() ? "Silent" :
            text ? "Complete" : "Ready";
        bool recovering=text && text->state()==RelayTurn::Phase::Waiting;
        bool pendingOnly=!app.active() && app.waiting();
        bool draft=text && !text->provisional().empty();
        const char* receipt=nullptr;
        if(text && !outcome && !app.waiting() && !app.active()) {
            receipt=app.replyBlocks() ? "MOCK VOX" :
                    app.replyBlocks(true) ? "MOCK HEADSET" : "NO AUDIO";
        }
        std::string title=std::string("Virtual Vox | ")+status+" | "+
            (recovering ? "Recovering" : draft ? "Draft" : app.waiting() ? "Pending" : text ? "Final" : "Offline");
        const char* detail=std::string_view(status)=="Stopped" ? haltReason(app.halt()) : "";
        if(*detail) title+=std::string(" | ")+detail;
        if(receipt) title+=std::string(" | ")+receipt;
        if(missing) title+=" | SAMPLE FAILED";
        if(pausedInput) title+=" | DISPLAY STALLED";
        if(title!=lastTitle) {
            SDL_SetWindowTitle(window,title.c_str());
            lastTitle=title;
        }
        box(0,0,880,560,0x0a0e1f);
        bool ready=!app.active() && !app.waiting();
        auto quiet=app.silenceCase();
        bool demo=quiet!=Quiet::Off;
        if(app.trial()) {
            label(30,26,"OFFLINE RELAY",mint,3);
            label(434,32,"ONE TURN   NO MIC OR SPEAKERS",dim);
        } else {
            button(Single,"S SINGLE",!app.guided() && !demo,ready);
            button(Guided,"G GUIDED",app.guided(),ready);
            button(Silence,"Q SILENCE",demo,ready);
            button(Examples,"B RECOVERY",false,ready);
            label(568,32,"DEMO NO MIC OR SPEAKERS",dim);
        }
        render(*this,app.view(),now,app.sink().peak);
        SDL_Rect face{25,74,370,370};
        if(SDL_UpdateTexture(texture,nullptr,pixels,sizeof pixels[0]) ||
           SDL_RenderCopy(renderer,texture,nullptr,&face)) return false;
        box(434,82,414,106,0x151f36);
        bool de=peer.script.language==std::string_view("de");
        bool muted=state==State::Muted;
        if(app.trial()) {
            label(454,102,"GENERATED QUESTION   DE",mint);
            label(454,139,peer.script.question);
            label(454,164,"KNOWN TRANSCRIPT",dim);
            box(434,202,414,224,0x151f36);
            bool done=text && !app.waiting();
            label(454,222,app.trialFailed() ? "RELAY UNAVAILABLE" : done ? "SAVED REPLY" :
                  draft ? "DRAFT   MAY CHANGE" : text ? "WAITING FOR RELAY" : "ACTUARIUS   OFFLINE",
                  app.trialFailed() || draft ? pink : mint);
            answer(done ? text->reply() : draft ? text->provisional() :
                   app.trialFailed() ? "NO VERIFIED REPLY. NO RETRY." :
                   text ? "..." : app.active() ? "PREPARING SAMPLE." :
                   app.used() ? "STOPPED BEFORE SUBMISSION." : muted ? "MUTED. UNMUTE THEN START." :
                   "START SENDS ONE SAMPLE TO A TEMPORARY TEST CHAT.",6);
            label(454,396,app.trialFailed() && app.used() ? "CHAT MAY HAVE SAVED THE TURN" :
                  pendingOnly ? "STOPPED   TEXT STILL PENDING" :
                  done && app.stopped() ? "STOP KEPT THE TEXT REPLY" :
                  app.waiting() ? "STOP DOES NOT CANCEL CHAT" : "TEXT ONLY   NO REPLAY",dim);
            label(210-int(std::strlen(status))*9,450,status,epoch ? pink : mint,3);
            bool start=enabled(Start,app);
            button(Start,start ? "START ONE TURN" : pendingOnly ? "WAIT FOR TEXT" :
                   app.used() ? "ONE TURN ONLY" : "START OFF",start,start);
            button(Stop,"X STOP",app.active(),app.active(),pink);
            button(Mute,muted ? "M UNMUTE" : "M MUTE",muted,true,pink);
            label(528,508,"ESC   CLOSE TEST CHAT",dim);
            return true;
        }
        label(454,102,demo ? "SCRIPTED IGNORE" : app.weatherGuide() ?
              (app.priorAnswer().empty() ? "MOCK WEATHER 1 OF 2" : "MOCK WEATHER 2 OF 2") :
              !app.guided() ? "SAMPLE LANGUAGE" :
              app.priorAnswer().empty() ? "SCRIPT 1 OF 2" : "SCRIPT 2 OF 2",mint);
        button(DE,"DE",de,ready);
        button(EN,"EN",!de,ready);
        label(454,139,peer.script.question);
        if(demo) label(454,164,"NO SPEAKER RECOGNITION",mint);
        else if(!app.priorAnswer().empty()) label(454,164,"PRIOR: "+app.priorAnswer(),mint);
        else if(app.followReady()) {
            label(454,164,"NEXT:",mint);
            label(526,164,app.nextQuestion(),mint);
        }
        box(434,202,414,112,0x151f36);
        if(demo) {
            button(Unrelated,"UNRELATED",quiet==Quiet::Unrelated,ready);
            button(Thanks,"THANKS",quiet==Quiet::Thanks,ready);
            button(Ambiguous,"AMBIGUOUS",quiet==Quiet::Ambiguous,ready);
            label(454,258,quiet==Quiet::Unrelated ? "OFF TOPIC" : quiet==Quiet::Thanks ?
                  "NO ANSWER NEEDED" : "NO PRIOR TOPIC",dim);
            if(app.canCompare()) button(Weather,"W TRY WEATHER");
            bool retryComparison=quiet==Quiet::Ambiguous && app.stayedSilent() && !app.canCompare();
            label(454,284,missing ? "SAMPLE FAILED. START IS OFF." : muted ? "MUTED. START IS OFF." :
                  retryComparison ? "START AGAIN TO TRY WEATHER" :
                  app.stayedSilent() ? "0 SUBMITS   0 REPLIES PLAYED" :
                  app.active() ? (routes.oneShot() ? "NO REPLY. ONCE STAYS PENDING." : "RUNNING SCRIPT") :
                  app.stopped() ? "NO DECISION. START TO RETRY." :
                  "START TO TRY THIS EXAMPLE",mint);
        } else {
            if(receipt) label(454,224,std::string("FINAL: ")+receipt,mint);
            else label(454,224,!text ? "ACTUARIUS   MOCK" : recovering ? "ACTUARIUS   RECOVERING" :
                  draft ? "ACTUARIUS   DRAFT" : app.waiting() ? "ACTUARIUS   PENDING" :
                  outcome ? "ACTUARIUS   STATUS" : "ACTUARIUS   FINAL",app.waiting() || outcome ? pink : mint);
            if(outcome) answer(outcome);
            else if(!text && !app.active()) {
                if(missing) answer("SAMPLE FAILED. START IS OFF.");
                else if(muted) answer("MUTED. START IS OFF.");
                else if(routes.resolve()==Out::Text) answer("START RUNS ONE SAMPLE. THE REPLY IS TEXT ONLY.");
                else answer("START RUNS ONE SAMPLE.");
            }
            else answer(draft ? text->provisional() : !text || app.waiting() ? "..." : text->reply());
            if(app.canClear()) button(Clear,"CLEAR VIEW");
        }
        auto target=routes.producing ? routes.current : routes.resolve();
        bool once=routes.oneShot();
        button(OnceLocal,"VOX ONCE",once && target==Out::Vox);
        button(OncePhones,"HEADPHONES ONCE",once && target==Out::Headphones);
        button(OnceText,"TEXT ONCE",once && target==Out::Text);
        button(Local,"1 VOX",!once && target==Out::Vox);
        button(Phones,"2 HEADPHONES",!once && target==Out::Headphones);
        button(Text,"3 TEXT ONLY",!once && target==Out::Text);
        bool online=routes.online[unsigned(Out::Headphones)];
        if(once) {
            auto destination=[&](Out selected,Out effective,bool held) {
                if(held) return "HELD TEXT";
                if(routes.privacy && selected!=Out::Text && effective==Out::Text) return "PRIVATE TEXT";
                return AudioRoutes::names[unsigned(effective)];
            };
            std::string hint=destination(routes.selected(),target,routes.needsSelection());
            hint+=" THEN ";
            hint+=destination(routes.preference,routes.persistentOutput(),routes.persistentHeld());
            label(434,410,hint,routes.needsSelection() || routes.persistentHeld() ? pink : mint);
            // PRIVATE TEXT THEN PRIVATE TEXT uses the full hint width.
            if(app.active() && !demo && target!=Out::Text) {
                auto peak=app.sink(app.remotePlaying()).peak;
                box(778,414,70,6,0x273753);
                if(peak) box(778,414,std::min(70,peak/190+1),6,mint);
            }
        } else if(routes.needsSelection()) label(434,410,online ?
            "TEXT HELD   SELECT OUTPUT AGAIN" : "TEXT HELD   HEADPHONES OFFLINE",pink);
        else if(routes.privacy && target==Out::Text)
            label(434,410,"PRIVATE   HEADPHONES OR TEXT",pink);
        else if(missing) label(434,410,"CHOOSE A SAMPLE AGAIN",pink);
        else if(pendingOnly) label(434,410,recovering ? "READING SAVED TEXT   NO AUDIO" :
                                   "TEXT STILL PENDING   NO AUDIO",dim);
        else if(muted) label(434,410,"UNMUTE THEN START ONE TURN",pink);
        else if(app.active() && demo) label(434,410,"NO CHAT   NO REPLY AUDIO",dim);
        else if(app.active() && target==Out::Text) label(434,410,"TEXT ONLY   NO REPLY AUDIO",dim);
        else if(app.active()) {
            auto peak=app.sink(app.remotePlaying()).peak;
            box(434,414,414,6,0x273753);
            if(peak) box(434,414,std::min(414,peak/32+1),6,mint);
        } else if(receipt) label(434,410,std::string("NEXT OUTPUT: ")+AudioRoutes::names[unsigned(target)],dim);
        else label(434,410,"CHOOSE OUTPUT THEN START",dim);
        button(Link,online ? "9  DROP HEADPHONES" : "9  RESTORE HEADPHONES",
               false,routes.selected()==Out::Headphones);
        button(UndoOnce,"UNDO ONCE",false,app.canUndoOnce());
        if(*detail) {
            label(210-int(std::strlen(detail))*6,447,detail,pink);
            label(210-6*7,467,"STOPPED",dim);
        } else label(210-int(std::strlen(status))*9,450,status,epoch || missing ? pink : mint,3);
        bool start=enabled(Start,app);
        bool retryFollow=!app.active() && !text && !app.priorAnswer().empty();
        button(Start,missing ? "START OFF" : pendingOnly ? "WAIT FOR TEXT" :
               app.finishedGuide() ? "USE CLEAR VIEW" : retryFollow ? "RETRY FOLLOW UP" :
               app.followReady() ? "START FOLLOW UP" : "START ONE TURN",start,start);
        button(Stop,"X STOP",app.active(),app.active(),pink);
        button(Mute,muted ? "M UNMUTE" : "M MUTE",muted,true,pink);
        button(Privacy,routes.privacy ? "P PRIVATE ON" : "P PRIVATE OFF",routes.privacy);
        button(Reconnect,"R RECONNECT");
        auto outputControl=[](Control c) {
            return c==Local || c==Phones || c==Text || c==Privacy ||
                   c==OnceLocal || c==OncePhones || c==OnceText;
        };
        if(missing) label(30,544,"SAMPLE FAILED   SELECT SINGLE GUIDED OR SILENCE AGAIN",pink);
        else if(pausedInput) label(30,544,"DISPLAY STALLED   CHOOSE A CONTROL AGAIN",pink);
        else if(app.active() && (outputControl(hover) || (navigating && outputControl(cursor))))
            label(30,544,demo ? "CHANGING OUTPUT STOPS THIS EXAMPLE   NO CHAT IS SUBMITTED" :
                  !text ? "CHANGING OUTPUT NOW STOPS THE SAMPLE BEFORE SUBMISSION" :
                  app.waiting() ? "CHANGING OUTPUT STOPS AUDIO   SUBMITTED TEXT STILL SETTLES" :
                  "CHANGING OUTPUT STOPS AUDIO   FINAL TEXT STAYS ON SCREEN",pink);
        else label(30,544,navigating ? (cursor==None ?
              "ARROWS FIND A CONTROL   F6 LEAVES KEYBOARD NAVIGATION" :
              "ARROWS MOVE   ENTER SELECTS   F6 LEAVES KEYBOARD NAVIGATION") :
              "ARROWS BROWSE CONTROLS   ENTER STARTS WHEN READY   ESC EXITS",dim);
        return true;
    }
};
}
