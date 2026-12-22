#include "../sim/local_voice.hpp"
#include <thread>
using namespace vox::talk;

int main(int argc,char** argv) try {
    assert(argc==2);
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
