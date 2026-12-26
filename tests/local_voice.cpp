#include "../sim/talk_audio.hpp"
#include <thread>
#include <sys/stat.h>
using namespace vox::talk;

static void callback() {
    MicBuffer gate;
    vox::CaptureBlock block{};
    std::array<Uint8,1024> bytes{};
    auto publish=[&] { gate.present(Clock::now()+1s); };
    auto send=[&] { MicBuffer::collect(&gate,bytes.data(),bytes.size()); };
    send(); // no indicator
    publish();
    assert(gate.take(block)<0);
    gate.reset();
    publish();
    size_t read=0,written=0;
    // Five real callback sizes yield eight detector blocks, with no
    // duplicated or lost bytes at the 32 ms / 20 ms boundary.
    for(unsigned n=0;n<50;++n) {
        for(auto& b:bytes) b=Uint8(written++%251);
        send();
        int state;
        while((state=gate.take(block))==1)
            for(auto b:block) assert(b==Uint8(read++%251));
        assert(state==0);
    }
    assert(read==written && read==80*640);
    send();
    gate.present(Clock::now());
    publish();
    assert(gate.take(block)<0);
    gate.reset();
    publish();
    for(int n=0;n<5;++n) send();
    assert(gate.take(block)<0);
    gate.reset();
    publish();
    MicBuffer::collect(&gate,bytes.data(),511);
    assert(gate.take(block)<0);
    gate.reset();
    publish();
    assert(gate.take(block)==0);
    bytes.fill(42);
    send();
    assert(gate.take(block)==1);
    for(auto b:block) assert(b==42);
    std::puts("PASS: SDL callback framing, stale indicator, overrun and reset");
}

int main(int argc,char** argv) try {
    assert(argc==2);
    // SDL disk driver's virtual input. Only fixed generated speech to
    // an anonymous test pipe; never read or write an audio file.
    struct Prompt { const char *flag,*lang,*line; };
    for(auto p:{Prompt{"--feed","en","What is the weather today?"},
                {"--follow","en","And tomorrow?"},
                {"--topic-en","en","Why is the sky blue?"},
                {"--more-en","en","Explain that more simply."},
                {"--topic-de","de","Wie entsteht ein Polarlicht?"},
                {"--more-de","de","Und wie ist das auf anderen Planeten?"},
                {"--long-de","de","Warum sieht der Himmel am Abend manchmal orange oder rot aus, "
                    "obwohl das Licht der Sonne den ganzen Tag über die gleiche Farbe hat und "
                    "wir am Morgen immer einen schönen blauen Himmel sehen?"},
                {"--long-en","en","Why does the sky sometimes turn orange or red at sunset, "
                    "even though the sunlight stays the same color all day long and we usually "
                    "see a beautiful blue sky in the morning?"},
                {"--ack-de","de","Danke."},
                {"--ack-en","en","Thank you."}}) if(std::string_view(argv[1])==p.flag) {
        struct stat info{};
        if(fstat(1,&info) || !S_ISFIFO(info.st_mode) || !synthetic::tryInit()) return 2;
        auto clip=synthetic::synth(p.lang,155,p.line);
        clip.insert(clip.begin(),10,{});
        clip.resize(clip.size()+70);
        std::vector<float> pcm;
        for(auto& b:clip) for(auto v:b) pcm.push_back(v/32768.f);
        std::vector<float> data(3*pcm.size());
        SRC_DATA conversion{};
        conversion.data_in=pcm.data();
        conversion.data_out=data.data();
        conversion.input_frames=pcm.size();
        conversion.output_frames=data.size();
        conversion.src_ratio=44100./16000.;
        assert(!src_simple(&conversion,SRC_SINC_FASTEST,1));
        for(long i=0;i<conversion.output_frames_gen;++i) {
            int16_t v=std::clamp(data[i]*32768.f,-32768.f,32767.f);
            assert(std::fwrite(&v,sizeof v,1,stdout)==1);
        }
        espeak_Terminate();
        return 0;
    }
    callback();
    LocalVoice voice(argv[1]);
    Endpoint endpoint;
    assert(endpoint.push({})==Endpoint::Reject);
    for(bool de:{true,false}) {
        for(bool follow:{false,true}) {
            assert(endpoint.arm());
            for(int i=0;i<8;++i) assert(endpoint.push({})==Endpoint::More);
            const char* line=de ? (follow ? "Und morgen?" : "Wie ist die Temperatur heute?") :
                                  (follow ? "And tomorrow?" : "What is the weather today?");
            espeak_ng_SetRandSeed(123);
            auto result=Endpoint::More;
            for(auto& pcm:synthetic::synth(de ? "de" : "en",155,line)) {
                vox::CaptureBlock b{};
                std::memcpy(b.data(),pcm.data(),b.size());
                result=endpoint.push(b);
                assert(result==Endpoint::More);
            }
            for(int i=0;i<41 && result==Endpoint::More;++i) result=endpoint.push({});
            assert(result==Endpoint::Ready);
            voice.decode(endpoint.take(),de);
            std::string text;
            while(!voice.decoded(text)) std::this_thread::sleep_for(10ms);
            assert(plain(text,2048));
            auto words=[](std::string value) {
                for(char& c:value) if(c>='A' && c<='Z') c+='a'-'A';
                while(!value.empty() && std::string(".,!? ").find(value.back())!=std::string::npos)
                    value.pop_back();
                return value;
            };
            if(words(text)!=words(line)) return 2;
            voice.say(text,de);
            Speech blocks;
            while(!voice.spoken(blocks)) std::this_thread::sleep_for(10ms);
            assert(!blocks.empty());
            std::printf("%s %s: %zu synthetic reply blocks, exact=%d\n",
                        de?"DE":"EN",follow?"follow":"first",blocks.size(),text==line);
        }
    }
    assert(endpoint.arm());
    for(unsigned i=0;i<500;++i) assert(endpoint.push({})==Endpoint::More);
    endpoint.reset();
    assert(endpoint.take().empty());
    voice.cancel();
    std::puts("PASS: generated speech, real CPU decode, local synthesis and silence gate");
} catch(...) { return 1; }
