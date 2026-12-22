#pragma once
#include "daily.hpp"
namespace vox {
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
    const bool wait = state==State::Settling;
    const bool privacy = sleep || lost || listen || wait;
    const auto local = device && !privacy ? &device->local : nullptr;
    const auto fade = local ? device->fadeLeft() : 0;
    const auto dawn = local ? local->morning : 0;
    const bool brief = dawn && dawn <= 4600 && local->showBriefing;
    const Animation style = local ? device->animation() : Animation{};
    const auto pack = local ? local->daily.pack : Pack::Classic;
    const float strength = style.intensity*(pack==Pack::Quiet ? .003f : .01f);
    const Color eye = !local ? aqua : local->daily.theme==1 ? violet :
                      local->daily.theme==2 ? rgb(255,192,103) : aqua;
    const int bounce = caring ? int(3*std::sin(2*t)) :
        std::lround((happy || sparkle ? 6 : speak ? 4 : 2)*std::sin((speak ? 10 : 3)*t));
    const Color accent = sleep ? rose : (lost || wait) ? rgb(255,192,103) :
                         think ? violet : listen ? aqua : blue;
    const Color gold = rgb(255,192,103);
    Color rim = wait ? gold : listen ? aqua : rgb(20,115,119);
    int inner = listen ? 113+int(2*breath) : 116;
    if (style.remaining && !fade && !dawn) {
        const Color colors[] = {aqua,violet,gold,blue};
        rim = colors[static_cast<int>(style.ring)];
        if (style.effect==Effect::Breathe) rim = scale(rim,65+int(30*strength*breath));
        if (style.effect==Effect::Ripple) inner -= int(3*strength*(1+std::sin(6*t)));
    }
    if (local && idle && (local->notice || local->reminder))
        rim = scale(local->reminder ? gold : violet,65+int(35*breath));
    const bool projected = local && device->taskProgress()>=0 && !fade && !dawn;
    if (projected && device->bot()!=Presence::Actuarius)
        rim = device->bot()==Presence::Inbox ? violet : gold;
    oval(120,120,118,118,rim);
    oval(120,120,inner,inner,ink);
    if (listen) oval(120,30,6,6,rose);
    const bool available = device && (idle || lost) && !dawn && !fade;
    const auto daily = available ? &device->local.daily : nullptr;
    if (local && idle && local->startup && !fade && !dawn && !local->daily.ringing) {
        unsigned elapsed = 1600-local->startup;
        oval(120,120,119,119,ink);
        for (unsigned i=0;i<std::min(360u,elapsed*360/900);++i) {
            float a = i*.01745329f;
            oval(120+int(116*std::sin(a)),120-int(116*std::cos(a)),2,2,eye);
        }
        if (elapsed>900) for (int side : {-1,1})
            oval(120+side*39,110,17,3+int((elapsed-900)*30/700),eye);
        return;
    }
    if (daily && (daily->ringing || (daily->view!=View::Eyes && !waveform))) {
        utility(screen,oval,*daily,ms,lost || !daily->online);
        return;
    }
    const bool countdown = daily && device->local.current().remaining && !waveform;
    if (projected || countdown) {
        const auto& clock = device->local.current();
        int steps = projected ? 360*device->taskProgress()/100 :
                    (360*clock.remaining+clock.total-1)/clock.total;
        for (int i=0; i<steps; ++i) {
            float angle = i*.01745329f;
            oval(120+std::lround(110*std::sin(angle)),120-std::lround(110*std::cos(angle)),2,2,
                 projected ? rim : clock.phase==Phase::Break ? gold : mint);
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
        int glance = curious ? int(9*std::sin(4*t)) :
                           think && !caring ? int(7*std::sin(5*t)) :
                           state == State::Idle ? int(7*std::tanh(3*std::sin(1.6f*t))) : 0;
        int blink = std::abs(int(ms % 3900)-3550);
        int lift = 0;
        if (daily && idle) {
            const auto& a = daily->idle;
            float p = float(a.elapsed)/a.length;
            if (a.move==IdleMove::DoubleBlink)
                blink = std::min(std::abs(int(a.elapsed)-450),std::abs(int(a.elapsed)-740));
            if (a.move==IdleMove::Chase) {
                int px = int(69*std::sin(p*6.283185f));
                int py = 49+int(14*std::sin(p*12.56637f));
                glance = px/4;
                lift = (py-80)/3;
                oval(120+px,py,4,4,mint);
            }
            if (a.move==IdleMove::Drift) glance = int(14*std::sin(p*6.283185f));
        }
        if (daily && idle && pack==Pack::Orbit) {
            glance = int(10*std::cos(t*2));
            lift = int(6*std::sin(t*2));
        }
        if (local && think && device->thinkingMs()>650 && !fade && !dawn &&
            device->route()==Destination::Here && pack!=Pack::Quiet) {
            float u = (device->thinkingMs()%1000)*.001f;
            oval(120+int(14*std::cos(6.283185f*u)),114-int(29*std::abs(std::sin(6.283185f*u))),3,3,white);
        }
        for (int side : {-1,1}) {
            int x = 120 + 39*side + int(glance*strength), y = 110 + int(bounce*strength);
            int w = 17, h = 33;
            if (listen) h = 40 + int(2*breath) + (device ? int(device->perkLeft()/35) : 0);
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
            if (daily && idle && daily->idle.move==IdleMove::Stretch) {
                float stretch = std::sin(daily->idle.elapsed*3.14159f/daily->idle.length);
                h += int(9*stretch);
                w -= int(3*stretch);
            }
            if (daily && idle) {
                y += lift-int(local->beat/20);
                h = std::max(5,h-int(daily->idle.age/4500));
            }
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
            if (local && device->tween() && !fade && !dawn) {
                float open = .08f+.92f*std::abs(int(device->tween())-120)/120.f;
                h = std::max(2,int(h*open));
                if (open<.7f && (mood==Mood::Hearts || mood==Mood::Dizzy)) mood=Mood::Neutral;
            }
            emotion(screen,oval,fade || dawn ? Mood::Neutral : mood,side,t,x,y,w,h,eye);
        }
    }
    if (daily && idle) {
        for (unsigned i=0;i<std::min(12u,daily->focusCount);++i) {
            float a = (int(i)-5.5f)*.10f;
            oval(120+int(100*std::sin(a)),120+int(100*std::cos(a)),2,2,gold);
        }
        if (!waveform && local->sky==Sky::ClearScreen) {
            for (int i=0;i<12;++i) {
                float a=i*.523599f;
                int r=int((ms%1400)/60);
                if (daily->festival==Festival::Fireworks)
                    oval(120+int(r*std::cos(a)),46+int(r*std::sin(a)),2,2,i%2 ? violet : gold);
                if (daily->festival==Festival::Snow || daily->festival==Festival::Birthday)
                    oval(60+i*11,41+int((ms/45+i*13)%31),2,2,
                         daily->festival==Festival::Snow ? white : i%2 ? rose : gold);
            }
        }
    }
    const auto sky = brief ? (local->sky==Sky::ClearScreen ? Sky::Sun : local->sky) :
        daily && idle && daily->idle.move!=IdleMove::Chase && !waveform ? local->sky : Sky::ClearScreen;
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
    const char* label = wait ? "WAIT" : listen ? "LISTENING" : think ? "PROCESSING" :
        speak ? "SPEAKING" : sleep ? "MUTED" : lost ? "DISCONNECTED" : "IDLE";
    if (fade) label = "GOOD NIGHT";
    else if (brief) {
        const bool inbox = dawn < 2300;
        caption(screen,inbox ? "2 IMPORTANT" : sky==Sky::Rain ? "RAIN 12C" :
                sky==Sky::Cloud ? "CLOUDS 16C" : "SUNNY 21C",164,white);
        label = inbox ? "3 TASKS" : "FOCUS 09:00";
    } else if (dawn) label = "GOOD MORNING";
    else if (countdown) {
        const auto& clock = device->local.current();
        int s = (clock.remaining+999)/1000;
        char time[] = {char('1'+device->local.selected),' ',char('0'+s/600),
                       char('0'+s/60%10),':',char('0'+s/10%6),char('0'+s%10),0};
        caption(screen,time,169,white);
        label = clock.phase==Phase::Break ? "BREAK" :
                clock.phase==Phase::Focus ? "FOCUS" : "TIMER";
    } else if (local && idle && local->reminder) label = "TIME UP";
    else if (local && idle && local->busy) label = "BOT BUSY";
    else if (local && idle && local->dnd) label = "DND";
    else if (local && device->silentReaction()) label = "REACTION";
    if (projected) {
        const char* name = device->bot()==Presence::Inbox ? "INBOX" :
                           device->bot()==Presence::Planner ? "PLANNER" : "ACTUARIUS";
        if (device->route()==Destination::Phone) name = "MOCK PHONE";
        if (device->route()==Destination::PC) name = "MOCK PC";
        if (device->route()==Destination::TVPreview) name = "MOCK TV";
        caption(screen,name,37,white);
    }
    if (daily && (!daily->online || (lost && countdown))) caption(screen,"OFFLINE",21,rose);
    caption(screen,label,189,accent);
}

template<class Canvas>
void render(Canvas& screen, const Vox& device, uint32_t ms, int peak, bool waveform=false) {
    if (!device.screenOn()) {
        for (int y=0;y<240;++y) screen.span(0,y,240,0);
        return;
    }
    unsigned level = std::clamp(device.local.brightness,20u,100u);
    if (device.local.daily.eco && device.state()==State::Idle &&
        device.local.daily.idle.age>=30000 && !device.local.daily.ringing &&
        !device.local.morning && !device.fadeLeft()) level=20;
    if (device.fadeLeft()) level = level*std::min<uint32_t>(1400,device.fadeLeft())/1400;
    if (device.state()==State::Listening || device.state()==State::Settling) level = 100;
    struct Dim {
        Canvas& target;
        unsigned level;
        void span(int x,int y,int n,Color c) {
            target.span(x,y,n,level==100 ? c : scale(c,level));
        }
    } dim{screen,level};
    face(dim,device.state(),ms,peak,device.visibleMood(),waveform,&device);
}
}
