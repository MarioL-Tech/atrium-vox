#pragma once
#include "primitives.hpp"
#include <cstdio>

namespace vox {
// Render only while the local pairing controller permits it. The caller
// owns the short-lived proof; never persist it in preferences or history.
template<class Canvas>
void pairingScreen(Canvas& screen,std::string_view address,std::string_view code,
                   unsigned seconds,bool demo) {
    for(int y=0;y<240;++y) screen.span(0,y,240,0);
    if(!seconds || seconds>120 || address.empty() || address.size()>15 || code.size()!=10) return;
    for(char c:code) if(!((c>='0' && c<='9') || (c>='A' && c<='F'))) return;
    for(char c:address) if(c!='.' && (c<'0' || c>'9')) return;
    auto disc=[&](int radius,Color color){
        for(int y=-radius;y<=radius;++y) {
            int dx=int(std::sqrt(float(radius*radius-y*y)));
            screen.span(120-dx,120+y,2*dx+1,color);
        }
    };
    disc(118,scale(aqua,32));
    disc(115,ink);
    for(int side:{-1,1}) for(int y=-9;y<=9;++y) {
        int dx=int(4*std::sqrt(1.f-y*y/81.f));
        screen.span(120+side*13-dx,32+y,2*dx+1,aqua);
    }
    caption(screen,demo ? "PAIR DEMO" : "PAIR DEVICE",53,white);
    caption(screen,address,78,blue);
    for(int i=0;i<10;++i) {
        char c=code[i];
        const auto glyph=c<='9' ? digits[c-'0'] : letters[c-'A'];
        int left=27+i*18+(i>=5 ? 9 : 0);
        for(int x=0;x<5;++x) for(int y=0;y<7;++y)
            if(glyph[x]&(1<<y)) for(int j=0;j<3;++j)
                screen.span(left+x*3,111+y*3+j,3,aqua);
    }
    caption(screen,"ONE TIME CODE",147,white);
    screen.span(54,176,132,scale(aqua,24));
    screen.span(54,177,132,scale(aqua,24));
    for(int i=0;i<2;++i) screen.span(54,176+i,int((seconds*132+119)/120),mint);
    char timer[8];
    std::snprintf(timer,sizeof timer,"%u:%02u",seconds/60,seconds%60);
    caption(screen,timer,193,mint);
}
}
