#pragma once
#include "../src/vox.hpp"
#include <algorithm>
#include <cmath>

namespace vox {
using Color = uint16_t;
constexpr Color rgb(int r, int g, int b) {
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3);
}
constexpr Color violet = rgb(153,135,255), blue = rgb(146,197,255);
constexpr Color mint = rgb(124,248,236), aqua = rgb(38,233,225);
constexpr Color turquoise = rgb(20,200,246), white = rgb(238,251,255);
constexpr Color ink = rgb(10,14,31), rose = rgb(255,132,161);

// Five columns per capital, low bit on top. Local labels only.
inline constexpr uint8_t letters[][5] = {
    {126,9,9,9,126}, {127,73,73,73,54}, {62,65,65,65,34}, {127,65,65,34,28},
    {127,73,73,73,65}, {127,9,9,9,1}, {62,65,73,73,122}, {127,8,8,8,127},
    {0,65,127,65,0}, {}, {127,8,20,34,65}, {127,64,64,64,64},
    {127,2,12,2,127}, {127,4,8,16,127}, {62,65,65,65,62},
    {127,9,9,9,6}, {}, {127,9,25,41,70}, {38,73,73,73,50},
    {1,1,127,1,1}, {63,64,64,64,63}, {31,32,64,32,31}, {63,64,48,64,63},
    {99,20,8,20,99}, {3,4,120,4,3}, {97,81,73,69,67}
};
inline constexpr uint8_t digits[][5] = {
    {62,65,65,65,62},{0,66,127,64,0},{98,81,73,73,70},{34,65,73,73,54},
    {24,20,18,127,16},{39,69,69,69,57},{62,73,73,73,50},{1,113,9,5,3},
    {54,73,73,73,54},{38,73,73,73,62},{0,0,20,0,0}
};

template<class Canvas>
void caption(Canvas& screen, std::string_view label, int top, Color color) {
    int left = 121-6*int(label.size());
    for (char c : label) {
        const auto glyph = c >= 'A' && c <= 'Z' ? letters[c-'A'] :
                           c >= '0' && c <= ':' ? digits[c-'0'] : nullptr;
        if (glyph) for (int x=0; x<5; ++x)
            for (int y=0; y<14; ++y)
                if (glyph[x] & (1 << (y/2))) screen.span(left+2*x,top+y,2,color);
        left += 12;
    }
}

inline Color scale(Color c, unsigned percent) {
    return (((c>>11)*percent/100)<<11) | ((((c>>5)&63)*percent/100)<<5)
        | ((c&31)*percent/100);
}

// Target only needs a clipped horizontal run primitive. No firmware framebuffer.
template<class Canvas>
void face(Canvas& screen, State state, uint32_t ms, int peak = 0,
          Mood mood = Mood::Neutral, bool waveform = false, const Vox* device = nullptr) {
    auto oval = [&](int x, int y, int w, int h, Color color) {
        for (int j = -h; j <= h; ++j) {
            int dx = std::lround(w * std::sqrt(1.f - float(j*j)/(h*h)));
            screen.span(x-dx, y+j, dx*2+1, color);
        }
    };
    const bool listen = state == State::Listening, think = state == State::Processing;
    const bool speak = state == State::Speaking, sleep = state == State::Muted;
    const bool lost = state == State::Disconnected;
    const float t = (ms % 60000) * .001f;
    const float breath = std::sin(3*t);
    if (!think && !speak) mood = Mood::Neutral;
    const bool curious = mood == Mood::Curious;
    const bool caring = mood == Mood::Caring;
    const bool sparkle = mood == Mood::Excited;
    const bool happy = mood == Mood::Joyful;
    const bool idle = state==State::Idle;
    const bool privacy = sleep || lost || listen;
    const auto local = device && !privacy ? &device->local : nullptr;
    const auto fade = local ? device->fadeLeft() : 0;
    const auto dawn = local ? local->morning : 0;
    const bool brief = dawn && dawn <= 4600 && local->showBriefing;
    const Animation style = local ? device->animation() : Animation{};
    const float strength = style.intensity*.01f;
    const int bounce = caring ? int(3*std::sin(2*t)) :
        std::lround((happy || sparkle ? 6 : speak ? 4 : 2)*std::sin((speak ? 10 : 3)*t));
    const Color accent = sleep ? rose : lost ? rgb(255,192,103) :
                         think ? violet : listen ? aqua : blue;
    const Color gold = rgb(255,192,103);
    Color rim = listen ? aqua : rgb(20,115,119);
    int inner = listen ? 113+int(2*breath) : 116;
    if (style.remaining && !fade && !dawn) {
        const Color colors[] = {aqua,violet,gold,blue};
        rim = colors[static_cast<int>(style.ring)];
        if (style.effect==Effect::Breathe) rim = scale(rim,65+int(30*strength*breath));
        if (style.effect==Effect::Ripple) inner -= int(3*strength*(1+std::sin(6*t)));
    }
    if (local && idle && (local->notice || local->reminder))
        rim = scale(local->reminder ? gold : violet,65+int(35*breath));
    oval(120,120,118,118,rim);
    oval(120,120,inner,inner,ink);
    if (listen) oval(120,30,6,6,rose);
    const bool countdown = local && idle && local->clock.remaining && !dawn && !fade && !waveform;
    if (countdown) {
        const auto& clock = local->clock;
        int steps = (360*clock.remaining+clock.total-1)/clock.total;
        for (int i=0; i<steps; ++i) {
            float angle = i*.01745329f;
            oval(120+std::lround(110*std::sin(angle)),120-std::lround(110*std::cos(angle)),2,2,
                 clock.phase==Phase::Break ? gold : mint);
        }
    }
    if (waveform && !fade && !dawn) {
        // CAD Voice 11..1 in front view, on its own screen.
        constexpr int heights[] = {4,7,12,20,15,28,22,10,16,9,4};
        constexpr Color colors[] = {violet,violet,blue,blue,mint,mint,aqua,aqua,
                                    turquoise,turquoise,turquoise};
        for (int i=0; i<11; ++i) {
            float gain = 1.f + .08f*breath;
            if (listen) gain = 1.f + .24f*std::sin(13*t+i*2);
            if (speak) gain = .6f + peak/25000.f + .18f*std::sin(12*t+i);
            if (think) gain = .5f + .7f*std::sin(6*t-i*.6f);
            int h = sleep || lost ? 0 : std::clamp(int(heights[i]*gain*1.6f),1,60);
            int x = 120+(i-5)*15;
            Color c = sleep || lost ? rgb(86,92,122) : colors[i];
            for (int j=-h; j<=h; ++j) screen.span(x-4,111+j,9,c);
            oval(x,111-h,4,4,c);
            oval(x,111+h,4,4,c);
        }
    } else {
        const int glance = curious ? int(9*std::sin(4*t)) :
                           think && !caring ? int(7*std::sin(5*t)) :
                           state == State::Idle ? int(7*std::tanh(3*std::sin(1.6f*t))) : 0;
        const int blink = std::abs(int(ms % 3900)-3550);
        for (int side : {-1,1}) {
            int x = 120 + 39*side + int(glance*strength), y = 110 + int(bounce*strength);
            int w = 17, h = 33;
            if (listen) h = 40 + int(2*breath);
            if (think) y -= 8;
            if (speak) h += peak/3000;
            if (curious) {
                y += int(10*side*strength*std::sin(3*t));
                h += 7*side;
            }
            if (happy) {
                w = 21;
                h = 13 + int(6*std::sin(8*t));
            }
            if (caring) {
                x -= side*6;
                h = 23 + int(3*std::sin(2*t));
                y += 6;
            }
            if (sparkle && !fade && !dawn) {
                h = 40 + int(4*std::sin(10*t));
                w = 20;
                int sx = x+side*35, sy = 78-int(8*std::sin(5*t+side));
                int size = 5+int(2*std::sin(9*t+side));
                oval(sx,sy,1,size,white);
                oval(sx,sy,size,1,white);
            }
            if (mood == Mood::Confused) {
                if (side>0) { w = 11; h = 16; }
                y += side*int(9*strength*std::sin(4*t));
            }
            if (mood == Mood::Laughing) {
                w = 22;
                h = 7+int(3*std::sin(17*t));
                y -= int(14*strength*std::abs(std::sin(9*t)));
            }
            if (mood == Mood::Sleepy) h = 12+int(8*std::sin(2*t));
            if (idle && ms%13000>11000) {
                float stretch = std::sin((ms%13000-11000)*.0015708f);
                h += int(9*stretch);
                w -= int(3*stretch);
            }
            if (idle && local) y -= int(local->beat/20);
            if (lost) { w = 12; h = 15; y += 10; }
            if (sleep) h = 4;
            if (!listen && blink < 120) h = std::max(4,h*(blink-40)/80);
            if (fade || dawn) {
                x = 120+39*side;
                y = 110;
                w = 17;
                const int elapsed = fade ? Companion::fadeMs-fade :
                    (local->showBriefing ? 7000 : 2400)-dawn;
                const int open = std::clamp(elapsed/40,0,30);
                h = fade ? 33-open : 3+open;
            }
            oval(x,y,w,h,aqua);
        }
    }
    const auto sky = brief ? (local->sky==Sky::ClearScreen ? Sky::Sun : local->sky) :
        local && idle && !dawn && !fade && !waveform ? local->sky : Sky::ClearScreen;
    if (sky==Sky::Sun) {
        oval(120,44,10,10,gold);
        for (int i=0;i<8;++i)
            oval(120+int(16*std::cos(t+i*.7854f)),44+int(16*std::sin(t+i*.7854f)),2,2,gold);
    } else if (sky!=Sky::ClearScreen) {
        int x = 120+int(6*breath);
        oval(x-10,41,12,8,blue);
        oval(x,36,12,12,blue);
        oval(x+10,41,13,8,blue);
        if (sky==Sky::Rain) for (int i=-1;i<=1;++i)
            oval(x+i*11,52+int((ms/45+4*(i+1))%10),1,3,aqua);
    }
    const char* label = listen ? "LISTENING" : think ? "PROCESSING" :
        speak ? "SPEAKING" : sleep ? "MUTED" : lost ? "DISCONNECTED" : "IDLE";
    if (fade) label = "GOOD NIGHT";
    else if (brief) {
        caption(screen,sky==Sky::Rain ? "RAIN 12C" : sky==Sky::Cloud ? "CLOUDS 16C" :
                "SUNNY 21C",164,white);
        label = "FOCUS 09:00";
    } else if (dawn) label = "GOOD MORNING";
    else if (countdown) {
        const auto& clock = local->clock;
        int s = (clock.remaining+999)/1000;
        char time[] = {char('0'+s/600),char('0'+s/60%10),':',char('0'+s/10%6),char('0'+s%10),0};
        caption(screen,time,169,white);
        label = clock.phase==Phase::Break ? "BREAK" :
                clock.phase==Phase::Focus ? "FOCUS" : "TIMER";
    } else if (local && idle && local->reminder) label = "TIME UP";
    else if (local && idle && local->dnd) label = "DND";
    else if (local && device->silentReaction()) label = "REACTION";
    caption(screen,label,189,accent);
}

template<class Canvas>
void render(Canvas& screen, const Vox& device, uint32_t ms, int peak, bool waveform=false) {
    if (!device.screenOn()) {
        for (int y=0;y<240;++y) screen.span(0,y,240,0);
        return;
    }
    unsigned level = std::clamp(device.local.brightness,20u,100u);
    if (device.fadeLeft()) level = level*std::min(1400u,device.fadeLeft())/1400;
    if (device.state()==State::Listening) level = 100;
    struct Dim {
        Canvas& target;
        unsigned level;
        void span(int x,int y,int n,Color c) {
            target.span(x,y,n,level==100 ? c : scale(c,level));
        }
    } dim{screen,level};
    face(dim,device.state(),ms,peak,device.mood(),waveform,&device);
}
}
