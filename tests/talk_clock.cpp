// Headless Linux regression. Link-time fake clocks, devices and speech;
// actual SessionCore, callback, endpoint and two anonymous Channel pipes.
#include "../sim/talk_input.hpp"
#include "../sim/talk_reply.hpp"
#include "../sim/talk_session.hpp"
#include <cassert>
#include <climits>
#include <cstdio>
#include <optional>
#ifdef NDEBUG
#error Run the clock regression with assertions enabled
#endif

using namespace vox::talk;
static Time boot,awake;
static bool failed=false;
enum class Wait { None, Init, Open, Bind, Status, Receive, CloseMic, Pickup, Prepare,
                  QueueStatus, Enqueue, Unpause };
static Wait stall=Wait::None;
static void waitAt(Wait where) {
    if(where==stall) {
        stall=Wait::None;
        boot+=31s;
    }
}
extern "C" int __wrap_clock_gettime(clockid_t id,timespec* t) {
    assert(id==CLOCK_BOOTTIME);
    if(failed) return -1;
    t->tv_sec=boot.time_since_epoch().count()/1000000000;
    t->tv_nsec=boot.time_since_epoch().count()%1000000000;
    return 0;
}
extern "C" ssize_t __wrap_getrandom(void* out,size_t len,unsigned) {
    waitAt(Wait::Prepare);
    std::memset(out,9,len);
    return len;
}
static unsigned polls=0;
extern "C" ssize_t __real_read(int,void*,size_t);
extern "C" ssize_t __wrap_read(int fd,void* data,size_t n) {
    auto result=__real_read(fd,data,n);
    if(fd==0) { ++polls; waitAt(Wait::Receive); }
    return result;
}

enum class OutputFault { None, Removal, Bind, Status, EmptyVoice, Queue };
static OutputFault fault=OutputFault::None;
static SDL_AudioSpec mic;
static int inputs,unmuted,outs,queued,requests,started,decodes,cleared;
static std::optional<std::chrono::milliseconds> emptyDelay;
static Time emptyAt;
int SDL_InitSubSystem(Uint32 f) { assert(f==SDL_INIT_AUDIO); waitAt(Wait::Init); return 0; }
int SDL_GetNumAudioDevices(int c) { assert(!c); waitAt(Wait::Bind); return 1; }
const char* SDL_GetAudioDeviceName(int i,int c) { assert(i==0 && !c); return "Fixture"; }
SDL_AudioDeviceID SDL_OpenAudioDevice(const char* name,int c,const SDL_AudioSpec* spec,
                                      SDL_AudioSpec*,int) {
    waitAt(Wait::Open);
    if(c) {
        assert(spec->callback==MicBuffer::collect);
        mic=*spec;
        ++inputs;
        return 1;
    }
    assert(name && std::string_view(name)=="Fixture");
    if(fault==OutputFault::Bind) return 0;
    ++outs;
    return 2;
}
void SDL_CloseAudioDevice(SDL_AudioDeviceID id) {
    if(id==1) { mic={}; waitAt(Wait::CloseMic); }
}
SDL_AudioStatus SDL_GetAudioDeviceStatus(SDL_AudioDeviceID id) {
    waitAt(Wait::Status);
    if(id==2 && fault==OutputFault::Status) return SDL_AUDIO_STOPPED;
    if(queued==2) waitAt(Wait::Unpause);
    return id==1 || started ? SDL_AUDIO_PLAYING : SDL_AUDIO_PAUSED;
}
void SDL_LockAudioDevice(SDL_AudioDeviceID) {}
void SDL_UnlockAudioDevice(SDL_AudioDeviceID) {}
void SDL_PauseAudioDevice(SDL_AudioDeviceID id,int pause) {
    if(id==1 && !pause) ++unmuted;
    if(id==2 && !pause) ++started;
}
Uint32 SDL_GetQueuedAudioSize(SDL_AudioDeviceID) {
    waitAt(Wait::QueueStatus);
    if(emptyDelay) {
        assert(started==1 && queued==2 && !mic.callback);
        boot+=*emptyDelay;
        awake+=*emptyDelay;
        emptyDelay.reset();
        emptyAt=boot;
        return 0; // software queue observation only
    }
    return queued*sizeof(vox::Block);
}
int SDL_QueueAudio(SDL_AudioDeviceID id,const void*,Uint32 n) {
    assert(id==2 && n==sizeof(vox::Block));
    if(fault==OutputFault::Queue && queued==1) return -1;
    ++queued;
    waitAt(Wait::Enqueue);
    return 0;
}
void SDL_ClearQueuedAudio(SDL_AudioDeviceID) { ++cleared; }

struct Voice:VoiceWork {
    using VoiceWork::DecodeBudget;
    using VoiceWork::decodeDeadline;
    using VoiceWork::permitted;
    Time decode(std::vector<float> samples,bool) {
        ++decodes;
        assert(samples.size()==320*44);
        return decodeDeadline();
    }
    bool decoded(std::string& value) {
        waitAt(Wait::Pickup);
        value="Synthetic question?";
        return true;
    }
    void say(std::string value,bool) {
        assert(value=="Synthetic response." && permitted());
        ++requests;
    }
    bool spoken(Speech& b) { b.resize(fault==OutputFault::EmptyVoice ? 0 : 2); return true; }
};

struct Trial {
    Voice voice;
    Channel channel;
    SessionCore<Voice,Channel,Independent> session;
    ReplyTexture current;
    int writer,reader;

    explicit Trial(bool loud=false,bool conversation=false):session(voice,channel,Time(100s),conversation) {
        awake=boot=Time(100s);
        inputs=unmuted=outs=queued=requests=started=decodes=cleared=0;
        int a[2],b[2];
        assert(!pipe(a) && !pipe(b));
        assert(dup2(a[0],0)==0 && dup2(b[1],1)==1);
        close(a[0]); close(b[1]);
        writer=a[1]; reader=b[0];
        assert(channel.connect() && Clock::now()==boot);
        if(loud) { session.choose(); session.publicOutput=true; }
        session.consent=true;
    }
    ~Trial() {
        session.stopLocal();
        assert(stall==Wait::None && !session.begin(Clock::now()));
        char extra;
        assert(read(reader,&extra,1)==0); // no extra submissions
        close(reader);
        eof();
        assert(open("/dev/null",O_RDONLY)==0 && open("/dev/null",O_WRONLY)==1);
    }
    void eof() { if(writer>=0) close(writer); writer=-1; }
    void begin() { assert(session.begin(Clock::now()) && session.stage==Stage::Listening); }
    void frame(std::chrono::milliseconds elapsed=0ms) {
        awake+=elapsed;
        boot+=elapsed;
        session.advance(Clock::now(),session.stage);
        current.afterAdvance(session.reply);
    }
    void utter() {
        frame();
        for(int i=0;i<44;++i) {
            vox::CaptureBlock block{};
            if(i<4) for(int j=0;j<320;++j) {
                int sample=std::lround(8000*std::sin(6.283185307179586*j/16));
                block[2*j]=uint8_t(sample);
                block[2*j+1]=uint8_t(uint16_t(sample)>>8);
            }
            mic.callback(mic.userdata,block.data(),int(block.size()));
            frame(20ms);
        }
    }
    void bufferReply(const char* answer="Synthetic response.") {
        assert(session.stage==Stage::Decoding);
        frame();
        assert(session.stage==Stage::Waiting);
        char bytes[4096];
        int n=read(reader,bytes,sizeof bytes);
        assert(n>0);
        auto obj=Json::parse(bytes,bytes+n);
        assert(obj.at("type")=="turn.submit");
        auto reply=Json{{"v","atrium.draft1"},{"type","turn.snapshot"},{"request_id",obj.at("request_id")},
                        {"state","succeeded"},{"reply",answer}}.dump()+'\n';
        assert(write(writer,reply.data(),reply.size())==ssize_t(reply.size()));
    }
};

// Opaque handles only. No surfaces, renderer or display.
struct SDL_Texture { bool released=false; };
void SDL_DestroyTexture(SDL_Texture* p) {
    assert(!p->released);
    p->released=true;
}
static void replyLifetime() {
    auto handle=[](SDL_Texture& t){ return ReplyTexture::Texture(&t,SDL_DestroyTexture); };
    SDL_Texture first,second,redrawn,final;
    {
        Trial t;
        auto& current=t.current;
        t.begin();
        t.utter();
        t.bufferReply("Gallery one.");
        t.frame();
        assert(t.session.reply=="Gallery one.");
        current.retain(handle(first),520,21);
        for(int i=0;i<5;++i) t.frame(100ms);
        t.utter();
        assert(current.pixels.get()==&first);
        t.bufferReply("Gallery two.");
        assert(first.released && !current.pixels && t.session.reply.empty());
        t.frame();
        assert(t.session.reply=="Gallery two." && !current.pixels);
        current.retain(handle(second),520,21);
        t.session.stopLocal();
        t.frame();
        current.event(SDL_KEYDOWN);
        assert(current.pixels.get()==&second);
        current.event(SDL_RENDER_TARGETS_RESET);
        assert(second.released && !current.pixels);
        current.retain(handle(redrawn),520,21);
        current.event(SDL_RENDER_DEVICE_RESET);
        assert(redrawn.released && !current.pixels);
        current.retain(handle(final),512,4096);
        assert(current.pixels.get()==&final && current.w==512 && current.h==4096);
    }
    assert(final.released);
    auto rejected=[&](int w,int h){
        SDL_Texture tmp;
        ReplyTexture current;
        current.retain(handle(tmp),w,h);
        assert(tmp.released && !current.pixels);
    };
    rejected(512,4097);
    rejected(1,2097153);
    rejected(INT_MAX,INT_MAX);
    rejected(0,42);
    rejected(42,0);
    rejected(-1,-1);
}

static void lossAt(bool de,Stage phase,OutputFault error) {
    Trial t(true,true);
    auto& s=t.session;
    s.de=de;
    if(phase!=Stage::Setup) {
        t.begin();
        t.utter();
        t.bufferReply();
        if(phase!=Stage::Waiting) t.frame();
        if(phase==Stage::Speaking) t.frame();
    }
    assert(s.stage==phase);
    const auto before=polls;
    fault=error;
    if(error==OutputFault::Removal) {
        SDL_AudioDeviceEvent lost{};
        lost.type=SDL_AUDIODEVICEREMOVED;
        lost.which=2;
        s.deviceLost(lost);
    } else if(error==OutputFault::Bind) {
        assert(!s.begin(boot));
    } else t.frame();
    fault=OutputFault::None;
    assert(s.stage==Stage::Closed && !s.consent && !s.publicOutput);
    t.frame();
    const bool consumed=phase==Stage::Synthesis || phase==Stage::Speaking;
    // The usual frame poll precedes synthesis pickup or playback. Binding,
    // removal and stopped-device status all cut off before receive.
    assert(polls-before==unsigned(error==OutputFault::EmptyVoice || error==OutputFault::Queue));
    assert(!started && queued==int(error==OutputFault::Queue) && requests==int(consumed));
    assert(s.reply==(consumed ? "Synthetic response." : ""));
    assert(cleared==int(phase!=Stage::Setup));
    const std::string_view reason=s.notice;
    assert(reason.find(de ? "Mikrofon aus." : "Mic off.")!=reason.npos);
    if(error==OutputFault::Removal)
        assert(reason==(de ? "Gerät getrennt. Mikrofon aus. Kein Wechsel und keine Wiederholung." :
                              "Device lost. Mic off. No fallback or replay."));
    else if(error==OutputFault::EmptyVoice)
        assert(reason.find(de ? "Lokale Stimme" : "Local voice")==0);
    else if(error==OutputFault::Queue)
        assert(reason.find(de ? "Wiedergabe unterbrochen" : "Output interrupted")==0);
    else assert(reason.find(de ? "Ausgabe nicht verfügbar" : "Output unavailable")==0);
    assert(s.safetyDetail);
    const std::string_view detail=s.safetyDetail;
    if(phase==Stage::Setup) {
        assert(!inputs && !outs && s.heard.empty());
        assert(detail==(de ? "Kein Text an Relay gesendet." : "No text sent to Relay."));
    } else if(phase==Stage::Waiting) {
        assert(detail==(de ? "Text an Relay abgeschickt. Ausgang unklar. Nicht zurückholbar." :
                             "Text sent to Relay. Outcome unknown. It cannot be recalled."));
    } else {
        assert(detail==(de ? "Bereits gesendete Texte lassen sich nicht zurückholen." :
                             "Previously sent text cannot be recalled."));
    }
}

static void outputLoss() {
    for(bool de:{true,false}) {
        for(auto phase:{Stage::Setup,Stage::Waiting,Stage::Synthesis})
            lossAt(de,phase,OutputFault::Removal);
        lossAt(de,Stage::Setup,OutputFault::Bind);
        lossAt(de,Stage::Waiting,OutputFault::Status);
        lossAt(de,Stage::Synthesis,OutputFault::Status);
        lossAt(de,Stage::Synthesis,OutputFault::EmptyVoice);
        lossAt(de,Stage::Speaking,OutputFault::Queue);
    }
}

enum class Path { BeforeOpen, Callback, Rearm, Buffered, Speaking };
enum class Gap { Awake, Suspended, Both };
static void run(Path path,Gap gap,bool eof) {
    const bool loud=path==Path::Buffered || path==Path::Speaking;
    Trial t(loud);
    auto& s=t.session;
    t.begin();
    if(path==Path::Callback) t.frame();
    if(path==Path::Rearm || loud) {
        t.utter();
        t.bufferReply();
        if(path==Path::Speaking) {
            t.frame(); t.frame();
            assert(s.stage==Stage::Speaking && requests==1 && !queued);
        } else if(path==Path::Rearm) {
            t.frame();
            for(int i=0;i<24;++i) t.frame(20ms);
            assert(s.stage==Stage::Quiet && inputs==1);
        }
    }
    const int oldInputs=inputs,oldRequests=requests;
    const auto oldPolls=polls;
    const bool current=gap==Gap::Awake;
    if(!current) boot+=31s;
    if(gap==Gap::Both) awake+=31s;
    assert((boot<s.limit())==current && (awake<s.limit())==(gap!=Gap::Both));
    if(eof) t.eof();
    if(path==Path::Callback) {
        vox::CaptureBlock block{},read{};
        block.fill(0x5a);
        // Inspect the inert buffer before take(): its own deadline veto
        // must not mask a stale callback copying the marker into staging.
        auto* buffer=static_cast<MicBuffer*>(mic.userdata);
        auto staged=[&] {
            std::array<unsigned char,sizeof(MicBuffer)> bytes;
            std::memcpy(bytes.data(),buffer,bytes.size());
            return std::search(bytes.begin(),bytes.end(),block.begin(),block.end())!=bytes.end();
        };
        assert(!staged());
        mic.callback(mic.userdata,block.data(),int(block.size()));
        assert(staged()==current);
        int accepted=buffer->take(read);
        assert(accepted==(current ? 1 : -1) && (!current || read==block));
    }
    t.frame(20ms);
    const bool rearmed=s.stage==Stage::Listening && path==Path::Rearm;
    if(path==Path::Rearm) t.frame(20ms);
    if(path==Path::Buffered) { t.frame(20ms); t.frame(20ms); }
    const bool admitted=current && !eof;
    assert(inputs-oldInputs==int(admitted && (path==Path::BeforeOpen || path==Path::Rearm)));
    assert(rearmed==(admitted && path==Path::Rearm));
    assert(requests-oldRequests==int(current && path==Path::Buffered));
    assert(queued==2*int(admitted && loud) && started==int(admitted && loud));
    if(path==Path::Buffered) assert(s.reply.empty()!=current);
    if(!current) assert(polls==oldPolls);
    assert((s.stage==Stage::Closed)==!admitted);
    t.eof();
    t.frame(20ms);
    assert(s.stage==Stage::Closed);
}

enum class Cutoff { None, Stop, Idle };
static void spokenRearm(std::chrono::milliseconds delay,Cutoff cut=Cutoff::None) {
    Trial t(true,true);
    auto& s=t.session;
    t.begin();
    t.utter();
    t.bufferReply();
    t.frame(); t.frame(); t.frame();
    assert(s.stage==Stage::Speaking && queued==2 && started==1 && inputs==1);
    const auto deadline=s.limit();
    if(cut==Cutoff::Idle)
        while(deadline-boot>500ms) t.frame(100ms);

    const auto shown=boot+40ms;
    emptyDelay=delay;
    t.frame(40ms);
    assert(!emptyDelay && emptyAt==shown+delay && s.limit()==deadline);
    if(delay==120ms) {
        assert(s.stage==Stage::Closed && inputs==1);
        return;
    }
    assert(s.stage==Stage::Quiet);
    if(cut==Cutoff::Idle) {
        assert(deadline==emptyAt+400ms);
        for(int i=0;i<4;++i) t.frame(100ms);
        assert(boot==deadline && s.stage==Stage::Closed && inputs==1);
        return;
    }
    for(int i=0;i<24;++i) t.frame(20ms);
    t.frame(19ms);
    assert(boot==emptyAt+499ms && s.stage==Stage::Quiet && inputs==1);
    if(cut==Cutoff::Stop) s.stopLocal();
    t.frame(1ms);
    const bool stopped=cut==Cutoff::Stop;
    assert(boot==emptyAt+500ms && s.stage==(stopped ? Stage::Closed : Stage::Listening));
    assert(inputs==1 && unmuted==1); // only Quiet was presented
    t.frame(1ms); // first subsequent frame presenting the new state
    assert(inputs==(stopped ? 1 : 2) && unmuted==inputs);
}

static void midCall() {
    for(auto at:{Wait::Init,Wait::Open,Wait::CloseMic,Wait::Pickup,Wait::Prepare}) {
        Trial t;
        t.begin();
        stall=at;
        if(at==Wait::Init || at==Wait::Open) {
            t.frame();
            assert(inputs==int(at==Wait::Open) && !unmuted);
        } else {
            t.utter();
            t.frame();
            assert(decodes==int(at!=Wait::CloseMic));
        }
        assert(t.session.stage==Stage::Closed);
    }
    for(auto at:{Wait::Bind,Wait::Open}) {
        Trial t(true);
        stall=at;
        assert(!t.session.begin(boot) && t.session.stage==Stage::Closed);
        assert(outs==int(at==Wait::Open) && !inputs && !started);
    }
    for(auto at:{Wait::Status,Wait::Receive,Wait::QueueStatus,Wait::Enqueue,Wait::Unpause}) {
        Trial t(true);
        t.begin();
        t.utter();
        t.bufferReply();
        const auto before=polls;
        if(at==Wait::Status || at==Wait::Receive) {
            stall=at;
            t.frame();
            assert(!requests && polls-before==unsigned(at==Wait::Receive));
            assert(t.session.reply.empty()==(at==Wait::Status));
        } else {
            t.frame(); t.frame();
            assert(t.session.stage==Stage::Speaking);
            stall=at;
            t.frame();
        }
        assert(t.session.stage==Stage::Closed && !started && cleared==1);
        assert(queued==(at==Wait::Unpause ? 2 : int(at==Wait::Enqueue)));
    }
}

static void bounds() {
    boot=Time(100s);
    Time ready;
    for(auto bad:{"100000000000","100000000000:boot1","boot1:1x","boot1:+1","boot1:01",
                  "boot1:100000000001","boot1:70000000000","boot1:9223372036854775808"})
        assert(!readiness(bad,ready));
    assert(readiness("boot1:70000000001",ready) && ready+30s==boot+1ns);
    for(auto elapsed:{119ms,120ms}) {
        Trial t;
        t.begin();
        boot+=elapsed;
        t.frame();
        assert(inputs==int(elapsed==119ms));
    }
    {
        Trial t;
        t.begin();
        t.utter();
        t.bufferReply();
        t.frame();
        for(int i=0;i<25;++i) t.frame(20ms);
        // Keep renewing from actual submits, not just fresh UI frames.
        while(boot<Time(380s)) {
            for(int i=0;i<250;++i) t.frame(100ms);
            t.utter();
            t.bufferReply();
            t.frame();
            for(int i=0;i<25;++i) t.frame(20ms);
        }
        assert(t.session.limit()==Time(400s));
        while(boot+100ms<Time(400s)) t.frame(100ms);
        boot=Time(400s);
        const auto before=polls;
        t.frame();
        assert(t.session.stage==Stage::Closed && polls==before);
    }
    Voice voice;
    voice.present(boot+20s);
    auto by=voice.decodeDeadline();
    Voice::DecodeBudget window{voice,by};
    boot+=12s-1ns;
    assert(!window.expired());
    boot+=1ns;
    assert(window.expired());
    boot+=8s;
    assert(!voice.permitted());
}

static void clockFailure() {
    Trial t;
    t.begin();
    t.frame();
    failed=true;
    assert(t.voice.decodeDeadline()==Time{});
    failed=false; // no revival, including repeated failed paint stamps
    const auto invalid=Clock::now();
    assert(invalid==Time::max() && !freshFrame(invalid,Clock::now()));
    assert(!t.voice.permitted());
    vox::CaptureBlock block{};
    mic.callback(mic.userdata,block.data(),int(block.size()));
    assert(static_cast<MicBuffer*>(mic.userdata)->take(block)<0);
    const auto before=polls;
    t.frame(); t.frame();
    assert(polls==before && t.session.stage==Stage::Closed);
}

// The fixed setup is neither a scalable logical surface nor a subset of
// a larger rendering target. Do not initialize SDL for these samples.
static CanvasMapping mapping;
static bool outputError=false,clipped=false;
void SDL_GetWindowSize(SDL_Window*,int* w,int* h) {
    *w=mapping.clientW; *h=mapping.clientH;
}
int SDL_GetRendererOutputSize(SDL_Renderer*,int* w,int* h) {
    *w=mapping.outputW; *h=mapping.outputH;
    return outputError ? -1 : 0;
}
SDL_Texture* SDL_GetRenderTarget(SDL_Renderer*) { return nullptr; }
SDL_bool SDL_RenderIsClipEnabled(SDL_Renderer*) { return clipped ? SDL_TRUE : SDL_FALSE; }
void SDL_RenderGetViewport(SDL_Renderer*,SDL_Rect* area) { *area=mapping.viewport; }
void SDL_RenderGetScale(SDL_Renderer*,float* x,float* y) { *x=mapping.scaleX; *y=mapping.scaleY; }
void SDL_RenderGetLogicalSize(SDL_Renderer*,int* w,int* h) {
    *w=mapping.logicalW; *h=mapping.logicalH;
}
static void canvasBounds() {
    auto fits=[] { return completeCanvas(nullptr,nullptr); };
    auto size=[](int w,int h) { return CanvasMapping{w,h,w,h,{0,0,w,h},1,1,0,0}; };
    const auto full=size(960,640);
    for(auto bounds:{CanvasMapping{},size(360,320),size(960,500),size(959,640),size(960,639)}) {
        mapping=bounds;
        assert(!fits());
    }
    mapping=size(1024,768); assert(fits());
    mapping=full; assert(fits());
    outputError=true; assert(!fits()); outputError=false;
    clipped=true; assert(!fits()); clipped=false;
    mapping.clientW+=1; assert(!fits());
    mapping=full; mapping.outputH+=1; assert(!fits());
    mapping=full; mapping.viewport.x=-1; assert(!fits());
    mapping=full; mapping.viewport.y=1; assert(!fits());
    mapping=full; mapping.viewport.w--; assert(!fits());
    mapping=full; mapping.viewport.h--; assert(!fits());
    mapping=full; mapping.scaleX=0; assert(!fits());
    mapping=full; mapping.scaleY=2; assert(!fits());
    mapping=full; mapping.logicalW=960; mapping.logicalH=640; assert(!fits());
    mapping=full; assert(fits());
}

// The global snapshot can already be clear on both edges of a modified
// click. Supply it independently of the ordered SDL key events.
static void setupClicks() {
    Pointer p;
    auto key=[&](Uint32 type,SDL_Keymod mod,bool repeat=false) {
        SDL_KeyboardEvent e{};
        e.type=type;
        e.keysym.mod=mod;
        e.repeat=repeat;
        p.key(e);
    };
    for(auto a:{Language,Consent,Conversation,Destination,Public,Start,Stop,Mute,Exit}) {
        const bool safety=a==Stop || a==Mute || a==Exit;
        auto down=[&](SDL_Keymod mod=KMOD_NONE) { assert(!p.edge(a,true,mod)); };
        auto up=[&](SDL_Keymod mod=KMOD_NONE) { return p.edge(a,false,mod); };
        for(auto mod:{KMOD_LCTRL,KMOD_RALT,KMOD_LGUI,KMOD_MODE}) {
            key(SDL_KEYDOWN,mod);
            p.cancel(); // Resize and repaint with key still held.
            down();
            key(SDL_KEYUP,KMOD_NONE);
            assert(up()==safety);
            down();
            key(SDL_KEYDOWN,mod);
            key(SDL_KEYUP,KMOD_NONE);
            assert(up()==safety);
            down();
            key(SDL_KEYDOWN,mod,true);
            key(SDL_KEYUP,KMOD_NONE);
            assert(up()==safety);
            down(mod);
            assert(up()==safety);
            down();
            assert(up(mod)==safety);
            down();
            assert(up() && !up());
        }
        key(SDL_KEYDOWN,KMOD_LSHIFT);
        down(KMOD_LSHIFT);
        assert(up(KMOD_LSHIFT));
        key(SDL_KEYUP,KMOD_NONE);
        down();
        p.cancel();
        assert(!up());
    }
}

int main() {
    replyLifetime();
    std::fprintf(stderr,"PASS: current reply replacement, Stop, reset, teardown and pixel cap\n");
    canvasBounds();
    std::fprintf(stderr,"PASS: complete canvas, client, output, viewport, clip and scale checks\n");
    setupClicks();
    std::fprintf(stderr,"PASS: ordered and current modifiers, resize, plain recovery, Shift and safety clicks\n");
    for(auto gap:{Gap::Awake,Gap::Suspended,Gap::Both})
        for(bool eof:{false,true})
            for(Path p:{Path::BeforeOpen,Path::Callback,Path::Rearm,Path::Buffered,Path::Speaking})
                run(p,gap,eof);
    outputLoss();
    std::fprintf(stderr,"PASS: DE/EN output loss before submission, unread and consumed replies, no extra poll\n");
    spokenRearm(0ms);
    spokenRearm(60ms);
    spokenRearm(60ms,Cutoff::Stop);
    spokenRearm(60ms,Cutoff::Idle);
    spokenRearm(120ms);
    std::fprintf(stderr,"PASS: spoken rearm after observed empty, fresh indication, Stop and earlier bounds\n");
    midCall();
    bounds();
    clockFailure();
    std::fprintf(stderr,"PASS: 30 suspend/awake cases, mid-call cutoffs, launch, deadlines and clock failure\n");
}
