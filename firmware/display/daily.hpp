#pragma once
#include "primitives.hpp"
#include "apps.hpp"
namespace vox {
template<class Canvas, class Oval>
void utility(Canvas& screen, Oval oval, const Daily& daily, uint32_t ms, bool offline) {
    constexpr Color gold = rgb(255,192,103);
    unsigned s = daily.seconds;
    const char* label = "CLOCK";
    if (daily.ringing) {
        int lift = int(6*std::sin((ms%1000)*.019f));
        oval(120,95+lift,30,31,gold);
        oval(120,95+lift,25,26,ink);
        oval(120,119+lift,35,5,gold);
        oval(120,132+lift,6,6,gold);
        for (int side : {-1,1}) oval(120+side*44,90+lift,3,13,gold);
        label = "ALARM";
    } else if (daily.view>=View::Planetarium) {
        app(screen,oval,daily,ms);
        if (offline) caption(screen,"OFFLINE",20,rose);
        return;
    } else if (daily.view==View::Nightstand) {
        oval(120,120,119,119,0);
        char time[] = {char('0'+s/36000),char('0'+s/3600%10),':',
                       char('0'+s/60%60/10),char('0'+s/60%10),0};
        caption(screen,time,113,rgb(72,49,31));
        return;
    } else if (daily.view==View::Breathe) {
        bool inhale = daily.breathing<4000;
        float phase = inhale ? daily.breathing/4000.f : (10000-daily.breathing)/6000.f;
        int r = int(40-24*std::cos(3.141593f*phase));
        oval(120,108,r,r,aqua);
        oval(120,108,r-4,r-4,ink);
        label = inhale ? "INHALE" : "EXHALE";
    } else if (daily.view==View::Analog) {
        auto dot = [&](float angle,int r,int size,Color color) {
            oval(120+int(r*std::sin(angle)),111-int(r*std::cos(angle)),size,size,color);
        };
        for (int i=0;i<60;++i) dot(i*.10471976f,72,i%5 ? 1 : 3,i%5 ? blue : white);
        for (int i=0;i<=37;++i) dot((s%43200)*.0001454441f,i,3,violet);
        for (int i=0;i<=54;++i) dot((s%3600)*.001745329f,i,2,aqua);
        dot((s%60)*.10471976f,61,3,rose);
    }
    if (daily.ringing || daily.view==View::Digital) {
        char time[] = {char('0'+s/36000),char('0'+s/3600%10),':',char('0'+s/60%60/10),
                       char('0'+s/60%10),':',char('0'+s%60/10),char('0'+s%10),0};
        caption(screen,time,daily.ringing ? 153 : 105,white);
    }
    caption(screen,label,189,daily.ringing ? gold : aqua);
    if (offline) caption(screen,"OFFLINE",19,rose);
}

template<class Canvas, class Oval>
void emotion(Canvas& screen, Oval oval, Mood mood, int side, float t, int x, int y, int w, int h, Color eye) {
    if (mood==Mood::Hearts) {
        int r = 11+int(2*std::sin(7*t));
        for (int i : {-1,1}) oval(x+i*r,y-7,r+1,r+1,eye);
        for (int j=0;j<=2*r;++j) {
            int dx = 2*r-j;
            screen.span(x-dx,y-6+j,2*dx+1,eye);
        }
    } else if (mood==Mood::Dizzy) {
        for (int j=0;j<90;++j) {
            float a = side*(4*t+j*.16f);
            oval(x+int(.25f*j*std::cos(a)),y+int(.25f*j*std::sin(a)),2,2,eye);
        }
    } else {
        if (mood==Mood::SideEye) { x += 17; h = side<0 ? 14 : 9; }
        if (mood==Mood::Shy) {
            x -= 12;
            y += 12;
            h = 18;
            oval(x+side*18,y+24,10,3,rose);
        }
        if (mood==Mood::Thinking) { x += int(12*std::cos(3*t)); y += int(12*std::sin(3*t)); }
        oval(x,y,w,h,eye);
    }
}
}
