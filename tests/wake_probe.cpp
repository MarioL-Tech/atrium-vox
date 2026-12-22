#include "../sim/wake_probe.hpp"
#include "synthetic_speech.hpp"
using namespace vox::probe;
using synthetic::Clip;
using synthetic::synth;
template<unsigned N> using Bank=std::array<Reference,N>;

static Reference train(const Clip& clip) {
    auto active=[](const Block& b) {
        for(int x:b) if(std::abs(x)>240) return true;
        return false;
    };
    auto first=std::find_if(clip.begin(),clip.end(),active);
    auto end=std::find_if(clip.rbegin(),clip.rend(),active).base();
    assert(first<end && end-first<=limit);
    Reference ref;
    while(first!=end) ref.frames[ref.length++]=extract(*first++);
    return ref;
}

template<size_t N>
static unsigned best(const std::array<Reference,N>& refs,const Clip& clip) {
    std::array<Matcher,N> rows;
    unsigned low=Matcher::inf;
    for(const auto& block:clip) {
        auto x=extract(block);
        for(unsigned j=0;j<N;++j) low=std::min(low,rows[j].score(refs[j],x));
    }
    return low;
}

struct Counts {
    unsigned hits=0,total=0;
    void add(bool match) { ++total; hits+=match; }
};

template<unsigned N>
static void evaluate(const char* phrase,const char* const (&near)[2][4]) {
    const char* voices[]={"de","en"};
    const char* training[]={"de","en","de+f2","en+f2","de+m2","en+m2"};
    Bank<N> refs;
    // Keep the synthesizer call sequence identical for both bank sizes.
    for(unsigned i=0;i<6;++i) {
        auto clip=synth(training[i],155,phrase);
        if(i>=N) continue;
        refs[i]=train(clip);
        Matcher check;
        for(int pass=0;pass<2;++pass) {
            check.reset();
            for(unsigned j=0;j<refs[i].length;++j) {
                unsigned score=check.score(refs[i],refs[i].frames[j]);
                if(j+1==refs[i].length) assert(score==0);
            }
        }
    }
    // Calibrate only on clean base voices at one other rate. No negatives
    // or evaluation clips are used to choose this illustrative cutoff.
    unsigned cutoff=0;
    for(auto voice:voices) cutoff=std::max(cutoff,best(refs,synth(voice,175,phrase)));
    assert(cutoff>0 && cutoff<Matcher::inf);
    std::printf("%s: %u references (%zu B), %zu B rows, cutoff=%u\n",
                phrase,N,sizeof(refs),N*sizeof(Matcher),cutoff);
    std::vector<unsigned> targets,negatives;
    const char* variants[][3]={{"de","de+f3","de+m3"},{"en","en+f3","en+m3"}};
    const char* ordinary[][3]={{"Wie spät ist es?","Guten Morgen.","Spiel Musik."},
                               {"What time is it?","Good morning.","Play music."}};
    for(unsigned lang=0;lang<2;++lang) {
        Counts same,other,similar,unrelated;
        unsigned lowest=Matcher::inf,highest=0;
        for(unsigned v=0;v<3;++v) for(int speed:{135,195}) {
            auto voice=variants[lang][v];
            auto positive=best(refs,synth(voice,speed,phrase));
            targets.push_back(positive);
            highest=std::max(highest,positive);
            (v ? other : same).add(positive<=cutoff);
            for(auto text:near[lang]) {
                auto score=best(refs,synth(voice,speed,text));
                negatives.push_back(score);
                lowest=std::min(lowest,score);
                similar.add(score<=cutoff);
            }
            for(auto text:ordinary[lang]) {
                auto score=best(refs,synth(voice,speed,text));
                negatives.push_back(score);
                unrelated.add(score<=cutoff);
            }
        }
        std::printf("  %s hits base %u/%u variants %u/%u; false hits similar %u/%u ordinary %u/%u; "
                    "worst target %u, closest similar %u (%s)\n",voices[lang],
                    same.hits,same.total,other.hits,other.total,similar.hits,similar.total,
                    unrelated.hits,unrelated.total,highest,lowest,lowest<=highest ? "overlap" : "separated");
    }
    Clip noise(500);
    unsigned silent=best(refs,noise);
    uint32_t seed=123;
    for(auto& block:noise) for(auto& sample:block) {
        seed=1664525u*seed+1013904223u;
        sample=int16_t(int(seed>>21)-1024);
    }
    unsigned hiss=best(refs,noise);
    assert(targets.size()==12 && negatives.size()==84);
    assert(silent>cutoff && hiss>cutoff);
    unsigned closest=*std::min_element(negatives.begin(),negatives.end());
    unsigned worst=*std::max_element(targets.begin(),targets.end());
    auto safe=std::count_if(targets.begin(),targets.end(),[&](unsigned x){return x<closest;});
    auto falseHits=std::count_if(negatives.begin(),negatives.end(),[&](unsigned x){return x<=worst;});
    std::printf("  post hoc bounds: %ld/%zu targets before first false hit; "
                "%ld/%zu false hits to catch all targets\n",
                long(safe),targets.size(),long(falseHits),negatives.size());
    std::printf("  ten seconds each: silence=%u hiss=%u (lower is closer)\n",silent,hiss);
}

int main(int argc,char** argv) {
    if(argc!=2 || (std::strcmp(argv[1],"2") && std::strcmp(argv[1],"6"))) return 2;
    synthetic::init();
    Block extreme{};
    for(int value:{-32768,32767}) {
        extreme.fill(int16_t(value));
        for(auto x:extract(extreme)) assert(x>=-48 && x<=48);
    }
    std::printf("Synthetic only: %zu B feature, %zu B input\n",sizeof(Feature),sizeof(Block));
    auto run=argv[1][0]=='2' ? evaluate<2> : evaluate<6>;
    run("Hey Vox",{{"Hey Fuchs","Hey Box","Hey Fox","Vox"},
                        {"Hey box","Hey fox","Hey rocks","Vox"}});
    run("Hey Actuarius",{{"Hey Aquarius","Hey Aktuar","Hey Antonius","Actuarius"},
                              {"Hey Aquarius","Hey actuary","Hey Octavius","Actuarius"}});
    espeak_Terminate();
}
