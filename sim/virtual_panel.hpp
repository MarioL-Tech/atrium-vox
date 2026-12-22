#pragma once
#include <SDL.h>
#include "virtual.hpp"
#include "../firmware/display/face.hpp"
#include <cctype>

namespace vox::sim {
struct Panel {
    using Out=VirtualVox::Out;
    SDL_Renderer* renderer;
    SDL_Texture* texture;
    Color pixels[240][240]{};
    std::string lastTitle{};
    static constexpr unsigned mint=0x5de4d1,white=0xe6edf9,dim=0x9cadc6,pink=0xff87a2;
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
            if(pair=="ä" || pair=="ü") {
                c=pair=="ä" ? 'A' : 'U';
                ++i;
                box(x+scale,y-2*scale,scale,scale,color);
                box(x+3*scale,y-2*scale,scale,scale,color);
            }
            const auto* glyph=c=='&' ? amp : c=='<' ? left : c=='>' ? right :
                c=='?' ? question : c=='J' ? j : c=='Q' ? q :
                c>='A' && c<='Z' ? letters[c-'A'] : c>='0' && c<=':' ? digits[c-'0'] : nullptr;
            if(c=='.') box(x,y+6*scale,scale,scale,color);
            if(glyph) for(int col=0;col<5;++col) for(int row=0;row<7;++row)
                if(glyph[col]&(1<<row)) box(x+col*scale,y+row*scale,scale,scale,color);
        }
    }
    void answer(std::string_view s) {
        // 31 glyphs at 12 pixels per cell. Never split a UTF-8 character.
        for(int row=0;row<3 && !s.empty();++row) {
            size_t end=0,space=0,last=0;
            for(int col=0;col<31 && end<s.size();++col) {
                if(s[end]==' ') space=end;
                if(col==28) last=end;
                do { ++end; } while(end<s.size() && (s[end]&0xc0)==0x80);
            }
            if(end<s.size() && row==2) {
                label(454,254+22*row,std::string(s.substr(0,last))+"...");
                return;
            }
            if(end<s.size() && s[end]!=' ' && space) end=space;
            label(454,254+22*row,s.substr(0,end));
            s.remove_prefix(end);
            while(!s.empty() && s.front()==' ') s.remove_prefix(1);
        }
    }
    bool draw(SDL_Window* window,VirtualVox& app,const FixturePeer& peer,uint32_t now) {
        auto epoch=app.epoch();
        auto& routes=app.audio();
        auto state=app.view().state();
        const char* status=state==State::Muted ? "Muted" : epoch ? "Listening" :
            state==State::Settling ? "Wait" : app.remotePlaying() ? "Headphones" :
            state==State::Speaking ? "Speaking" : app.active() ? "Processing" :
            app.stopped() ? "Stopped" : app.text() ? "Complete" : "Ready";
        auto text=app.text();
        bool recovering=text && text->state()==RelayTurn::Phase::Waiting;
        bool draft=text && !text->provisional().empty();
        std::string title=std::string("Virtual Vox | ")+status+" | "+
            (recovering ? "Recovering" : draft ? "Draft" : app.waiting() ? "Pending" : text ? "Final" : "Offline");
        if(title!=lastTitle) {
            SDL_SetWindowTitle(window,title.c_str());
            lastTitle=title;
        }
        box(0,0,880,560,0x0a0e1f);
        label(32,28,"VIRTUAL VOX",mint,3);
        label(434,32,"OFFLINE   SYNTHETIC   NO MIC",dim);
        render(*this,app.view(),now,app.sink().peak);
        SDL_Rect face{25,74,370,370};
        if(SDL_UpdateTexture(texture,nullptr,pixels,sizeof pixels[0]) ||
           SDL_RenderCopy(renderer,texture,nullptr,&face)) return false;
        box(434,82,414,106,0x151f36);
        label(454,104,peer.script.language==std::string_view("de") ? "INPUT   DE" : "INPUT   EN",mint);
        label(454,144,peer.script.question);
        box(434,202,414,112,0x151f36);
        label(454,224,!text ? "ACTUARIUS   MOCK" : recovering ? "ACTUARIUS   RECOVERING" :
              draft ? "ACTUARIUS   DRAFT" : app.waiting() ? "ACTUARIUS   PENDING" :
              "ACTUARIUS   FINAL",app.waiting() ? pink : mint);
        answer(draft ? text->provisional() : !text || app.waiting() ? "..." : text->reply());
        label(434,345,"DUMMY OUTPUT",dim);
        auto target=routes.producing ? routes.current : routes.resolve();
        label(434,375,AudioRoutes::names[unsigned(target)],white,3);
        if(routes.privacy) label(726,378,"PRIVATE",pink);
        if(routes.needsSelection()) label(434,412,routes.online[unsigned(routes.selected())] ?
            "SELECT SPEAKER" : "HEADPHONES OFFLINE",pink);
        else if(routes.oneShot()) label(434,412,"ONE REPLY",mint);
        else {
            auto peak=app.sink(app.remotePlaying()).peak;
            box(434,416,414,6,0x273753);
            if(peak) box(434,416,std::min(414,peak/32+1),6,mint);
        }
        label(210-int(std::strlen(status))*9,450,status,epoch ? pink : mint,3);
        box(30,490,818,1,0x273753);
        label(32,506,"ENTER  ONE TURN    TAB  DE OR EN    X  STOP    M  MUTE    R  RECONNECT",white);
        label(32,534,"1 VOX   2 PHONES   3 TEXT   SHIFT ONCE   9 LOSS   P PRIVATE   ESC EXIT",dim);
        return true;
    }
};
}
