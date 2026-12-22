#define SDL_MAIN_HANDLED
#include "../sim/virtual_panel.hpp"
#include "projected.hpp"

using namespace vox;
using namespace vox::sim;

// Independent expected layout, including literal punctuation and diacritics.
// Compare every foreground/background pixel in and beside the answer area.
static void verify(SDL_Renderer* renderer,const char* first,const char* second="") {
    SDL_Rect area{434,246,446,68};
    using Image=std::array<uint32_t,446*68>;
    Image actual{},expected{};
    assert(SDL_RenderReadPixels(renderer,&area,SDL_PIXELFORMAT_RGB888,
                                actual.data(),446*4)==0);
    for(int y=0;y<68;++y) for(int x=0;x<446;++x)
        expected[y*446+x]=x<414 ? 0x151f36 : 0x0a0e1f;
    const uint8_t amp[]={54,73,85,34,80},left[]={8,20,34,65,0},right[]={0,65,34,20,8};
    for(int row=0;row<2;++row) {
        const char* line=row ? second : first;
        for(int i=0;line[i];++i) {
            char c=line[i];
            if(c==' ') continue;
            int x=20+i*12,y=8+row*22;
            auto dot=[&](int a,int b) {
                for(int j=0;j<2;++j) for(int k=0;k<2;++k)
                    expected.at((y+b*2+j)*446+x+a*2+k)=0xe6edf9;
            };
            if(c=='.') { dot(0,6); continue; }
            if(c=='u' || c=='o') { dot(1,-2); dot(3,-2); c=c=='u' ? 'U' : 'O'; } // ü or ö
            auto glyph=c=='&' ? amp : c=='<' ? left : c=='>' ? right : letters[c-'A'];
            for(int a=0;a<5;++a) for(int b=0;b<7;++b)
                if(glyph[a]&(1<<b)) dot(a,b);
        }
    }
    for(size_t i=0;i<actual.size();++i) assert((actual[i]&0xffffff)==expected[i]);
}

static void checkTargets(const Panel& panel,const VirtualVox& app) {
    // The main panel, silence examples and illustration reuse coordinates.
    // Enabled targets must fit with room for their focus borders.
    for(unsigned n=0;n<Panel::None;++n) if(panel.enabled(Panel::Control(n),app)) {
        const auto& rect=Panel::buttons[n];
        assert(rect.x>=4 && rect.y>=4 && rect.x+rect.w<=876 && rect.y+rect.h<=556);
        assert(rect.w>=32 && rect.h>=30);
        for(int x:{rect.x,rect.x+rect.w/2,rect.x+rect.w-1})
            for(int y:{rect.y,rect.y+rect.h/2,rect.y+rect.h-1})
                assert(panel.hit(x,y,app)==Panel::Control(n));
        for(unsigned m=0;m<n;++m) if(panel.enabled(Panel::Control(m),app))
            assert(!SDL_HasIntersection(&rect,&Panel::buttons[m]));
    }
}

enum class Recovery { None, Disconnect, Gap, Overflow };
static void exercise(SDL_Window* window,Panel& panel,Recovery recovery,const char* state,const char* label) {
    synthetic::Projection peer;
    peer.prepare(german);
    VirtualVox app(peer);
    assert(app.select(VirtualVox::Out::Text) && app.begin(0));
    uint32_t now=0;
    auto present=[&](const char* line=nullptr,const char* next="") {
        assert(panel.draw(window,app,peer,now));
        if(line) verify(panel.renderer,line,next);
        SDL_RenderPresent(panel.renderer);
        if(app.epoch()) assert(app.visible(app.epoch(),now));
        SDL_PumpEvents();
    };
    for(;now<8000 && (!app.text() || app.text()->provisional().empty());now+=20) {
        present();
        app.tick(now);
    }
    assert(app.text() && app.waiting() && !app.epoch());
    present("ANZEIGE WIRD GEPRUEFT.");
    auto late=peer.text("example-01",false);
    late["sequence"]=2;
    auto snapshot=peer.text("example-01",true);
    if(label) snapshot.erase("reply");
    snapshot["state"]=state;
    if(recovery!=Recovery::None) {
        if(recovery==Recovery::Disconnect) app.reconnect();
        else {
            if(recovery==Recovery::Overflow) {
                auto fill=late;
                fill["text"]=std::string(8192-app.text()->provisional().size(),'p');
                assert(app.receiveText(fill));
            }
            auto damaged=late;
            damaged["sequence"]=3;
            assert(!app.receiveText(damaged));
        }
        assert(!app.active() && !app.epoch() && app.text()->snapshotRequests()==1);
        assert(app.text()->lastRequest().at("type")=="turn.get" && !app.receiveText(late));
        auto running=snapshot;
        running.erase("reply");
        running["state"]="running";
        assert(!app.receiveText(running) && app.waiting());
        present("...");
    }
    assert(app.receiveText(snapshot));
    app.tick(now+20);
    assert(!app.waiting() && !app.active() && app.text()->submissions()==1);
    assert(app.text()->finalSnapshot()==snapshot);
    auto settled=[&] {
        if(label) present(label);
        else present("PRuFE DIE ANZEIGE & <OK>","ZUERST. LICHT BLEIBT AUS.");
    };
    settled();
    assert(!app.receiveText(late) && !app.receiveText(peer.text("example-01",true)));
    app.reconnect();
    app.tick(now+30000);
    settled();
    assert(app.text()->snapshotRequests()==unsigned(recovery!=Recovery::None));
    assert(!app.active() && !app.epoch() && peer.answer.empty() && !app.view().pending());
    assert(!app.synthesizedReply());
    assert(!app.sink().blocks && !app.sink(true).blocks);
}

static void guided(SDL_Window* window,Panel& panel,bool de,bool weather=false) {
    FixturePeer peer;
    VirtualVox app(peer);
    assert(app.select(VirtualVox::Out::Text));
    uint32_t now=0;
    auto draw=[&] {
        assert(panel.draw(window,app,peer,now));
        if(app.epoch()) {
            SDL_RenderPresent(panel.renderer);
            assert(app.visible(app.epoch(),now));
        }
    };
    auto advance=[&] {
        draw();
        now+=20;
        app.tick(now);
    };
    auto mask=[&](int x,int y,unsigned ink,int width=240) {
        SDL_Rect area{x,y,width,14};
        std::vector<uint32_t> image(width*14);
        assert(SDL_RenderReadPixels(panel.renderer,&area,SDL_PIXELFORMAT_RGB888,image.data(),width*4)==0);
        for(auto& pixel:image) pixel=(pixel&0xffffff)==ink;
        return image;
    };
    if(weather) {
        assert(app.silence(VirtualVox::Quiet::Ambiguous,de) && app.begin(now));
        while(app.active() && now<6000) advance();
        assert(app.canCompare() && panel.enabled(Panel::Weather,app));
        checkTargets(panel,app);
        panel.cursor=Panel::Ambiguous;
        panel.navigate(app,true);
        assert(panel.cursor==Panel::Weather);
        assert(app.compareWeather() && !app.active() && !panel.enabled(Panel::Weather,app));
        panel.navigating=false;
        panel.cursor=Panel::None;
    } else assert(app.scenario(true,de));
    auto base=now;
    assert(app.begin(now));
    while(app.active() && now-base<8000) advance();
    assert(app.followReady());
    draw();
    if(weather) verify(panel.renderer,de ? "HEUTE SIND ES ZWoLF GRAD." : "TODAY IS SUNNY.");
    else verify(panel.renderer,de ? "ER LIEGT AM SEE." : "IT IS BY THE LAKE.");
    auto prior=mask(454,254,Panel::white,300);
    // The full question promised before opting in must be the one
    // displayed after opt-in, including the last question mark.
    int width=int(app.nextQuestion().size())*12;
    assert(526+width<=848);
    auto next=mask(526,164,Panel::mint,width);
    assert(std::count(next.begin(),next.end(),1)>0);
    assert(!app.active() && !app.epoch() && app.audio().submissions==1);
    assert(app.begin(now));
    while((!app.text() || app.text()->provisional().empty()) && now-base<16000) advance();
    draw();
    assert(mask(538,164,Panel::mint,300)==prior);
    assert(mask(454,139,Panel::white,width)==next);
    if(weather) verify(panel.renderer,de ? "MORGEN" : "TOMORROW");
    else verify(panel.renderer,de ? "EIN FUCHS" : "A FOX");
    app.reconnect();
    while(app.waiting() && now-base<18000) advance();
    draw();
    assert(app.finishedGuide() && mask(538,164,Panel::mint,300)==prior);
    if(weather) verify(panel.renderer,de ? "MORGEN WERDEN ES ACHT GRAD." : "TOMORROW WILL BE CLOUDY.");
    else verify(panel.renderer,de ? "EIN FUCHS BRACHTE IHN ZUM SEE." : "A FOX LEFT IT BY THE LAKE.");
    checkTargets(panel,app);
    assert(panel.hit(760,225,app)==Panel::Clear && app.clearView());
    draw();
    assert(!app.text() && app.priorAnswer().empty() && !app.active());
    if(weather) {
        assert(app.silenceCase()==VirtualVox::Quiet::Ambiguous && panel.hit(760,225,app)==Panel::Ambiguous);
    } else {
        verify(panel.renderer,"START RUNS ONE SAMPLE. THE","REPLY IS TEXT ONLY.");
        app.mute();
        draw();
        verify(panel.renderer,"MUTED. START IS OFF.");
        app.mute();
        assert(app.select(VirtualVox::Out::Vox));
        draw();
        verify(panel.renderer,"START RUNS ONE SAMPLE.");
        auto empty=mask(454,164,Panel::mint,380);
        assert(!std::count(empty.begin(),empty.end(),1) && panel.hit(760,225,app)==Panel::None);
    }
}

static void navigation(Panel& panel) {
    FixturePeer peer;
    VirtualVox app(peer);
    auto visit=[&] {
        checkTargets(panel,app);
        std::array<bool,Panel::None> visited{};
        panel.cursor=Panel::None;
        panel.navigate(app,true);
        auto first=panel.cursor;
        assert(first==(panel.examples ? Panel::Advance : app.active() ? Panel::Stop : Panel::Single));
        do {
            auto item=panel.cursor;
            assert(panel.enabled(item,app) && !visited.at(item));
            visited.at(item)=true;
            panel.navigate(app,true);
            auto next=panel.cursor;
            panel.navigate(app,false);
            assert(panel.cursor==item);
            panel.navigate(app,true);
            assert(panel.cursor==next);
        } while(panel.cursor!=first);
        for(unsigned n=0;n<Panel::None;++n)
            assert(visited[n]==panel.enabled(Panel::Control(n),app));
        return visited;
    };
    assert(app.scenario(false,true));
    auto single=visit();
    panel.cursor=Panel::Silence;
    panel.navigate(app,true);
    assert(panel.cursor==Panel::Examples);
    panel.navigate(app,true);
    assert(panel.cursor==Panel::DE);
    assert(!single[Panel::UndoOnce] && app.select(VirtualVox::Out::Text,true));
    assert(visit()[Panel::UndoOnce] && panel.hit(782,455,app)==Panel::UndoOnce);
    assert(app.undoOnce() && panel.hit(782,455,app)==Panel::None);
    panel.examples=true;
    auto modal=visit();
    assert(modal[Panel::Back] && modal[Panel::Cycle] && !modal[Panel::Start]);
    panel.cursor=Panel::Advance;
    panel.navigate(app,false);
    assert(panel.cursor==Panel::Cycle);
    panel.navigate(app,true);
    assert(panel.cursor==Panel::Advance);
    panel.navigate(app,true);
    assert(panel.cursor==Panel::Back);
    panel.examples=false;
    assert(single[Panel::Start] && !single[Panel::Stop] && !single[Panel::Link] && !single[Panel::Thanks]);
    app.mute();
    assert(!visit()[Panel::Start]);
    app.mute();
    assert(app.select(VirtualVox::Out::Headphones));
    assert(app.silence(VirtualVox::Quiet::Thanks,false));
    auto quiet=visit();
    assert(quiet[Panel::Link] && quiet[Panel::Thanks] && quiet[Panel::Ambiguous]);
    assert(!app.active() && !app.epoch() && !app.audio().submissions);
    assert(app.begin(0));
    auto live=visit();
    assert(live[Panel::Stop] && !live[Panel::Start] && !live[Panel::Thanks] && !live[Panel::Guided]);
    assert(!live[Panel::UndoOnce]);
    app.stop();
    panel.navigating=false;
    panel.cursor=Panel::None;
}

int main() try {
    SDL_SetMainReady();
    auto failure=[](const char* reason) {
        std::fprintf(stderr,"Virtual Vox pixel check: %s\n",reason);
        SDL_Quit();
        return 1;
    };
    // The walkthrough explicitly requests its private X11 display.
    // A standalone pixel check needs no desktop or sound device.
    if(SDL_setenv("SDL_AUDIODRIVER","dummy",1) ||
       SDL_setenv("SDL_VIDEODRIVER","dummy",0) || SDL_Init(SDL_INIT_VIDEO)!=0)
        return failure("video unavailable. Check SDL2 dummy video support.");
    auto window=SDL_CreateWindow("Synthetic text check",0,0,880,560,0);
    if(!window) return failure("could not create the test window.");
    auto renderer=SDL_CreateRenderer(window,-1,SDL_RENDERER_SOFTWARE);
    if(!renderer) return failure("software rendering unavailable.");
    auto texture=SDL_CreateTexture(renderer,SDL_PIXELFORMAT_RGB565,SDL_TEXTUREACCESS_STREAMING,240,240);
    if(!texture) return failure("could not create the test texture.");
    if(!prepareVoices()) { SDL_Quit(); return 1; }
    Panel panel{renderer,texture};
    navigation(panel);
    {
        FixturePeer peer;
        VirtualVox app(peer);
        // No usable question: the old preview cannot grant a turn.
        assert(panel.draw(window,app,peer,0));
        assert(panel.lastTitle=="Virtual Vox | Unavailable | Offline | SAMPLE FAILED");
        verify(renderer,"SAMPLE FAILED. START IS OFF.");
        assert(!panel.enabled(Panel::Start,app) && panel.hit(115,515,app)==Panel::None);
        app.mute();
        assert(panel.draw(window,app,peer,0));
        assert(panel.lastTitle=="Virtual Vox | Muted | Offline | SAMPLE FAILED");
        assert(app.scenario(false,true) && !panel.enabled(Panel::Start,app));
        app.mute();
        assert(panel.enabled(Panel::Start,app) && !app.active());
        panel.navigating=true;
        panel.cursor=panel.hover=Panel::Single;
        assert(panel.draw(window,app,peer,0));
        SDL_Rect edge{26,38,6,1};
        uint32_t line[6]{};
        assert(SDL_RenderReadPixels(renderer,&edge,SDL_PIXELFORMAT_RGB888,line,sizeof line)==0);
        for(unsigned n=0;n<6;++n)
            assert((line[n]&0xffffff)==(n==2 || n==3 ? 0x091525u : Panel::white));
        panel.navigating=false;
        panel.cursor=panel.hover=Panel::None;
    }
    {
        FixturePeer peer;
        VirtualVox app(peer);
        const char* results[]={"PRuFE DIE ANZEIGE & <OK>","INTERRUPTED","CANCELLED","FAILED"};
        panel.examples=true;
        for(unsigned n=0;n<std::size(results);++n) {
            panel.ending=n;
            for(panel.step=0;panel.step<3;++panel.step) {
                assert(panel.draw(window,app,peer,0));
                if(panel.step==0) verify(renderer,"ANZEIGE WIRD GEPRUEFT.");
                else if(panel.step==1) verify(renderer,"...");
                else verify(renderer,results[n],n ? "" : "ZUERST. LICHT BLEIBT AUS.");
                assert(!app.active() && !app.epoch() && !app.audio().submissions && !app.text());
                assert(peer.answer.empty() && !app.sink().blocks && !app.sink(true).blocks);
                assert(!app.synthesizedReply());
            }
        }
        panel.examples=false;
    }
    guided(window,panel,true);
    guided(window,panel,false);
    guided(window,panel,true,true);
    guided(window,panel,false,true);
    for(auto recover:{Recovery::None,Recovery::Disconnect,Recovery::Gap,Recovery::Overflow}) {
        exercise(window,panel,recover,"succeeded",nullptr);
        exercise(window,panel,recover,"cancelled","CANCELLED");
        exercise(window,panel,recover,"interrupted","INTERRUPTED");
        exercise(window,panel,recover,"failed","FAILED");
    }
    espeak_Terminate();
    SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    std::puts("PASS: fixed T1 draft, literal wrapped final pixels, recovery, no reply synthesis or replay");
} catch(const SampleFailure&) {
    espeak_Terminate();
    SDL_Quit();
    return SampleFailure::report();
}
