#include "../firmware/communication/mock.hpp"
#include "../firmware/display/face.hpp"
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
    for (auto route : {Destination::Phone, Destination::PC, Destination::VisusPreview}) {
        a.nextRoute = route;
        a.nextBot = Presence::Planner;
        auto id = f.submit();
        assert(d.bot()==Presence::Planner && d.route()==route && d.silentReaction());
        assert((route==Destination::Phone ? a.phone : route==Destination::PC ? a.pc : a.visusPreview)==id);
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

// Optional contact-free animation export, using the same loop and renderer.
void demo() {
    Fixture f;
    Preview screen;
    for (int ms=0;ms<30000;ms+=20) {
        switch (ms) {
        case 1200: f.d.talk(true); break;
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
        }
        f.adapter.step(f.d,ms);
        if (ms%100==0) {
            render(screen,f.d,ms,f.meter.peak);
            screen.write(stdout);
        }
    }
}

int main(int argc, char** argv) {
    if (argc==2 && std::string_view(argv[1])=="--demo") {
        demo();
        return 0;
    }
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
}
