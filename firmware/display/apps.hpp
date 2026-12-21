#pragma once
#include "primitives.hpp"

namespace vox {
// Optional idle views. No I/O, external assets or per-frame allocation.
template<class Canvas, class Oval>
void app(Canvas& screen, Oval oval, const Daily& daily, uint32_t ms) {
    const float t=(ms%60000)*.001f;
    const Color eye=daily.theme==1 ? violet : daily.theme==2 ? rgb(255,192,103) : aqua;
    auto stars=[&] {
        for (int i=0;i<55;++i) {
            float angle=i*2.4f+t*.035f;
            int r=32+(i*19)%72;
            int x=120+int(r*std::cos(angle)),y=120+int(r*std::sin(angle));
            if (y>42 && y<178) oval(x,y,1,1,scale(white,60+int(35*std::sin(t+i))));
        }
    };
    switch (daily.view) {
    case View::Planetarium: {
        stars();
        // Stylized rotating world and a separate phase disk with east-facing light.
        oval(103,117,52,52,blue);
        for (int y=-49;y<=49;++y) {
            int dx=int(std::sqrt(float(2500-y*y)));
            screen.span(103-dx,117+y,dx*2+1,rgb(29,82,160));
            for (int i=0;i<3;++i) {
                float a=t*.38f+i*2.1f+.45f*std::sin(.15f*y+i);
                int w=int(dx*(.25f+.14f*std::cos(.2f*y+i)));
                if (std::cos(a)<=0 || std::abs(y-15*(i-1))>25) continue;
                int x=int(dx*std::sin(a));
                int left=std::max(-dx,x-w),right=std::min(dx,x+w);
                screen.span(103+left,117+y,right-left+1,eye);
            }
        }
        oval(173,70,21,21,rgb(42,53,79));
        float cosPhase=std::cos(daily.lunarCycle*6.283185f);
        for (int y=-20;y<=20;++y) {
            int x=int(std::sqrt(float(400-y*y)));
            int edge=int(cosPhase*x);
            if (edge<x) screen.span(173+(daily.lunarCycle<.5f ? edge : -x),70+y,x-edge,white);
        }
        caption(screen,"PLANETARIUM",188,blue);
        break;
    }
    case View::Monitor: {
        caption(screen,"SERVER DEMO",50,blue);
        const char* labels[]={"CPU","RAM","DISK"};
        for (int i=0;i<3;++i) {
            int y=79+i*35;
            caption(screen,labels[i],y,white);
            int used=i==2 ? 72 : 54+int(32*std::sin(t*.7f+2*i));
            for (int j=0;j<7;++j) {
                screen.span(50,y+18+j,140,rgb(35,49,78));
                screen.span(50,y+18+j,used*14/10,used>80 ? rose : eye);
            }
        }
        caption(screen,"SIMULATED",195,violet);
        break;
    }
    case View::Visualizer:
        for (int i=0;i<17;++i) {
            int h=6+int((53-std::abs(i-8)*4)*std::abs(std::sin(i*.67f+5*t)));
            for (int y=-h;y<=h;++y) screen.span(117+11*(i-8),113+y,7,i<7 ? violet : eye);
        }
        caption(screen,"DEMO BEATS",189,eye);
        break;
    case View::Dreams:
        stars();
        for (int i=0;i<5;++i) {
            float p=std::fmod(t*.25f+i*.2f,1.f);
            int x=126+int(36*std::sin(p*3)),y=118-int(77*p),r=3+int(10*p);
            oval(x,y,r,r,blue);
            oval(x,y,r-2,r-2,ink);
        }
        for (int s : {-1,1}) oval(120+36*s,135+int(3*std::sin(t*2)),19,4,eye);
        caption(screen,"DREAMING",189,blue);
        break;
    case View::Art:
        for (int i=0;i<64;++i) if ((daily.pixelArt>>(63-i))&1) {
            int y=54+15*(i/8)+int(5*std::sin(t*3));
            for (int j=0;j<13;++j) screen.span(61+15*(i%8),y+j,13,j%3 ? eye : scale(eye,65));
        }
        caption(screen,"PIXELS",189,eye);
        break;
    default: break;
    }
}
}
