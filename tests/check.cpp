#include "../firmware/communication/mock.hpp"
#include "../sim/audio_routes.hpp"
#include "../firmware/display/face.hpp"
#include "../firmware/display/strips.hpp"
#include "../firmware/display/pairing.hpp"
#include "../firmware/communication/retry.hpp"
#include <cassert>
#include <cstdio>

using namespace vox;
struct Fixture {
    Mock adapter;
    Meter meter;
    Vox d{adapter,meter};
    Block block{};
    Fixture() {
        block.fill(1234);
        d.link(true);
        assert(d.state() == State::Muted);
        d.mute(false);
    }
    Ticket submit() {
        d.talk(true);
        assert(d.state() == State::Listening);
        d.talk(false);
        d.talk(false);
        assert(d.state() == State::Processing);
        return adapter.lastTurn;
    }
    Ticket speak() {
        auto id = submit();
        for (int i=0;i<3;i++) assert(d.frame(id,i,block,0));
        d.tick(20);
        assert(d.state() == State::Speaking && meter.peak && d.pending()==2);
        return id;
    }
};

void privacy() {
    Fixture f;
    auto& d = f.d;
    d.talk(true);
    d.mute(true);
    assert(d.state()==State::Muted);
    d.mute(false);
    d.talk(true); // still physically held
    d.talk(false);
    d.mute(true);
    d.talk(true);
    d.talk(false);
    d.mute(false);
    d.talk(true);
    d.link(false);
    d.link(true);
    d.talk(false);
    assert(!f.adapter.submissions && d.state()==State::Idle);
    auto id = f.submit();
    d.link(false);
    d.mute(true);
    d.link(true);
    assert(d.state()==State::Muted);
    d.mute(false);
    assert(!d.frame(id,0,f.block,10) && f.adapter.submissions==1);
}

void interruption() {
    for (int action=0;action<4;++action) {
        Fixture f;
        auto& d = f.d;
        auto old = f.speak();
        switch (action) {
        case 0: d.interrupt(); break;
        case 1: d.mute(true); break;
        case 2: d.link(false); break;
        case 3: d.talk(true); break;
        }
        assert(!d.pending() && !f.meter.peak && f.adapter.stops==1);
        assert(f.adapter.lastTurn==old && !f.adapter.producing);
        d.link(true);
        d.mute(false);
        d.tick(40);
        assert(!d.frame(old,3,f.block,40) && f.meter.blocks==1);
        auto fresh = f.submit();
        assert(fresh!=old && f.adapter.submissions==2);
        assert(!d.frame(old,0,f.block,50));
        d.finished(old);
        assert(d.frame(fresh,0,f.block,50));
        d.tick(60);
        assert(f.meter.blocks==2);
        d.finished(fresh);
        assert(!d.frame(fresh,1,f.block,70) && !f.meter.peak);
    }
}

void faults() {
    Fixture f;
    auto& d = f.d;
    auto id = f.submit();
    assert(!d.frame(id,1,f.block,0));
    assert(d.state()==State::Idle);
    id = f.submit();
    for (int i=0;i<3;++i) assert(d.frame(id,i,f.block,0));
    assert(!d.frame(id,3,f.block,0) && !d.pending());
    id = f.submit();
    assert(d.frame(id,0,f.block,UINT32_MAX-30));
    d.tick(30);
    assert(!f.meter.blocks && d.state()==State::Idle);
}

struct Preview {
    Color pixels[240][240]{};
    void span(int x,int y,int n,Color c) {
        assert(x>=0 && y>=0 && y<240 && x+n<=240);
        std::fill_n(&pixels[y][x],n,c);
    }
    void write(FILE* file) {
        std::fprintf(file,"P6\n240 240\n255\n");
        for (auto& row : pixels) for (auto c : row) {
            std::fputc((c>>11)*255/31,file);
            std::fputc(((c>>5)&63)*255/63,file);
            std::fputc((c&31)*255/31,file);
        }
    }
    void save(int index) {
        char path[64];
        std::snprintf(path,sizeof path,"build/state-%d.ppm",index);
        auto file = std::fopen(path,"wb");
        assert(file);
        write(file);
        std::fclose(file);
    }
};

void bedtime() {
    for (auto intent : {DisplayIntent::ScreenOff, DisplayIntent::Bedtime}) {
        Fixture f;
        auto& d = f.d;
        assert(d.screenOn() && !f.adapter.display(d,intent));
        auto old = f.submit();
        assert(f.adapter.display(d,intent));
        const bool fading = intent==DisplayIntent::Bedtime;
        assert(d.screenOn()==fading);
        assert(!f.adapter.display(d,DisplayIntent::ScreenOn));
        for (int i=1;i<=201;++i) {
            f.adapter.step(d,i*20);
            assert(d.screenOn()==(fading && i*20u<Companion::fadeMs));
        }
        assert(f.meter.blocks==150 && !f.adapter.stops && d.state()==State::Idle);
        d.link(false);
        d.link(true);
        d.mute(true);
        d.talk(true);
        d.talk(false);
        assert(!d.screenOn() && d.state()==State::Muted && f.adapter.submissions==1);
        d.mute(false);
        d.talk(true);
        assert(d.screenOn() && d.state()==State::Listening);
        assert(!d.displayIntent(old,intent));
        d.talk(false);
        assert(!d.screenOn() && d.state()==State::Processing);
        assert(!d.displayIntent(old,DisplayIntent::ScreenOn));
        assert(f.adapter.display(d,DisplayIntent::ScreenOn) && d.screenOn());
        auto id = f.speak();
        assert(d.displayIntent(id,intent) && d.screenOn()==fading && d.pending()==2);
        d.talk(true);
        assert(d.screenOn() && !d.pending() && !f.meter.peak);
        d.talk(false);
        assert(!d.screenOn());
        d.wakeScreen();
        assert(!f.adapter.display(d,intent) && d.screenOn());
        f.submit();
        assert(f.adapter.display(d,intent));
        d.link(false);
        d.wakeScreen();
        assert(d.screenOn() && d.state()==State::Disconnected);
    }
}

void expressions() {
    Fixture f;
    auto& d = f.d;
    Ticket id = f.submit();
    assert(!d.suggest(0,"excited") && !d.suggest(id,"approve"));
    assert(!d.suggest(id,"listening") && !d.suggest(id,"mute"));
    f.adapter.choose(d,Mock::DifficultDay);
    assert(d.mood()==Mood::Caring && d.state()==State::Processing);
    assert(d.frame(id,0,f.block,0));
    d.tick(0);
    Preview screen;
    int index=6;
    for (auto topic : {Mock::General,Mock::Puzzle,Mock::GoodNews,
                       Mock::DifficultDay,Mock::Discovery}) {
        f.adapter.choose(d,topic);
        assert(d.state()==State::Speaking && f.adapter.submissions==1);
        for (int ms=0;ms<4000;ms+=10) face(screen,d.state(),ms,17000,d.mood());
        face(screen,d.state(),950,9000,d.mood());
        screen.save(index++);
    }
    d.mute(true);
    assert(d.mood()==Mood::Neutral && !d.suggest(id,"joyful"));
    d.mute(false);
    Ticket next = f.submit();
    assert(!d.suggest(id,"excited") && d.suggest(next,"curious"));
    d.link(false);
    d.link(true);
    assert(!d.suggest(next,"joyful") && d.mood()==Mood::Neutral);
    d.talk(true);
    assert(!d.suggest(next,"neutral") && d.state()==State::Listening);
}

void companionChecks() {
    Fixture f;
    auto& d = f.d;
    auto& c = d.local;
    Preview screen;
    auto draw = [&](unsigned now) { render(screen,d,now,f.meter.peak); };
    c.light(0);
    assert(c.brightness==20);
    c.notify();
    assert(c.notice);
    c.quiet(true);
    c.notify();
    assert(!c.notice);
    c.clock.timer(30);
    c.pulse();
    d.tick(100);
    assert(c.beat==220 && c.clock.remaining==29900);
    d.talk(true);
    draw(100);
    assert(screen.pixels[30][120]==rose && screen.pixels[2][120]==aqua);
    d.talk(false);
    d.tick(30000);
    assert(!c.clock.remaining && c.reminder && !c.beat);
    c.clock.focus();
    d.tick(30000+25*60000+100);
    assert(c.clock.phase==Phase::Break && c.clock.remaining==299900 && c.reminder);
    d.tick(30000+30*60000);
    assert(c.clock.phase==Phase::None && c.reminder);
    d.interrupt();
    d.tick(UINT32_MAX-99);
    c.clock.timer(1);
    d.tick(900);
    assert(!c.clock.remaining);
    c.light(500);
    assert(c.brightness==100);
    c.quiet(false);
    c.clock.focus();
    for (Sky sky : {Sky::Sun,Sky::Cloud,Sky::Rain}) {
        c.sky = sky;
        draw(900);
        screen.save(11+int(sky));
    }
    auto id = f.submit();
    assert(!d.suggest(id,"excited",101));
    assert(!d.suggest(id,"excited",30,0));
    assert(!d.suggest(id,"excited",30,201,Ring::Blue,static_cast<Effect>(99)));
    assert(d.suggest(id,"confused",30,500,Ring::Blue,Effect::Ripple,true));
    assert(!d.frame(id,0,f.block,900));
    draw(900);
    assert(screen.pixels[2][120]==blue);
    d.tick(1400);
    assert(d.mood()==Mood::Neutral && d.silentReaction() && !d.animation().remaining);
    assert(!d.frame(id,0,f.block,1400));
    d.finished(id);
    auto turn = f.submit();
    assert(d.displayIntent(turn,DisplayIntent::Bedtime));
    for (unsigned now=1400;now<=4000;now+=20) {
        d.tick(now);
        draw(now);
        if (now==2600) screen.save(15);
    }
    c.notify();
    c.advance(25*60000);
    draw(4000);
    assert(!d.screenOn() && d.quietOutput());
    for (auto& row : screen.pixels) for (auto pixel : row) assert(!pixel);
    c.briefing = true;
    d.goodMorning();
    assert(d.screenOn() && c.morning && !d.quietOutput());
    d.tick(7000);
    draw(7000);
    screen.save(16);
    d.talk(true);
    assert(!c.morning && d.state()==State::Listening);
    d.mute(true);
    assert(d.state()==State::Muted && !d.animation().remaining);
    Fixture volume;
    volume.d.local.night = true;
    volume.speak();
    assert(volume.meter.peak==1234/4);
    volume.d.local.night = false;
    volume.d.local.whisper = true;
    volume.d.tick(40);
    assert(volume.meter.peak==1234/4);
    volume.d.local.whisper = false;
    volume.d.tick(50);
    assert(volume.meter.peak==1234);
    Fixture silent;
    silent.adapter.reactOnly = true;
    silent.adapter.topic = Mock::Joke;
    silent.submit();
    for (int i=1;i<=201;++i) {
        silent.adapter.step(silent.d,i*20);
        render(screen,silent.d,i*20,0);
        if (i==50) assert(silent.d.mood()==Mood::Laughing);
    }
    assert(!silent.meter.blocks && silent.d.state()==State::Idle);
}

void dailyChecks() {
    Fixture f;
    auto& d = f.d;
    auto& c = d.local;
    auto& daily = c.daily;
    Preview screen;
    assert(minuteOfDay("00:00")==0 && minuteOfDay("23:59")==1439);
    for (auto bad : {"7:30","24:00","00:60","aa:bb","10:00x"}) assert(minuteOfDay(bad)<0);
    daily.bed.minute = 1320;
    daily.wake.minute = 420;
    daily.alarm.minute = 421;
    d.wallTime(1,22*3600);
    d.tick(3000);
    assert(!d.screenOn() && d.quietOutput());
    d.wallTime(2,7*3600);
    assert(d.screenOn() && !d.quietOutput() && c.morning);
    d.tick(6000);
    d.wallTime(2,7*3600+5);
    assert(!c.morning);
    d.wallTime(2,7*3600+60);
    assert(daily.ringing);
    d.talk(true);
    render(screen,d,6000,0);
    assert(screen.pixels[30][120]==rose);
    d.interrupt();
    d.talk(false);
    daily.ringing=0;
    d.wallTime(2,7*3600+80);
    assert(!daily.ringing);
    d.wallTime(3,7*3600+60);
    assert(daily.ringing);
    d.tick(66000);
    assert(!daily.ringing);
    d.link(false);
    assert(c.addTimer(35) && c.addTimer(1) && c.addTimer(5) && c.addTimer(0,true));
    assert(!c.addTimer(30));
    d.tick(67000);
    assert(c.reminder && c.current().phase==Phase::Focus);
    c.nextTimer();
    assert(c.current().remaining==34000);
    c.clearTimer();
    assert(c.current().remaining==4000);
    for (auto view : {View::Digital,View::Analog,View::Breathe}) {
        daily.view = view;
        render(screen,d,67000,0);
        screen.save(16+int(view));
        assert(d.state()==State::Disconnected);
    }
    daily.view = View::Eyes;
    d.link(true);
    unsigned seen=0;
    for (int i=1;i<=1800;++i) {
        d.tick(67000+i*100);
        seen |= 1u<<int(daily.idle.move);
        render(screen,d,67000+i*100,0);
    }
    assert(seen==31 && daily.idle.age==120000);
    d.talk(true);
    assert(d.perkLeft() && daily.idle.age==0);
}

void projections() {
    Fixture f;
    auto& d=f.d;
    auto& a=f.adapter;
    Preview screen;
    uint32_t now=0;
    for (auto route : {Destination::Phone, Destination::PC, Destination::TVPreview}) {
        a.nextRoute = route;
        a.nextBot = Presence::Planner;
        auto id = f.submit();
        assert(d.bot()==Presence::Planner && d.route()==route && d.silentReaction());
        assert((route==Destination::Phone ? a.phone : route==Destination::PC ? a.pc : a.tvPreview)==id);
        assert(!d.frame(id,0,f.block,0) && !d.suggest(id,"curious"));
        assert(!d.project(id,Presence::Planner,Destination::Here,1));
        for (int i=1;i<=201;i++) {
            a.step(d,now+=20);
            if (i==101) {
                assert(d.taskProgress()==50 && !d.project(id,Presence::Planner,route,49));
                render(screen,d,20*i,0);
                screen.save(19+int(route));
            }
        }
        assert(!f.meter.blocks && d.taskProgress()==-1 && !d.project(id,Presence::Planner,route,100));
        f.submit();
        assert(d.bot()==Presence::Actuarius && d.route()==Destination::Here && !d.silentReaction());
        d.interrupt();
    }
    int index=23;
    for (auto topic : {Mock::Sarcasm,Mock::Compliment,Mock::Mishap,Mock::Embarrassed,Mock::Complex}) {
        a.topic = topic;
        f.submit();
        for (int i=1;i<=130;++i) {
            a.step(d,now+=20);
            render(screen,d,20*i,f.meter.peak);
        }
        assert(int(d.mood())==int(Mood::SideEye)+index-23);
        screen.save(index++);
    }
    d.local.daily.profile=Profile::Professional;
    a.choose(d,Mock::Compliment);
    assert(d.mood()==Mood::Neutral);
    d.local.daily.profile=Profile::Mischievous;
    a.choose(d,Mock::General);
    assert(d.mood()==Mood::SideEye);
    d.local.daily.profile=Profile::Calm;
    a.choose(d,Mock::General);
    assert(d.animation().intensity==35);
    a.nextBot=Presence::Inbox;
    a.nextRoute=Destination::Phone;
    d.link(false);
    d.link(true);
    f.submit();
    assert(d.bot()==Presence::Actuarius && d.route()==Destination::Here);
}

void stripChecks() {
    Fixture f;
    Strips<> strips;
    static_assert(sizeof(strips.pixels)==3840);
    auto verify=[&](int time,bool waveform=false) {
        Preview full{};
        render(full,f.d,time,5000,waveform);
        unsigned rows=0;
        strips.draw(f.d,time,5000,waveform,[&](int top, const auto& pixels) {
            assert(int(rows)==top);
            for (const auto& row:pixels) {
                assert(std::equal(row,row+240,full.pixels[rows]));
                ++rows;
            }
        });
        assert(rows==240);
    };
    verify(0);
    auto& day=f.d.local.daily;
    for (unsigned i=5;i<viewCount;++i) {
        assert(day.select(i));
        for (int j=0;j<4;++j) {
            day.moon(947182440+2551443*j/4);
            verify(1000*j);
        }
    }
    assert(day.select(0));
    f.d.talk(true);
    verify(100);
    f.d.talk(false);
    f.d.tick(750);
    verify(750);
    verify(755,true);
    f.d.interrupt();
    f.d.local.daily.view=View::Nightstand;
    verify(800);
    f.d.bedtime();
    f.d.tick(4000);
    verify(4000);
}

void personalityChecks() {
    Retry retry;
    uint32_t when=UINT32_MAX-400;
    retry.lost(when);
    for (unsigned delay : {1000,2000,4000,8000,16000,30000,30000}) {
        when+=delay;
        assert(!retry.due(when-1) && retry.due(when));
    }
    retry.cancel();
    assert(!retry.waiting() && !retry.due(when+30000));
    Fixture f;
    auto& d=f.d;
    auto& c=d.local;
    auto& day=c.daily;
    Preview screen;
    day.birthday=229;
    for (auto date : {229,1225,1231,101,402}) {
        day.calendar(date/100,date%100);
        assert(day.festival==(date==229 ? Festival::Birthday : date==1225 ? Festival::Snow :
               date==402 ? Festival::None : Festival::Fireworks));
        for (int i=0;i<5;i++) render(screen,d,i*140,0);
    }
    day.seasonal=false;
    day.calendar(2,29);
    assert(day.festival==Festival::None);
    c.startup=1600;
    for (unsigned ms=0;ms<1600;ms+=20) {
        d.tick(ms);
        render(screen,d,ms,0);
    }
    d.talk(true);
    assert(c.startup==0);
    day.view=View::Nightstand;
    day.eco=true;
    day.theme=2;
    render(screen,d,1600,0);
    assert(screen.pixels[30][120]==rose && screen.pixels[110][81]==aqua);
    d.talk(false);
    auto id=f.adapter.producing;
    assert(d.suggest(id,"joyful"));
    assert(d.visibleMood()==Mood::Neutral);
    d.tick(1900);
    assert(d.visibleMood()==Mood::Joyful);
    d.interrupt();
    c.addTimer(0,true);
    c.addTimer(0,true);
    d.tick(1900+25*60000);
    assert(day.focusCount==2);
    render(screen,d,2000,0);
    assert(!screen.pixels[2][120]);
    d.tick(1900+30*60000);
    assert(day.focusCount==2);
}

// Optional contact-free animation export, using the same loop and renderer.
void runDemo() {
    Fixture f;
    Preview screen;
    f.d.local.startup=1600;
    for (int ms=0;ms<36100;ms+=20) {
        switch (ms) {
        case 1800: f.d.talk(true); break;
        case 2400: f.adapter.choose(f.d,Mock::Puzzle); f.d.talk(false); break;
        case 3400: f.adapter.choose(f.d,Mock::GoodNews); break;
        case 4400: f.adapter.choose(f.d,Mock::DifficultDay); break;
        case 5400: f.adapter.choose(f.d,Mock::Discovery); break;
        case 6500: f.d.mute(true); break;
        case 7500: f.d.link(false); break;
        case 8500: f.d.link(true); f.d.mute(false); break;
        case 9000: f.d.local.clock.timer(30); f.d.local.sky=Sky::Rain; break;
        case 11000: f.adapter.choose(f.d,Mock::Joke); f.adapter.reactOnly=true; f.submit(); break;
        case 12200: f.adapter.choose(f.d,Mock::Mystery); break;
        case 13200: f.submit(); f.adapter.display(f.d,DisplayIntent::Bedtime); break;
        case 16900: f.d.local.briefing=true; f.d.goodMorning(); break;
        case 20000: f.d.local.sky=Sky::ClearScreen; f.d.local.clearTimer(); f.submit(); break;
        case 20200: f.adapter.choose(f.d,Mock::Compliment); break;
        case 21500: f.adapter.choose(f.d,Mock::Embarrassed); break;
        case 22600: f.adapter.choose(f.d,Mock::Mishap); break;
        case 24000: f.d.local.daily.view=View::Analog; f.d.wallTime(1,36500); break;
        case 26000: f.d.local.daily.view=View::Breathe; break;
        case 30000: f.d.local.daily.view=View::Nightstand; break;
        case 31600:
            f.d.local.daily.view=View::Eyes;
            f.d.local.daily.calendar(12,25);
            f.d.local.daily.focusCount=4;
            break;
        case 33100: f.d.local.daily.calendar(12,31); break;
        case 34600: f.d.local.daily.festival=Festival::Birthday; break;
        }
        f.adapter.step(f.d,ms);
        if (ms%100==0) {
            render(screen,f.d,ms,f.meter.peak);
            screen.write(stdout);
        }
    }
}

static void remoteLossPolicy() {
    using Out=AudioRoutes::Output;
    for(auto remote:{Out::Headphones,Out::Laptop,Out::TV}) {
        AudioRoutes routes;
        Meter speaker;
        Vox device(routes,speaker);
        device.link(true);
        device.mute(false);
        auto select=[&](Out output,bool once=false) {
            assert(routes.select(device,routes.phrases[unsigned(output)],once));
        };
        auto reply=[&](Out expected) {
            auto before=routes.submissions;
            device.talk(true);
            device.talk(false);
            auto id=routes.producing;
            assert(id && routes.submissions==before+1 && routes.current==expected);
            assert(device.silentReaction()==(expected!=Out::Vox));
            if(expected!=Out::Vox) assert(!device.frame(id,0,Block{},0));
            return id;
        };
        reply(Out::Vox);
        routes.available(device,remote,false);
        select(remote);
        reply(Out::Text);
        routes.available(device,remote,true);
        reply(Out::Text);
        select(remote);
        auto playing=reply(remote);
        auto stops=routes.stops;
        routes.available(device,remote,false);
        routes.available(device,remote,false);
        assert(routes.stops==stops+1 && !routes.producing);
        assert(!device.frame(playing,0,Block{},0) && !device.pending());
        reply(Out::Text);
        routes.available(device,remote,true);
        assert(!routes.select(device,"unrecognized"));
        reply(Out::Text);
        select(Out::Vox,true);
        assert(routes.persistentOutput()==Out::Text && routes.resolve()==Out::Vox);
        reply(Out::Vox);
        assert(routes.persistentOutput()==Out::Text && routes.oneShot());
        reply(Out::Text);
        select(remote,true);
        reply(remote);
        reply(Out::Text);
        routes.setPrivate(device,true);
        assert(routes.persistentOutput()==Out::Text);
        reply(Out::Text);
        select(remote);
        assert(routes.persistentOutput()==(remote==Out::Headphones ? remote : Out::Text));
        reply(remote==Out::Headphones ? remote : Out::Text);
        routes.available(device,remote,false);
        routes.available(device,remote,true);
        reply(Out::Text);
        routes.setPrivate(device,false);
        reply(Out::Text);
        select(remote);
        reply(remote);
        device.link(false);
        device.link(true);
        reply(Out::Text);
        select(Out::Vox);
        reply(Out::Vox);

        select(remote,true);
        device.link(false);
        device.link(true);
        reply(Out::Text);
        reply(Out::Vox);

        // A failed one-shot affects only that submission, even if its
        // destination reconnects before the submission happens.
        select(remote,true);
        routes.available(device,remote,false);
        routes.available(device,remote,true);
        reply(Out::Text);
        reply(Out::Vox);
        routes.available(device,remote,false);
        select(remote);
        routes.available(device,remote,true);
        reply(Out::Text);
        select(remote);
        reply(remote);
        select(Out::Vox,true);
        auto local=reply(Out::Vox);
        routes.available(device,remote,false);
        routes.available(device,remote,true);
        assert(routes.producing==local && routes.current==Out::Vox);
        reply(Out::Text);
        assert(routes.needsSelection());
        select(Out::Vox);
        assert(!routes.needsSelection());
        assert(!speaker.blocks);
    }
    std::puts("PASS: text-only hold across remote loss/reconnect, scoped overrides and explicit recovery");
}

void audioRoutes() {
    remoteLossPolicy();
    AudioRoutes a;
    Meter meter;
    Vox d(a,meter);
    using Out=AudioRoutes::Output;
    d.link(true);
    d.mute(false);
    auto turn=[&](Out expected) {
        d.talk(true);
        d.talk(false);
        assert(a.current==expected);
        assert(d.silentReaction()==(expected!=Out::Vox));
        return a.lastTurn;
    };
    auto id=turn(Out::Vox);
    assert(d.frame(id,0,Block{},0));
    assert(!a.select(d,"TV") && d.pending()==1);
    assert(a.select(d,"Sprich über den Fernseher") && !d.pending());
    assert(!d.frame(id,1,Block{},0));
    a.nextBot=Presence::Planner;
    id=turn(Out::TV);
    assert(d.bot()==Presence::Planner && !d.frame(id,0,Block{},0));
    assert(d.suggest(id,"joyful"));
    a.available(d,Out::TV,false);
    assert(!a.producing && !d.frame(id,0,Block{},0));
    turn(Out::Text);
    a.available(d,Out::TV,true);
    assert(a.current==Out::Text);
    turn(Out::Text);
    assert(a.select(d,"Sprich über den Fernseher"));
    turn(Out::TV);
    assert(d.bot()==Presence::Actuarius);
    assert(a.select(d,"Sprich über den Laptop",true));
    auto laptop=turn(Out::Laptop);
    assert(a.selected()==Out::Laptop && a.oneShot() && a.requested()==Out::TV);
    a.toggleAvailability(d);
    assert(!a.producing && !a.online[unsigned(Out::Laptop)] && a.online[unsigned(Out::TV)]);
    assert(!a.oneShot() && a.selected()==Out::TV);
    assert(!d.frame(laptop,0,Block{},0));
    a.available(d,Out::Laptop,true);
    assert(!a.producing && !d.frame(laptop,0,Block{},0));
    turn(Out::TV);
    a.setPrivate(d,true);
    turn(Out::Text);
    assert(a.select(d,"Sprich über meine Kopfhörer"));
    turn(Out::Headphones);
    a.available(d,Out::Headphones,false);
    turn(Out::Text);
    d.link(false);
    d.link(true);
    turn(Out::Text);
    a.setPrivate(d,false);
    turn(Out::Text);
    assert(a.select(d,"Antworte nur schriftlich"));
    turn(Out::Text);
    assert(a.select(d,"Sprich über Vox"));
    a.reactOnly=true;
    turn(Out::Text);
    a.nextRoute=Destination::Phone;
    turn(Out::Text);
    turn(Out::Vox);
    std::puts("PASS: mock audio destinations, overrides, loss, privacy and interruption");
}

void controls() {
    Fixture f;
    auto& d=f.d;
    auto& a=f.adapter;
    auto& c=d.local;
    auto& day=c.daily;
    auto cmd=[&](Action action){ return a.command(d,action); };
    a.nextBot=Presence::Planner;
    auto id=f.submit();
    assert(!d.control(id,Presence::Actuarius,1,{"volume","0"}));
    assert(cmd({"mood","joyful"}) && !cmd({"app","dreams"}));
    assert(!d.displayIntent(id,DisplayIntent::Bedtime));
    assert(d.configure({Access::Full,Access::Off,Access::Apps}));
    assert(!d.control(id,Presence::Planner,3,{"app","dreams"}));
    a.nextBot=Presence::Inbox;
    id=f.submit();
    assert(!cmd({"mood","joyful"}) && !d.suggest(id,"joyful"));
    a.nextBot=Presence::Planner;
    id=f.submit();
    day.enabled &= ~(1u<<unsigned(View::Monitor));
    assert(!cmd({"app","monitor"}) && !cmd({"screen","off"}));
    assert(cmd({"app","planetarium"}) && day.view==View::Planetarium);
    day.nextView();
    assert(day.view==View::Visualizer);
    assert(!cmd({"alarm","06:30"}) && !cmd({"volume","0"}));
    id=f.submit();
    assert(d.bot()==Presence::Actuarius);
    assert(!d.control(id,d.bot(),2,{"timer","30"}));
    assert(cmd({"timer","30"}) && !d.control(id,d.bot(),1,{"timer","30"}));
    assert(c.selected==0 && !c.extra[0].remaining);
    assert(cmd({"focus","start"}) && cmd({"cancel","1"}) && !c.clock.remaining);
    assert(!cmd({"cancel","0"}) && !cmd({"timer","6000"}));
    assert(cmd({"alarm","06:30"}) && !cmd({"alarm","25:00"}) && day.alarm.minute==390);
    assert(cmd({"volume","50"}) && !cmd({"volume","101"}));
    assert(d.frame(id,0,f.block,0));
    d.tick(20);
    assert(f.meter.peak==617);
    for (auto key:{"approve","mute","capture","permission","update","agent","route","link"})
        assert(!cmd({key,"1"}));
    assert(cmd({"screen","off"}) && !d.screenOn());
    d.wakeScreen();
    assert(!cmd({"screen","off"}) && d.screenOn());
    assert(cmd({"stop","playback"}) && !d.frame(id,1,f.block,20));
    assert(!f.meter.peak && !cmd({"app","eyes"}));
    a.nextRoute=Destination::Phone;
    id=f.submit();
    assert(!cmd({"volume","0"}) && !d.displayIntent(id,DisplayIntent::ScreenOff));
    id=f.submit();
    d.link(false);
    d.link(true);
    assert(!d.control(id,Presence::Actuarius,1,{"app","art"}));
    id=f.submit();
    d.mute(true);
    assert(!d.control(id,Presence::Actuarius,1,{"app","art"}));
    std::puts("PASS: mock agent controls, apps, grants, turn binding and replay rejection");
}

int main(int argc, char** argv) {
    if (argc==2 && std::string_view(argv[1])=="--demo") {
        runDemo();
        return 0;
    }
    {
        Preview pair;
        pairingScreen(pair,"192.0.2.1","A27C981E4B",92,true);
        assert(pair.pixels[32][107]==aqua && pair.pixels[176][54]==mint);
        auto file=std::fopen("build/pair-demo.ppm","wb");
        assert(file);
        pair.write(file);
        std::fclose(file);
        pairingScreen(pair,"192.0.2.1","A27C981E4B",0,true);
        for(auto& row:pair.pixels) for(auto pixel:row) assert(!pixel);
    }
    stripChecks();
    controls();
    audioRoutes();
    personalityChecks();
    dailyChecks();
    projections();
    companionChecks();
    bedtime();
    expressions();
    privacy();
    interruption();
    faults();
    Fixture f;
    f.submit();
    for (int i=1;i<=201;++i) f.adapter.step(f.d,20*i);
    assert(f.meter.blocks==150 && !f.meter.peak && f.d.state()==State::Idle);
    Preview screen;
    int index=0;
    for (auto state : {State::Idle,State::Listening,State::Processing,
                       State::Speaking,State::Muted,State::Disconnected}) {
        for (int ms=0;ms<4000;ms+=10) {
            face(screen,state,ms,17000,Mood::Neutral,true);
            face(screen,state,ms,17000);
            for (int x=45;x<195;++x) assert(screen.pixels[166][x]==ink);
        }
        face(screen,state,950,9000);
        const int eyeY = state==State::Disconnected ? 120 : 110;
        assert(screen.pixels[eyeY][81]==aqua && screen.pixels[eyeY][159]==aqua);
        assert(screen.pixels[2][120]==(state==State::Listening ? aqua : rgb(20,115,119)));
        assert(screen.pixels[30][120]==(state==State::Listening ? rose : ink));
        screen.save(index++);
    }
    std::puts("PASS: privacy, playback, companion, daily routines, timers, Actuarius and mock routes");
    std::printf("Host sizes in bytes: Vox %zu (includes Output %zu), Mock %zu, Meter %zu, full preview %zu\n",
                sizeof(Vox),sizeof(Output),sizeof(Mock),sizeof(Meter),sizeof(Preview));
}
