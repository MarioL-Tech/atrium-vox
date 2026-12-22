#include "../firmware/audio/activity16.hpp"
#include "../firmware/communication/mock.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>

using namespace vox;

static Stereo16Bus tone(int hz,int level,int offset=0) {
    Stereo16Bus data{};
    for(unsigned i=0;i<data.size();++i) {
        auto x=offset+int(std::lround(level*std::sin(6.283185307179586*hz*i/16000)));
        assert(x>=-32768 && x<=32767);
        data[i][0]=uint32_t(x)<<16;
        data[i][1]=0x7fff0000; // unused channel
    }
    return data;
}

struct Receiver : CapturePort {
    unsigned starts=0,frames=0,ends=0,aborts=0;
    bool grant=true;
    int reject=-1,revoke=-1;
    double rms[16]{};
    bool allowed() const override { return grant; }
    bool begin() override { ++starts; frames=0; return true; }
    bool frame(uint32_t n,const CaptureBlock& pcm) override {
        assert(n==frames && n<16 && grant);
        if(int(n)==reject) return false;
        double sum=0;
        for(unsigned i=0;i<pcm.size();i+=2) {
            int v=pcm[i]+256*pcm[i+1];
            if(v>=32768) v-=65536;
            sum+=double(v)*v;
        }
        rms[frames++]=std::sqrt(sum/320);
        if(int(n)==revoke) grant=false;
        return true;
    }
    bool finish(uint32_t n) override { assert(n==frames); ++ends; return true; }
    void abort() override { ++aborts; }
};

struct Trial {
    Receiver port;
    Activity16 gate{port};
    Capture16 mic{gate,MicSlot::Left};
    Mock relay;
    Meter sink;
    Vox d{relay,sink,&mic};
    uint32_t seq=0;
    Trial() { d.link(true); d.mute(false); press(); }
    void press() {
        seq=0;
        d.talk(true);
        assert(d.indicator(mic.press(),true));
    }
    bool push(const Stereo16Bus& b) { return d.micFrame(mic.press(),seq++,b); }
    void release() { d.talk(false); }
};

int main() {
    const auto voiceBand=tone(1000,8000);
    for(auto b:{Stereo16Bus{},tone(0,0,29000),tone(50,12000),tone(1000,100),tone(6000,8000)}) {
        Trial t;
        for(int i=0;i<15;++i) assert(t.push(b));
        t.release();
        assert(!t.port.starts && !t.port.frames && !t.relay.submissions);
    }
    Trial hiss;
    uint32_t seed=123;
    for(unsigned n=0;n<100;++n) {
        Stereo16Bus data{};
        for(auto& row:data) {
            seed=1664525u*seed+1013904223u;
            row[0]=uint32_t(int(seed>>20)-2048)<<16;
        }
        assert(hiss.push(data));
        assert(!hiss.port.starts);
    }
    hiss.release();
    assert(!hiss.relay.submissions);
    Trial t;
    for(int i=0;i<12;++i) assert(t.push({}));
    assert(t.push(tone(1000,100)));
    assert(t.push(voiceBand) && !t.port.starts);
    assert(t.push(voiceBand));
    assert(t.port.starts==1 && t.port.frames==3 && t.port.rms[0]>50 && t.port.rms[0]<80);
    assert(t.port.rms[1]>5300 && t.port.rms[2]>5300);
    assert(t.push(tone(50,8000)) && t.push(tone(50,8000)));
    assert(t.port.rms[4]<1700);
    assert(t.push({}) && t.push({}) && t.port.rms[6]<2);
    assert(t.push(voiceBand) && t.port.starts==1 && t.port.frames==8);
    t.release();
    assert(t.port.ends==1 && !t.port.aborts && t.relay.submissions==1);

    Trial isolated;
    assert(isolated.push(voiceBand) && isolated.push({}) && isolated.push(voiceBand));
    isolated.release();
    assert(!isolated.port.starts && !isolated.relay.submissions);

    for(int mode=0;mode<5;++mode) {
        Trial x;
        assert(x.push(voiceBand));
        if(mode==0) x.d.mute(true); // buffered onset only
        if(mode==1) x.d.link(false);
        if(mode==2) x.port.reject=1;
        if(mode==3) x.port.revoke=0;
        if(mode>=2) assert(x.push(voiceBand)==(mode==4));
        if(mode==4) x.d.mute(true);
        x.release();
        assert(x.port.aborts==unsigned(mode>=2) && !x.port.ends && !x.relay.submissions);
        x.port.reject=x.port.revoke=-1;
        x.port.grant=true;
        x.d.link(true);
        x.d.mute(false);
        x.press();
        assert(x.push({}) && x.push(voiceBand) && x.push(voiceBand));
        assert(x.port.frames==3 && x.port.rms[0]==0);
        x.release();
        assert(x.relay.submissions==1);
    }
    std::printf("PASS: optional PTT activity gate, onset, pauses, abort; 50 Hz %.1f vs 1 kHz %.1f RMS; %zu B\n",
                t.port.rms[4],t.port.rms[2],sizeof(Activity16));
}
