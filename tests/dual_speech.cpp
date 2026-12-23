// Matched synthetic aperture trial. No files except a local recognizer model.
#include "synthetic_speech.hpp"
#include "whisper_cpu.hpp"
#include "german_score.hpp"
#include "../firmware/communication/mock.hpp"
#include "../firmware/audio/activity16.hpp"
#include <random>
#include <memory>

using namespace vox;
using namespace synthetic;

struct DecodedInput final : CapturePort {
    std::vector<float> audio;
    bool allowed() const override { return true; }
    bool begin() override { return audio.empty(); }
    bool frame(uint32_t n,const CaptureBlock& b) override {
        assert(n*320==audio.size());
        for(unsigned i=0;i<640;i+=2) {
            int v=b[i]+256*b[i+1];
            audio.push_back((v>=32768 ? v-65536 : v)/32768.f);
        }
        return true;
    }
    bool finish(uint32_t n) override { return n*320==audio.size(); }
    void abort() override { audio.clear(); }
};

struct Scene {
    const char* name;
    int delay,hiss,interference;
};
constexpr Scene scenes[]={{"clean",0,0,0},{"left",2,550,0},
                          {"right",-2,950,0},{"competing",1,300,1200}};

struct Trial {
    std::vector<int> reference;
    std::vector<Stereo16Bus> input;
    explicit Trial(const Clip& speech,Scene s) {
        reference.resize((speech.size()+65)*320);
        int i=10*320;
        for(auto& frame:speech) for(int x:frame) reference[i++]=x/2;
        input.resize(reference.size()/320);
        std::mt19937 rng(417);
        auto noise=[&](int scale) { return (int(rng()%65535)-32767)*scale/32768; };
        std::vector<int> other(reference.size()+4);
        for(int& x:other) x=noise(s.interference);
        // Same desired source, independent sensor hiss, one spatially
        // coherent broadband interferer arriving two samples earlier at R.
        for(int t=0;t<int(reference.size());++t) for(int side=0;side<2;++side) {
            int j=t-side*s.delay;
            int x=j>=0 && j<int(reference.size()) ? reference[j] : 0;
            x+=noise(s.hiss)+other[t+2*side];
            input[t/320][t%320][side]=uint32_t(x)<<16;
        }
    }
};

struct Measure final : CapturePort {
    DecodedInput out;
    Activity16 gate{out};
    const Trial& trial;
    int offset;
    double error=0,signal=0;
    explicit Measure(const Trial& t,int shift):trial(t),offset(shift) {}
    bool allowed() const override { return true; }
    bool begin() override { return gate.begin(); }
    bool frame(uint32_t n,const CaptureBlock& b) override {
        for(int i=0;i<320;++i) {
            int j=int(n)*320+i-offset;
            if(j<0 || j>=int(trial.reference.size())) continue;
            int x=b[2*i]+256*b[2*i+1];
            double y=trial.reference[j],e=(x>=32768 ? x-65536 : x)-y;
            error+=e*e;
            signal+=y*y;
        }
        return gate.frame(n,b);
    }
    bool finish(uint32_t n) override { return gate.finish(n); }
    void abort() override { gate.abort(); }
};

// Test-only, noncausal oracle: classify blocks by the known clean
// reference energy, never by words or the recognizer result. Separately
// count what a causal first-difference veto could retain on the raw bus.
struct Steering {
    struct Counts {
        unsigned total=0,aligned=0,wrong=0,kept=0,keptWrong=0;
        void show(const char* label) const {
            std::printf(" %s=%u aligned=%u wrong=%u retained=%u wrong=%u",
                        label,total,aligned,wrong,kept,keptWrong);
        }
    } weak,active;
    void observe(const Trial& t,unsigned n,Dual16::Estimate e,int lag) {
        int64_t clean=0,power=0,difference=0;
        for(unsigned i=0;i<320;++i) {
            int64_t target=t.reference[n*320+i];
            clean+=target*target;
            for(unsigned s=0;s<2;++s) {
                int64_t x=slot16(t.input[n][i][s]);
                power+=x*x;
                if(i) {
                    int64_t d=x-slot16(t.input[n][i-1][s]);
                    difference+=d*d;
                }
            }
        }
        Counts& group=clean>=320*160*160 ? active : weak;
        ++group.total;
        if(e.path!=Dual16::Path::Aligned) return;
        ++group.aligned;
        group.wrong+=e.delay!=lag;
        if(difference<power) {
            ++group.kept;
            group.keptWrong+=e.delay!=lag;
        }
    }
};

static void compare(Recognizer* stt,const char* lang,const char* prompt) {
    auto clip=synth(lang,155,prompt);
    auto target=words(prompt);
    for(auto scene:scenes) {
        Trial trial(clip,scene);
        std::printf("%s %s words=%zu",lang,scene.name,target.size());
        for(int mode=0;mode<3;++mode) {
            Measure port(trial,mode==2 ? Dual16::latency : mode*scene.delay);
            Dual16 pair({60,0,4096,false,true});
            Capture16 single(port,mode==1 ? MicSlot::Right : MicSlot::Left),both(port,pair);
            auto& mic=mode==2 ? both : single;
            Mock relay;
            Meter sink;
            Vox device(relay,sink,&mic);
            device.link(true);
            device.mute(false);
            device.talk(true);
            auto token=mic.press();
            assert(device.indicator(token,true));
            unsigned onset=0,end=0;
            Steering results;
            for(unsigned n=0;n<trial.input.size();++n) {
                assert(device.micFrame(token,n,trial.input[n]));
                if(mode==2) results.observe(trial,n,pair.last(),scene.delay);
                if(!onset && port.gate.sending()) onset=n+1;
                if(port.gate.quietBlocks()>=40) { end=n+1; break; }
            }
            device.talk(false);
            double snr=port.error ? 10*std::log10(port.signal/port.error) : INFINITY;
            std::printf(" %c:%u-%u %.2fdB","LRP"[mode],onset,end,snr);
            if(stt) {
                auto decoded=end ? words(stt->decode(port.out.audio,lang,true)) : Words{};
                std::printf(" edits=%zu",edits(target,decoded));
            }
            if(mode==2) {
                results.active.show("active");
                results.weak.show("weak");
            }
        }
        std::puts("");
        std::fflush(stdout);
    }
}

int main(int argc,char** argv) {
    assert(argc==2);
    init();
    std::unique_ptr<Recognizer> stt;
    if(std::string_view(argv[1])!="--signal-only") stt=std::make_unique<Recognizer>(argv[1]);
    compare(stt.get(),"de","Wie wird das Wetter heute?");
    compare(stt.get(),"de","Wann kommt der nächste Zug am Bahnhof an?");
    compare(stt.get(),"en","What is the weather today?");
    compare(stt.get(),"en","How long does it take to bake a loaf of bread?");
    espeak_Terminate();
}
